#pragma once

#include <QAudioSink>
#include <QBuffer>
#include <QElapsedTimer>
#include <QString>
#include <algorithm>
#include <cmath>
#include <deque>
#include <numeric>

#include "Exchange.h"
#include "RigControl.h"
#include "Transmission.h"
#include "Packet.h"

class Transmitter {
	using Transmission = Brutus::Transmission;

	enum class State
	{
		idle,
		keying,
		leading,
		playing,
		unkeying,
		fault
	};

	RigControl rig_;
	QBuffer pcm_;
	std::unique_ptr<QAudioSink> sink_;
	QAudioFormat format_;
	QElapsedTimer phase_;
	std::deque<Transmission> queue_;
	std::vector<Transmission> burst_;
	std::function<void(QString)> failed_;
	State state_{State::idle};
	quint16 port_{};
	bool stopped_ {true};
	int offAttempts_{};
	qint64 durationMs_{};

	private:
		void unkey();
		void fail(QString error);
		void prepare();

	public:
		QString open(const QAudioDevice &device, quint16 port, std::function<void(QString)> failed);
		bool settling();
		bool faulted();
		bool busy();
		void stop();
		void retryUnkey();
		void append(std::vector<Transmission> frames);
		void service(double now);
		Brutus::Transmission *active();
};
