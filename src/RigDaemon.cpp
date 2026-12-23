#include <QElapsedTimer>
#include <QProcess>
#include <QTcpServer>

#include "RigControl.h"
#include "RigDaemon.h"

/*
	using Result = std::function<void(qint64, QString)>;
	QProcess process_;
	RigControl probe_;
	QElapsedTimer deadline_;
	Result ready_;
	std::function<void(QString)> lost_;
	QByteArray diagnostics_;
	quint16 port_{};
	bool stopping_{};
*/

void RigDaemon::finish(qint64 hz, QString error = {}){
	auto result = std::exchange(ready_, {});

	if (!error.isEmpty())
	{
		stop();
	}

	if (result) {
		result(hz, std::move(error));
	}
}

QString RigDaemon::message(const QString& prefix) const
{
	const auto detail = QString::fromLocal8Bit(diagnostics_).simplified();
	return detail.isEmpty() ? prefix : prefix + QStringLiteral(": ") + detail;
}

void RigDaemon::collectOutput()
{
	diagnostics_ = (diagnostics_ + process_.readAllStandardOutput()).right(2048);
}

void RigDaemon::check() {
	if (!ready_ || stopping_ || process_.state() != QProcess::Running)
	{
		return;
	}
	probe_.request(port_, std::nullopt, [this](qint64 hz, QString error)
	{
			if (!ready_ || stopping_ || process_.state() != QProcess::Running)
			{
				return;
			}
			if (error.isEmpty())
			{
				finish(hz);
			}
			else if (deadline_.elapsed() >= 3000)
			{
				finish(0, message(error));
			}
			else
			{
				QTimer::singleShot(100, this, [this]
				{
					check();
				});
			}
		});
}

RigDaemon::RigDaemon()
{
	process_.setProcessChannelMode(QProcess::MergedChannels);

	connect(&process_, &QProcess::readyReadStandardOutput, this, [this]
	{
		collectOutput();
	});

	connect(&process_, &QProcess::started, this, [this]
	{
		check();
	});

	connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error)
	{
		if (error == QProcess::FailedToStart && ready_)
		{
			finish(0, tr("Could not start rigctld: %1").arg(process_.errorString()));
		}
	});

	connect(&process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus)
	{
		collectOutput();
		if (std::exchange(stopping_, false))
		{
			return;
		}
		const auto error = message(tr("rigctld exited (code %1)").arg(code));
		if (ready_)
		{
			finish(0, error);
		}
		else if (lost_)
		{
			lost_(error);
		}
	});
}

RigDaemon::~RigDaemon()
{
	process_.disconnect(this);
	if (active())
	{
		process_.kill();
		process_.waitForFinished(1000);
	}
}

bool RigDaemon::active() const
{
	return process_.state() != QProcess::NotRunning;
}

bool RigDaemon::starting() const
{
	return bool(ready_);
}

void RigDaemon::start(const QString& program, const QStringList& radioArgs, quint16 port, Result ready, std::function<void(QString)> lost)
{
	if (active() || starting() || probe_.busy())
	{
		ready(0, tr("The previous rigctld operation has not finished."));
		return;
	}

	QTcpServer portTest;
	if (!portTest.listen(QHostAddress::LocalHost, port))
	{
		ready(0, tr("Port %1 is already in use or unavailable. Use external rigctld or choose another port.").arg(port));
		return;
	}
	portTest.close();
	port_ = port;
	stopping_ = false;
	diagnostics_.clear();
	ready_ = std::move(ready);
	lost_ = std::move(lost);
	deadline_.start();
	process_.start(program, QStringList{"-T", "127.0.0.1", "-t", QString::number(port)} + radioArgs, QIODevice::ReadOnly);
}

void RigDaemon::stop()
{
	ready_ = {};
	if (!active())
	{
		return;
	}
	stopping_ = true;
	process_.kill();
}
