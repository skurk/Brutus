#include "RemoteWebServer.h"
#include "RemoteWebPageHtml.h"

#include <QCryptographicHash>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QTcpSocket>
#include <QTimer>
#include <QtEndian>

#include <memory>
#include <utility>

namespace Brutus
{
	namespace
	{
		constexpr qsizetype maxHeaderBytes = 16 * 1024;
		constexpr qsizetype maxBodyBytes = 4 * 1024;
		constexpr int idleTimeoutMs = 10000;

		enum class Parsed
		{
			incomplete,
			complete,
			rejected
		};

		struct Request
		{
			QByteArray method;
			QByteArray target;
			QByteArray body;
			bool websocketUpgrade = false;
			QByteArray websocketKey;
		};

		const char *reason(int status)
		{
			switch (status)
			{
				case 200: return "OK";
				case 400: return "Bad Request";
				case 404: return "Not Found";
				case 405: return "Method Not Allowed";
				case 413: return "Payload Too Large";
				case 431: return "Request Header Fields Too Large";
				case 501: return "Not Implemented";
				case 503: return "Service Unavailable";
				default: return "Error";
			}
		}

		QByteArray pathOf(const QByteArray &target)
		{
			const auto query = target.indexOf('?');
			return query < 0 ? target : target.left(query);
		}

		template <typename T>
		void appendLittleEndian(QByteArray &out, T value)
		{
			const T encoded = qToLittleEndian<T>(value);
			out.append(reinterpret_cast<const char *>(&encoded), int(sizeof(T)));
		}

		template <typename T>
		void appendBigEndian(QByteArray &out, T value)
		{
			const T encoded = qToBigEndian<T>(value);
			out.append(reinterpret_cast<const char *>(&encoded), int(sizeof(T)));
		}

		// Server frames are unmasked: FIN bit and opcode, then a 7-, 16- or 64-bit length.
		QByteArray webSocketFrame(quint8 opcode, const QByteArray &payload)
		{
			QByteArray frame;
			frame.append(static_cast<char>(0x80 | opcode));
			const auto length = payload.size();
			if (length < 126)
			{
				frame.append(static_cast<char>(length));
			}
			else if (length <= 65535)
			{
				frame.append(static_cast<char>(126));
				appendBigEndian<quint16>(frame, quint16(length));
			}
			else
			{
				frame.append(static_cast<char>(127));
				appendBigEndian<quint64>(frame, quint64(length));
			}
			return frame + payload;
		}

		// int64 latest serial, int32 row count, int32 bins, then the RGB rows oldest first; all little-endian.
		QByteArray waterfallMessage(const RemoteWebServer::RowBatch &batch)
		{
			QByteArray message;
			message.reserve(16 + batch.rgb.size());
			appendLittleEndian<qint64>(message, batch.latest);
			appendLittleEndian<qint32>(message, batch.count);
			appendLittleEndian<qint32>(message, batch.bins);
			message.append(batch.rgb);
			return message;
		}

		// Reads masked client frames: answers pings, closes on close frames and on frames over 4096 bytes.
		void readClientFrames(QTcpSocket *socket, QByteArray &buffer)
		{
			buffer.append(socket->readAll());
			while (buffer.size() >= 2)
			{
				const auto first = quint8(buffer[0]);
				const auto second = quint8(buffer[1]);
				const int opcode = first & 0x0F;
				const bool masked = (second & 0x80) != 0;
				quint64 length = second & 0x7F;
				qsizetype offset = 2;
				if (length == 126)
				{
					if (buffer.size() < 4)
					{
						return;
					}
					length = (quint64(quint8(buffer[2])) << 8) | quint8(buffer[3]);
					offset = 4;
				}
				else if (length == 127)
				{
					if (buffer.size() < 10)
					{
						return;
					}
					length = 0;
					for (int i = 0; i < 8; ++i)
					{
						length = (length << 8) | quint8(buffer[2 + i]);
					}
					offset = 10;
				}
				if (length > 4096)
				{
					socket->abort();
					return;
				}
				const qsizetype payloadOffset = offset + (masked ? 4 : 0);
				if (buffer.size() < payloadOffset + qsizetype(length))
				{
					return;
				}
				QByteArray payload = buffer.mid(payloadOffset, qsizetype(length));
				if (masked)
				{
					const QByteArray key = buffer.mid(offset, 4);
					for (qsizetype i = 0; i < payload.size(); ++i)
					{
						payload[i] = static_cast<char>(payload[i] ^ key[i % 4]);
					}
				}
				buffer.remove(0, payloadOffset + qsizetype(length));
				if (opcode == 0x8)
				{
					socket->write(webSocketFrame(0x8, {}));
					socket->disconnectFromHost();
					return;
				}
				if (opcode == 0x9)
				{
					socket->write(webSocketFrame(0xA, payload));
				}
			}
		}

		QByteArray httpResponse(int status, const QByteArray &type, const QByteArray &body, const QByteArray &extraHeaders = {})
		{
			QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + " " + reason(status) + "\r\n";
			head += "Content-Type: " + type + "\r\n";
			head += "Content-Length: " + QByteArray::number(int(body.size())) + "\r\n";
			head += extraHeaders;
			head += "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
			return head + body;
		}

