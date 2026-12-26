#include <QAudioSink>
#include <QBuffer>
#include <QElapsedTimer>
#include <algorithm>
#include <cmath>
#include <deque>
#include <numeric>

#include "Exchange.h"
#include "RigControl.h"
#include "Transmission.h"
#include "Transmitter.h"

void Transmitter::unkey()
{
	if (sink_)
	{
		sink_->reset();
	}

	pcm_.close();
	burst_.clear();
	state_ = State::unkeying;
	++offAttempts_;

	rig_.setPtt(port_, false, [this](QString error)
	{
		if (error.isEmpty())
		{
			state_ = State::idle;
			offAttempts_ = 0;
			return;
		}

		if (offAttempts_ < 3)
		{
			unkey();
			return;
		}

		state_ = State::fault;
		stopped_ = true;
		queue_.clear();
		failed_(QStringLiteral("PTT OFF could not be confirmed. Unkey the radio manually: %1").arg(error));
	});
}

void Transmitter::fail(QString error)
{
	stopped_ = true;
	queue_.clear();
	unkey();
	failed_(std::move(error));
}

void Transmitter::prepare()
{
	QByteArray data;
	const auto push = [&](auto sample)
	{
		data.append(reinterpret_cast<const char*>(&sample), sizeof(sample));
	};

	const double origin = burst_.front().start;
	const int samples = int(std::lround((std::max_element(burst_.begin(), burst_.end(), [](const auto &a,const auto &b) { return a.end()<b.end(); })->end()-origin)*Brutus::sampleRate));
	std::vector<float> mixed(samples);

	for (const auto &tx:burst_)
	{
		const auto wave = Brutus::modulate(tx.packet, tx.speed, tx.hz, 0, tx.amplitude, tx.fec, tx.compact);
		const int offset = int(std::lround((tx.start-origin)*Brutus::sampleRate));
		for(int i=0; i<int(wave.size()) && offset+i<int(mixed.size()); ++i)
		{
			mixed[offset+i] += wave[i];
		}
	}

	const float peak = std::accumulate(mixed.begin(), mixed.end(), 0.f, [](float p, float x)
	{
		return std::max(p, std::abs(x));
	});

	if(peak > .95f)
	{
		for(auto &x:mixed)
		{
			x *= .95f/peak;
		}
	}
	int phase = 0;
	for (const auto x:mixed)
	{
		const auto sample = std::clamp(x, -1.f, 1.f);
		phase += format_.sampleRate();
		while (phase >= Brutus::sampleRate)
		{
			phase -= Brutus::sampleRate;
			for (int c=0; c<format_.channelCount(); ++c)
			{
				switch (format_.sampleFormat())
				{
					case QAudioFormat::UInt8:
						push(std::uint8_t(std::lround(127.5f*(sample+1.f))));
						break;
					case QAudioFormat::Int16:
						push(std::int16_t(std::lround(sample*32767.f)));
						break;
					case QAudioFormat::Int32:
						push(std::int32_t(std::llround(sample*2147483647.)));
						break;
					case QAudioFormat::Float:
						push(sample);
						break;
					default:
						break;
				}
			}
		}
	}
	durationMs_ = (format_.durationForBytes(data.size())+999)/1000;
	pcm_.setData(data);
}

QString Transmitter::open(const QAudioDevice &device, quint16 port, std::function<void(QString)> failed)
{
	if (state_ != State::idle)
	{
		return QStringLiteral("The previous PTT operation has not been resolved.");
	}

	if (device.isNull())
	{
		return QStringLiteral("Select a radio TX audio output first.");
	}

	format_.setSampleRate(Brutus::sampleRate);
	format_.setChannelCount(1);
	format_.setSampleFormat(QAudioFormat::Int16);

	if (!device.isFormatSupported(format_))
	{
		format_ = device.preferredFormat();
	}

	if (!format_.isValid() || format_.bytesPerFrame() <=0 || format_.sampleFormat() == QAudioFormat::Unknown)
	{
		return QStringLiteral("Unsupported radio audio output format.");
	}

	sink_ = std::make_unique<QAudioSink>(device,format_);
	sink_->setBufferSize(format_.bytesForDuration(100000));
	port_ = port;
	failed_ = std::move(failed);
	stopped_ = false;
	return {};
}

