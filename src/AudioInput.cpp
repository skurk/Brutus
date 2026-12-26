#include <QAudioDevice>
#include <QAudioSource>
#include <QIODevice>
#include <QString>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "ModemSettings.h"
#include "AudioInput.h"
#include "FrameType.h"

QString AudioInput::start(const QAudioDevice &device)
{
	stop();

	if (device.isNull())
	{
		return QStringLiteral("No audio input is available.");
	}

	format_.setSampleRate(Brutus::sampleRate);
	format_.setChannelCount(1);
	format_.setSampleFormat(QAudioFormat::Int16);

	if (!device.isFormatSupported(format_))
	{
		format_=device.preferredFormat();
	}

	if (!format_.isValid() || format_.bytesPerFrame()<=0 || format_.sampleFormat()==QAudioFormat::Unknown)
	{
		return QStringLiteral("The selected device does not expose a supported PCM input format.");
	}

	source_ = std::make_unique<QAudioSource>(device, format_);
	source_->setBufferSize(format_.bytesForDuration(400000));
	stream_ = source_->start();

	if (!stream_ || failed())
	{
		stop();
		return QStringLiteral("Could not open the selected audio input.");
	}
	return {};
}

bool AudioInput::failed() const
{
	return source_ && source_->error() != QAudio::NoError;
}

void AudioInput::stop()
{
	if (source_)
	{
		source_->stop();
	}

	source_.reset();
	partial_.clear();
	stream_ = nullptr;
	phase_ = count_ = 0;
	sum_ = 0;
}

std::vector<std::int16_t> AudioInput::take()
{
	if (!stream_)
	{
		return {};
	}
	partial_.append(stream_->readAll());

	const auto frameBytes = format_.bytesPerFrame();
	const auto used = partial_.size()/frameBytes*frameBytes;
	std::vector<std::int16_t> pcm;
	for (qsizetype offset=0; offset<used; offset+=frameBytes)
	{
		double value=0;
		for (int c=0; c<format_.channelCount(); ++c)
		{
			const auto* p = partial_.constData()+offset+c*format_.bytesPerSample();
			switch (format_.sampleFormat())
			{
				case QAudioFormat::UInt8:
					value+=(read<std::uint8_t>(p)-128)/128.;
					break;
				case QAudioFormat::Int16:
					value+=read<std::int16_t>(p)/32768.;
					break;
				case QAudioFormat::Int32:
					value+=read<std::int32_t>(p)/2147483648.;
					break;
				case QAudioFormat::Float:
					{
						const auto x=read<float>(p);
						if (std::isfinite(x))
						{
							value+=x;
						}
						break;
					}
				default:
					break;
			}
		}

		sum_ += value/format_.channelCount();
		++count_;
		phase_ += Brutus::sampleRate;

		const auto averaged = std::int16_t(std::nearbyint(std::clamp(sum_/count_, -1., 1.)*32767));

		if (phase_ >= format_.sampleRate())
		{
			do
			{
				phase_ -= format_.sampleRate();
				pcm.push_back(averaged);
			} while (phase_ >= format_.sampleRate());
			sum_ = 0;
			count_ = 0;
		}
	}
	partial_.remove(0,used);
	return pcm;
}

