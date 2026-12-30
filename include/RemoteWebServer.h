#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QTcpServer>

#include <functional>

class QTcpSocket;

namespace Brutus
{
	class RemoteWebServer
	{
		public:
			struct CommandResult
			{
				bool ok = false;
				QString message;
			};
			struct RowBatch
			{
				qint64 latest = 0;
				int count = 0;
				int bins = 0;
				QByteArray rgb;
			};
			using StateProvider = std::function<QJsonObject()>;
			using ImageProvider = std::function<QByteArray()>;
			using FrameProvider = std::function<QByteArray()>;
			using RowsProvider = std::function<RowBatch(qint64 since)>;
			using CommandHandler = std::function<CommandResult(const QString &command, const QJsonValue &value)>;

			RemoteWebServer();
			~RemoteWebServer();
			void setHandlers(StateProvider state, ImageProvider image, FrameProvider frame, RowsProvider rows, CommandHandler command);
			bool start(quint16 port, QString *error);
			void stop();
		private:
			void onNewConnection();
			void startStream(QTcpSocket *socket);
			void startSocket(QTcpSocket *socket, const QByteArray &key);
			QByteArray route(const QByteArray &method, const QByteArray &target, const QByteArray &body) const;

			QTcpServer server_;
			StateProvider state_;
			ImageProvider image_;
			CommandHandler command_;
			FrameProvider frame_;
			RowsProvider rows_;
	};
}