bool Transmitter::settling()
{
	return state_ != State::idle && state_ != State::fault;
}

bool Transmitter::faulted()
{
	return state_ == State::fault;
}

bool Transmitter::busy()
{
	return state_ != State::idle;
}

void Transmitter::stop()
{
	stopped_ = true;
	queue_.clear();

	if (state_ == State::leading || state_ == State::playing)
	{
		unkey();
	}
}

void Transmitter::retryUnkey()
{
	if (state_ == State::fault)
	{
		offAttempts_ = 0;
		unkey();
	}
}

void Transmitter::append(std::vector<Transmission> frames)
{
	if (stopped_)
	{
		return;
	}

	for (auto &tx:frames)
	{
		queue_.push_back(std::move(tx));
	}
	std::stable_sort(queue_.begin(), queue_.end(), [](const auto &a, const auto &b)
	{
		return a.start < b.start;
	});
}

void Transmitter::service(double now)
{
	if (stopped_)
	{
		return;
	}

	if (state_ == State::idle && !queue_.empty() && queue_.front().start <= now+.16)
	{
		burst_.push_back(queue_.front());
		queue_.pop_front();
		const auto burstEnd = [this]
		{
			return std::max_element(
				burst_.begin(),
				burst_.end(),
				[](const auto &a, const auto &b)
				{
					return a.end() < b.end();
				})->end();
		};

		while (!queue_.empty() && (std::abs(queue_.front().start-burst_.front().start)<.001 || std::abs(queue_.front().start-burstEnd())<.001))
		{
			burst_.push_back(queue_.front());
			queue_.pop_front();
		}

		if (!queue_.empty() && queue_.front().start < burstEnd())
		{
			stopped_ = true;
			queue_.clear();
			burst_.clear();
			failed_(QStringLiteral("Two radio transmissions overlap. Session stopped without sending them."));
			return;
		}

		prepare();
		state_ = State::keying;
		rig_.setPtt(port_, true, [this](QString error)
		{
			if (!error.isEmpty())
			{
				fail(QStringLiteral("PTT ON failed: %1").arg(error));
				return;
			}

			if (stopped_)
			{
				unkey();
				return;
			}

			state_ = State::leading;
			phase_.start();
		});

	}
	else if (state_ == State::leading && phase_.elapsed() >= 150 && now >= burst_.front().start)
	{
		if (!pcm_.open(QIODevice::ReadOnly))
		{
			fail(QStringLiteral("Could not open TX PCM buffer."));
			return;
		}
		sink_->start(&pcm_);
		phase_.restart();
		state_ = State::playing;
	}
	else if (state_ == State::playing)
	{
		if (sink_->error() != QAudio::NoError && sink_->error() != QAudio::UnderrunError)
		{
			fail(QStringLiteral("Radio audio output failed."));
			return;
		}
		if (phase_.elapsed() >= durationMs_ && pcm_.atEnd() && sink_->state() == QAudio::IdleState)
		{
			unkey();
		}
		else if (phase_.elapsed() > durationMs_+1000)
		{
			fail(QStringLiteral("Radio audio output did not finish in time."));
		}
	}
}

Brutus::Transmission *Transmitter::active()
{
	if (state_ != State::playing || burst_.empty())
	{
		return nullptr;
	}

	const double at = burst_.front().start+sink_->processedUSecs() / 1e6;
	const auto it = std::find_if(burst_.begin(), burst_.end(), [=](const Transmission &tx)
	{
		return tx.end() > at;
	});

	return it == burst_.end() ? nullptr : &*it;
}

