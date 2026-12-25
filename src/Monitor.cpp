#include <QAudio>
#include <QAudioDevice>

#include "Monitor.h"
#include "ModemSettings.h"

namespace Brutus
{
	QString Monitor::start(const QAudioDevice& device)
	{
		const auto err = sink_->error();
		if (err != QAudio::NoError && err != QAudio::UnderrunError)
		{
			return QStringLiteral("Audio output error");
		}

		stop();

		if (device.isNull())
		{
			return QStringLiteral("No audio output is available.");
		}

		format_.setSampleRate(sampleRate);
		format_.setChannelCount(1);
		format_.setSampleFormat(QAudioFormat::Int16);

		if (!device.isFormatSupported(format_))
		{
			format_ = device.preferredFormat();
		}

		if (format_.sampleFormat()!=QAudioFormat::Int16 && format_.sampleFormat()!=QAudioFormat::Float &&
			format_.sampleFormat()!=QAudioFormat::Int32 && format_.sampleFormat()!=QAudioFormat::UInt8)
		{
			return QStringLiteral("Unsupported PCM output format.");
		}

		sink_ = std::make_unique<QAudioSink>(device,format_);
		sink_->setBufferSize(format_.bytesForDuration(750000));
		stream_ = sink_->start();

		if (!stream_ || sink_->error()!=QAudio::NoError)
		{
			stop();
			return QStringLiteral("Could not open the selected audio output.");
		}
		return {};
	}

	void Monitor::stop()
	{
		if (sink_)
		{
			sink_->reset();
		}
		stream_ = nullptr;
		sink_.reset();
		pending_.clear();
		phase_ = 0;
	}

	void Monitor::append(std::span<const std::int16_t> pcm)
	{
		if (!stream_)
		{
			return;
		}

		const auto add=[&](auto value)
		{
			pending_.append(reinterpret_cast<const char*>(&value),sizeof(value));
		};

		for (auto sample:pcm)
		{
			phase_ += format_.sampleRate();
			while (phase_>=sampleRate)
			{
				phase_-= sampleRate;
				for (int channel=0;channel<format_.channelCount();++channel) switch (format_.sampleFormat())
				{
					case QAudioFormat::Int16:
						add(sample);
						break;
					case QAudioFormat::Float:
						add(float(sample)/32768.f);
						break;
					case QAudioFormat::Int32:
						add(std::int32_t(sample)*65536);
						break;
					case QAudioFormat::UInt8:
						add(std::uint8_t((int(sample)+32768)/256));
						break;
					default:
						break;
				}
			}
		}
	}

	bool Monitor::pump()
	{
			if (!stream_)
			{
				return true;
			}

			if (sink_->error()!=QAudio::NoError || pending_.size()>format_.bytesForDuration(2000000))
			{
				return false;
			}

			if (pending_.isEmpty() || sink_->bytesFree()<=0)
			{
				return true;
			}

			const auto count = stream_->write(pending_.constData(),std::min<qint64>(pending_.size(),sink_->bytesFree()));

			if (count<0)
			{
				return false;
			}

			pending_.remove(0,count);
			return true;
	}
}
