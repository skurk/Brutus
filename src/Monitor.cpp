#include <QAudio>
#include <QAudioDevice>

#include "Monitor.h"
#include "ModemSettings.h"

namespace Brutus
{
	/*
	** Start audio monitor on selected audio interface
	*/
	QString Monitor::start(const QAudioDevice &device)
	{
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

		sink_ = std::make_unique<QAudioSink>(device, format_);
		stream_ = sink_->start();

		if(!stream_ || (sink_->error() != QAudio::NoError && sink_->error() != QAudio::UnderrunError))
		{
			const auto err = sink_ ? int(sink_->error()) : -1;
			stop();
			return QStringLiteral("Could not open audio output (error %1).").arg(err);
		}

		return {};
	}

	/*
	** Stop audio monitor playback
	*/
	void Monitor::stop()
	{
		if (sink_)
		{
			sink_->stop();
		}
		stream_ = nullptr;
		sink_.reset();
		pending_.clear();
		phase_ = 0;
	}

	/*
	** Converts 12kHz mono int16 samples to the output device’s supported sample format and rate
	*/
	void Monitor::append(std::span<const std::int16_t> pcm)
	{
		if (!stream_)
		{
			return;
		}

		const auto add=[&](auto value)
		{
			pending_.append(reinterpret_cast<const char*>(&value), sizeof(value));
		};

		for (auto sample:pcm)
		{
			phase_ += format_.sampleRate();
			while (phase_ >= sampleRate)
			{
				phase_-= sampleRate;
				for (int channel=0; channel<format_.channelCount(); ++channel) switch (format_.sampleFormat())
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

	/*
	** Write queued bytes to Qt’s audio stream, return false on error
	*/
	bool Monitor::pump()
	{
			if(!sink_ || !stream_)
			{
				return true;
			}

			const auto err = sink_->error();

			if((err != QAudio::NoError && err != QAudio::UnderrunError) ||
				pending_.size() > format_.bytesForDuration(2000000))
			{
				return false;
			}

			if(pending_.isEmpty())
			{
				return true;
			}

			const auto freeBytes = sink_->bytesFree();
			if(freeBytes <= 0)
			{
				return true;
			}

			const auto count = stream_->write(pending_.constData(), std::min<qint64>(pending_.size(), freeBytes));

			if (count < 0)
			{
				return false;
			}

			pending_.remove(0, count);
			return true;
	}
}


