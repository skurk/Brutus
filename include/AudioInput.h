#pragma once

#include <QAudioDevice>
#include <QAudioSource>
#include <QIODevice>
#include <QString>
#include <algorithm>
#include <cmath>
#include <cstring>

class AudioInput
{
	std::unique_ptr<QAudioSource> source_;
	QIODevice* stream_{};
	QAudioFormat format_;
	QByteArray partial_;
	int phase_{};
	double sum_{};
	int count_{};

	template<class T> static T read(const char* bytes)
	{
		T value;
		std::memcpy(&value, bytes, sizeof(T));
		return value;
	}

	public:
		QString start(const QAudioDevice &device);
		bool failed() const;
		void stop();
		std::vector<std::int16_t> take();
};

