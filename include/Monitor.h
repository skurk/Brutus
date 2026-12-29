#pragma once

#include <span>

#include <QString>
#include <QIODevice>
#include <QAudio>
#include <QAudioSink>
#include <QAudioFormat>
#include <QByteArray>

namespace Brutus
{
	class Monitor {
		public:
			QString start(const QAudioDevice &device);
			void stop();
			void append(std::span<const std::int16_t> pcm);
			bool pump();
		private:
			std::unique_ptr<QAudioSink> sink_;
			QIODevice* stream_{};
			QAudioFormat format_;
			QByteArray pending_;
			int phase_{};
	};
}