		QByteArray textResponse(int status, const char *text, const QByteArray &extraHeaders = {})
		{
			return httpResponse(status, "text/plain; charset=utf-8", text, extraHeaders);
		}

		QByteArray methodNotAllowed(const char *allowed)
		{
			return textResponse(405, "Method not allowed", "Allow: " + QByteArray(allowed) + "\r\n");
		}

		QByteArray jsonResponse(int status, const QJsonObject &object)
		{
			return httpResponse(status, "application/json", QJsonDocument(object).toJson(QJsonDocument::Compact));
		}

		QJsonObject resultObject(bool ok, const QString &message)
		{
			QJsonObject object;
			object.insert(QStringLiteral("ok"), ok);
			object.insert(QStringLiteral("message"), message);
			return object;
		}

		// Reads the request line, headers and Content-Length body. Sets status when the request must be refused.
		Parsed parseRequest(const QByteArray &data, Request &request, int &status)
		{
			const auto headerEnd = data.indexOf("\r\n\r\n");
			if (headerEnd < 0)
			{
				if (data.size() > maxHeaderBytes)
				{
					status = 431;
					return Parsed::rejected;
				}
				return Parsed::incomplete;
			}
			if (headerEnd > maxHeaderBytes)
			{
				status = 431;
				return Parsed::rejected;
			}

			const auto lines = data.left(headerEnd).split('\n');
			const auto requestLine = lines.value(0).trimmed().split(' ');
			if (requestLine.size() != 3 || !requestLine[2].startsWith("HTTP/1."))
			{
				status = 400;
				return Parsed::rejected;
			}
			request.method = requestLine[0];
			request.target = requestLine[1];

			qsizetype length = 0;
			for (qsizetype i = 1; i < lines.size(); ++i)
			{
				const auto header = lines[i].trimmed();
				const auto colon = header.indexOf(':');
				if (colon < 0)
				{
					continue;
				}
				const auto name = header.left(colon).trimmed().toLower();
				if (name == "upgrade")
				{
					request.websocketUpgrade = header.mid(colon + 1).trimmed().toLower() == "websocket";
				}
				if (name == "sec-websocket-key")
				{
					request.websocketKey = header.mid(colon + 1).trimmed();
				}
				if (name == "transfer-encoding")
				{
					status = 501;
					return Parsed::rejected;
				}
				if (name == "content-length")
				{
					bool ok = false;
					length = header.mid(colon + 1).trimmed().toLongLong(&ok);
					if (!ok || length < 0)
					{
						status = 400;
						return Parsed::rejected;
					}
					if (length > maxBodyBytes)
					{
						status = 413;
						return Parsed::rejected;
					}
				}
			}

			const auto bodyStart = headerEnd + 4;
			if (data.size() - bodyStart < length)
			{
				return Parsed::incomplete;
			}
			request.body = data.mid(bodyStart, length);
			return Parsed::complete;
		}
	}

	RemoteWebServer::RemoteWebServer()
	{
		QObject::connect(&server_, &QTcpServer::newConnection, [this]
		{
			onNewConnection();
		});
	}

	RemoteWebServer::~RemoteWebServer()
	{
		stop();
	}

	void RemoteWebServer::setHandlers(StateProvider state, ImageProvider image, FrameProvider frame, RowsProvider rows, CommandHandler command)
	{
		state_ = std::move(state);
		image_ = std::move(image);
		frame_ = std::move(frame);
		rows_ = std::move(rows);
		command_ = std::move(command);
	}

	bool RemoteWebServer::start(quint16 port, QString *error)
	{
		stop();
		if (server_.listen(QHostAddress::Any, port))
		{
			return true;
		}
		if (error)
		{
			*error = server_.errorString();
		}
		return false;
	}

	void RemoteWebServer::stop()
	{
		server_.close();
		for (auto *socket : server_.findChildren<QTcpSocket *>())
		{
			socket->abort();
		}
	}

	void RemoteWebServer::onNewConnection()
	{
		while (auto *socket = server_.nextPendingConnection())
		{
			socket->setParent(&server_);
			auto received = std::make_shared<QByteArray>();
			auto answered = std::make_shared<bool>(false);
			auto reader = std::make_shared<QMetaObject::Connection>();

			*reader = QObject::connect(socket, &QTcpSocket::readyRead, [this, socket, received, answered, reader]
			{
				if (*answered)
				{
					return;
				}
				received->append(socket->readAll());
				Request request;
				int status = 400;
				const auto parsed = parseRequest(*received, request, status);
				if (parsed == Parsed::incomplete)
				{
					return;
				}
				*answered = true;
				if (parsed == Parsed::complete && request.method == "GET" && pathOf(request.target) == "/api/waterfall.mjpeg")
				{
					startStream(socket);
					return;
				}
				if (parsed == Parsed::complete && request.method == "GET" && pathOf(request.target) == "/api/waterfall.ws")
				{
					if (!request.websocketUpgrade || request.websocketKey.isEmpty())
					{
						socket->write(textResponse(400, "Expected a WebSocket upgrade request."));
						socket->disconnectFromHost();
						return;
					}
					// From here on the socket carries WebSocket frames, so the request reader is replaced.
					QObject::disconnect(*reader);
					auto frames = std::make_shared<QByteArray>();
					QObject::connect(socket, &QTcpSocket::readyRead, [socket, frames]
					{
						readClientFrames(socket, *frames);
					});
					readClientFrames(socket, *frames);
					startSocket(socket, request.websocketKey);
					return;
				}
				const auto response = parsed == Parsed::rejected
					? textResponse(status, reason(status))
					: route(request.method, request.target, request.body);
				socket->write(response);
				socket->disconnectFromHost();
			});
			QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
			QTimer::singleShot(idleTimeoutMs, socket, [socket, answered]
			{
				if (!*answered)
				{
					socket->abort();
				}
			});
		}
	}

