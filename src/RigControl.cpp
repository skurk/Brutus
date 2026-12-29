#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>

#include <functional>
#include <optional>
#include <utility>

#include "RigControl.h"

void RigControl::finish(qint64 hz, QString error = {})
{
	auto completed = std::exchange(completed_, {});
	if(!completed)
	{
		return;
	}

	timeout_.stop();
	packetStage_ = -1;
	socket_.abort();
	completed(hz, std::move(error));
}

void RigControl::send(const QByteArray &command)
{
	if (socket_.write(command) != command.size())
	{
		finish(0, tr("Could not send rigctl command."));
	}
}

void RigControl::read()
{
	if (!completed_)
	{
		return;
	}

	if (!socket_.canReadLine())
	{
		if (socket_.bytesAvailable() >= 128)
		{
			finish(0, tr("Rigctld sent an invalid response."));
		}
		return;
	}

	const auto line = socket_.readLine(128).trimmed();

	if (packetStage_ == 0)
	{
		if (line!="RPRT 0")
		{
			finish(0, tr("Rigctld rejected USB Packet mode: %1").arg(QString::fromLatin1(line)));
			return;
		}
		packetStage_ = 1;
		send("m\n");
		return;
	}

	if (packetStage_ == 1)
	{
		if (QString::fromLatin1(line).compare("PKTUSB", Qt::CaseInsensitive)!=0)
		{
			finish(0, tr("Radio reports %1; USB Packet (PKTUSB) is required.").arg(QString::fromLatin1(line)));
			return;
		}
		packetStage_ = 2;
		return;
	}

	if (packetStage_ == 2)
	{
		bool ok = false;
		const auto width = line.toInt(&ok);

		if(!ok || width <= 0)
		{
			finish(0, tr("Rigctld returned an invalid mode bandwidth: %1").arg(QString::fromLatin1(line)));
			return;
		}

		packetStage_ = -1;
		send(target_ ? QByteArray("F ")+QByteArray::number(*target_)+'\n' : QByteArray("f\n"));
		return;
	}

	if (ptt_)
	{
		if (line != "RPRT 0")
		{
			finish(0, tr("Rigctld rejected PTT: %1").arg(QString::fromLatin1(line)));
		}
		else
		{
			finish(0);
		}
	}
	else if (target_)
	{
		if (line != "RPRT 0")
		{
			finish(0, tr("Rigctld rejected tuning: %1").arg(QString::fromLatin1(line)));
			return;
		}
		target_.reset();
		send("f\n");
	}
	else
	{
		bool ok = false;
		const auto hz = line.toLongLong(&ok);
		if (!ok || hz <= 0)
		{
			finish(0, tr("Rigctld returned an invalid frequency: %1").arg(QString::fromLatin1(line)));
		}
		else
		{
			finish(hz);
		}
	}
}

RigControl::RigControl()
{
	socket_.setReadBufferSize(128);
	timeout_.setSingleShot(true);
	connect(&timeout_, &QTimer::timeout, this, [this]
	{
		finish(0, tr("Rigctld timed out."));
	});
	connect(&socket_, &QTcpSocket::connected, this, [this]
	{
		if (packetStage_ == 0)
		{
			send("M PKTUSB 3000\n");
		}
		else if (ptt_)
		{
			send(*ptt_ ? "T 1\n" : "T 0\n");
		}
		else
		{
			send(target_ ? QByteArray("F ") + QByteArray::number(*target_) + '\n' : QByteArray("f\n"));
		}
	});

	connect(&socket_, &QTcpSocket::readyRead, this, [this]
	{
		while (completed_ && socket_.canReadLine())
		{
			read();
		}
	});

	connect(&socket_, &QTcpSocket::errorOccurred, this, [this]
	{
		finish(0, tr("Rigctld connection failed: %1").arg(socket_.errorString()));
	});
}

bool RigControl::busy() const
{
	return bool(completed_);
}

void RigControl::request(quint16 port, std::optional<qint64> frequency, Result completed)
{
	if (busy())
	{
		completed(0, tr("A rig command is already in progress."));
		return;
	}
	target_ = frequency;
	ptt_.reset();
	packetStage_ = -1;
	completed_ = std::move(completed);
	timeout_.start(5000);
	socket_.connectToHost(QHostAddress::LocalHost, port);
}

void RigControl::requestPacket(quint16 port, std::optional<qint64> frequency, Result completed)
{
	if (busy())
	{
		completed(0, tr("A rig command is already in progress."));
		return;
	}

	target_ = frequency;
	ptt_.reset();
	packetStage_ = 0;
	completed_ = std::move(completed);
	timeout_.start(5000);
	socket_.connectToHost(QHostAddress::LocalHost, port);
}

void RigControl::setPtt(quint16 port, bool transmit, std::function<void(QString)> completed)
{
	if (busy())
	{
		completed(tr("A rig command is already in progress."));
		return;
	}

	target_.reset();
	ptt_ = transmit;
	completed_ = [completed = std::move(completed)](qint64, QString error)
	{
		completed(std::move(error));
	};
	timeout_.start(transmit ? 500 : 1500);
	socket_.connectToHost(QHostAddress::LocalHost, port);
}

