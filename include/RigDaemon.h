#pragma once

#include "RigControl.h"

#include <QElapsedTimer>
#include <QProcess>
#include <QTcpServer>

class RigDaemon final : public QObject
{
	using Result = std::function<void(qint64, QString)>;
	QProcess process_;
	RigControl probe_;
	QElapsedTimer deadline_;
	Result ready_;
	std::function<void(QString)> lost_;
	QByteArray diagnostics_;
	quint16 port_{};
	bool stopping_{};

	private:
		void finish(qint64 hz, QString error);
		QString message(const QString &prefix) const;
		void collectOutput();
		void check();

	public:
		RigDaemon();
		~RigDaemon() override;
		bool active() const;
		bool starting() const;
		void start(const QString &program, const QStringList &radioArgs, quint16 port, Result ready, std::function<void(QString)> lost);
		void stop();

};