	void RemoteWebServer::startStream(QTcpSocket *socket)
	{
		// No Content-Length: the response is a multipart stream that ends when the client disconnects.
		socket->write("HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace; boundary=frame\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n");

		auto *timer = new QTimer(socket);
		timer->setInterval(50);
		QObject::connect(socket, &QTcpSocket::disconnected, timer, &QTimer::stop);
		QObject::connect(socket, &QTcpSocket::errorOccurred, socket, [socket]
		{
			socket->abort();
		});
		QObject::connect(timer, &QTimer::timeout, socket, [socket, frame = frame_]
		{
			// Skip this frame while the previous one is still queued, so a slow client cannot build a backlog.
			if (socket->bytesToWrite() > 0 || !frame)
			{
				return;
			}
			const auto jpeg = frame();
			if (jpeg.isEmpty())
			{
				return;
			}
			socket->write("--frame\r\nContent-Type: image/jpeg\r\nContent-Length: " + QByteArray::number(int(jpeg.size())) + "\r\n\r\n" + jpeg + "\r\n");
		});
		timer->start();
	}

	void RemoteWebServer::startSocket(QTcpSocket *socket, const QByteArray &key)
	{
		const auto accept = QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64();
		socket->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n");

		auto *timer = new QTimer(socket);
		timer->setInterval(50);
		QObject::connect(socket, &QTcpSocket::disconnected, timer, &QTimer::stop);
		QObject::connect(socket, &QTcpSocket::errorOccurred, socket, [socket]
		{
			socket->abort();
		});
		auto last = std::make_shared<qint64>(0);
		QObject::connect(timer, &QTimer::timeout, socket, [socket, rows = rows_, last]
		{
			// Skip this tick while more than 1 MB is still queued, so a slow client cannot build a backlog.
			if (!rows || socket->bytesToWrite() > 1024 * 1024)
			{
				return;
			}
			const auto batch = rows(*last);
			if (batch.count <= 0)
			{
				return;
			}
			*last = batch.latest;
			socket->write(webSocketFrame(0x2, waterfallMessage(batch)));
		});
		timer->start();
	}

	QByteArray RemoteWebServer::route(const QByteArray &method, const QByteArray &target, const QByteArray &body) const
	{
		const auto query = target.indexOf('?');
		const auto path = query < 0 ? target : target.left(query);

		if (path == "/")
		{
			if (method != "GET")
			{
				return methodNotAllowed("GET");
			}
//			static const QByteArray page(kRemotePage, qsizetype(sizeof(kRemotePage)-1));
			static const QByteArray page(kRemotePage.data(), kRemotePage.size() - 1);
			return httpResponse(200, "text/html; charset=utf-8", page);
		}

		if (path == "/api/waterfall.ws")
		{
			return methodNotAllowed("GET");
		}

		if (path == "/api/waterfall.mjpeg")
		{
			return methodNotAllowed("GET");
		}

		if (path == "/api/waterfall.png")
		{
			if (method != "GET")
			{
				return methodNotAllowed("GET");
			}
			const auto png = image_ ? image_() : QByteArray();
			return png.isEmpty() ? textResponse(503, "Waterfall not available") : httpResponse(200, "image/png", png);
		}

		if (path == "/api/state")
		{
			if (method != "GET")
			{
				return methodNotAllowed("GET");
			}
			return jsonResponse(200, state_ ? state_() : QJsonObject());
		}

		if (path == "/api/command")
		{
			if (method != "POST")
			{
				return methodNotAllowed("POST");
			}

			QJsonParseError error;
			const auto document = QJsonDocument::fromJson(body, &error);
			if (error.error != QJsonParseError::NoError || !document.isObject())
			{
				return jsonResponse(400, resultObject(false, QStringLiteral("Request body must be a JSON object.")));
			}

			const auto object = document.object();
			const auto command = object.value(QStringLiteral("command"));
			if (!command.isString())
			{
				return jsonResponse(400, resultObject(false, QStringLiteral("Missing command.")));
			}


			const auto result = command_
				? command_(command.toString(), object.value(QStringLiteral("value")))
				: CommandResult{false, QStringLiteral("Commands are not available.")};

			return jsonResponse(200, resultObject(result.ok, result.message));
		}

		return textResponse(404, "Not found");
	}
}
