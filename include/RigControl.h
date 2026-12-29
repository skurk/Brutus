#pragma once

#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>

#include <functional>
#include <optional>
#include <utility>

class RigControl final : public QObject
{
	QTcpSocket socket_;
	QTimer timeout_;
	std::optional<qint64> target_;
	std::optional<bool> ptt_;
	int packetStage_{-1};
	using Result = std::function<void(qint64, QString)>;
	Result completed_;

	private:
		void finish(qint64 hz, QString error);
		void send(const QByteArray &command);
		void read();

	public:
		RigControl();
		bool busy() const;
		void request(quint16 port, std::optional<qint64> frequency, Result completed);
		void requestPacket(quint16 port, std::optional<qint64> frequency, Result completed);
		void setPtt(quint16 port, bool transmit, std::function<void(QString)> completed);

};
