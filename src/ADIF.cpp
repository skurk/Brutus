#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QSaveFile>
#include <QStringList>
#include <QTimeZone>
#include <cmath>
#include <optional>
#include <set>
#include "ADIF.h"

namespace Brutus
{
	constexpr auto adifHeader = "<ADIF_VER:5>3.1.6 <PROGRAMID:6>BRUTUS <EOH>\n";

	std::optional<QDateTime> utcTimestamp(
		const QMap<QString,
		QString> &fields,
		const QString &dateName,
		const QString &timeName)
	{
		const auto date = QDate::fromString(fields.value(dateName), QStringLiteral("yyyyMMdd"));
		const auto time = QTime::fromString(fields.value(timeName), QStringLiteral("HHmmss"));
		if (!date.isValid() || !time.isValid())
		{
			return std::nullopt;
		}
		return QDateTime(date, time, QTimeZone::utc());
	}

	std::optional<int> parseReport(
		const QMap<QString,
		QString> &fields,
		const QString &name)
	{
		bool ok = false;
		const int value = fields.value(name).toInt(&ok);
		return ok ? std::optional<int>(value) : std::nullopt;
	}

	std::optional<ADIFContact> parseContact(
		const QMap<QString,
		QString> &fields)
	{
		const auto started = utcTimestamp(fields, "QSO_DATE", "TIME_ON");
		if (!fields.contains("CALL") || !started)
		{
			return std::nullopt;
		}

		const auto ended = utcTimestamp(fields, "QSO_DATE_OFF", "TIME_OFF");
		bool ok = false;
		const double mhz = fields.value("FREQ").toDouble(&ok);

		return ADIFContact
		{
			fields.value("CALL"),
			fields.value("STATION_CALLSIGN"),
			ok ? std::llround(mhz * 1e6) : 0,
			*started,
			ended ? *ended : *started,
			parseReport(fields, "RST_SENT"),
			parseReport(fields, "RST_RCVD"),
			fields.value("APP_BRUTUS_PROTOCOL").contains("(simulated)")
		};
	}

	struct RawRecord
	{
		QString raw;
		std::optional<ADIFContact> contact;
	};

	int bodyStart(const QString &text)
	{
		const auto header = text.indexOf(QStringLiteral("<EOH>"), 0, Qt::CaseInsensitive);
		return header < 0 ? 0 : header + int(QStringLiteral("<EOH>").size());
	}

	std::vector<RawRecord> rawRecords(const QString &text)
	{
		std::vector<RawRecord> records;
		int start = bodyStart(text);
		int index = start;
		QMap<QString, QString> fields;

		while (index < text.size())
		{
			const int open = text.indexOf('<', index);
			if (open < 0)
			{
				break;
			}
			const int close = text.indexOf('>', open);
			if (close < 0)
			{
				break;
			}

			const QStringList parts = text.mid(open + 1, close - open - 1).split(':');
			if (parts.first().compare(QStringLiteral("EOR"), Qt::CaseInsensitive) == 0)
			{
				records.push_back({text.mid(start, close + 1 - start), parseContact(fields)});
				fields.clear();
				index = start = close + 1;
				continue;
			}

			bool ok = false;
			const int length = parts.size() >= 2 ? parts[1].toInt(&ok) : -1;
			if (!ok || length < 0 || close + 1 + length > text.size())
			{
				break;
			}
			fields[parts.first().toUpper()] = text.mid(close + 1, length);
			index = close + 1 + length;
		}

		if (start < text.size())
		{
			records.push_back({text.mid(start), std::nullopt});
		}
		return records;
	}

	std::vector<ADIFContact> readADIF(const QString &path)
	{
		std::vector<ADIFContact> contacts;
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly))
		{
			return contacts;
		}
	
		for (const auto &record : rawRecords(QString::fromLatin1(file.readAll())))
		{
			if (record.contact)
			{
				contacts.push_back(*record.contact);
			}
		}
		return contacts;
	}
	
	
	static QString formatADIFRecord(const ADIFContact &qso)
	{
		const auto field = [](const QString &name, const QString &value)
		{
			return QString("<%1:%2>%3")
					.arg(name)
					.arg(value.size())
					.arg(value);
		};
	
		const auto report = [&](const QString &name, std::optional<int> db)
		{
			if (!db)
			{
				return QString{};
			}
			return field(name,
						(*db>0?QStringLiteral("+"):*db<0?QStringLiteral("-"):QString{})+QString("%1")
						.arg(
							qAbs(*db),
							2,
							10,
							QChar('0')
						)
					);
		};
	
		const auto start = qso.started.toUTC();
		const auto end = qso.ended.toUTC();
	
		auto freq = QString::number(qso.dialHz/1e6, 'f', 6);
	
		while (freq.endsWith('0'))
		{
			freq.chop(1);
		}
	
		if (freq.endsWith('.'))
		{
			freq.chop(1);
		}
	
		QStringList fields
		{
			field("CALL", qso.station),
			field("STATION_CALLSIGN", qso.ownCall),
			field("QSO_DATE", start.toString("yyyyMMdd")),
			field("TIME_ON", start.toString("HHmmss")),
			field("QSO_DATE_OFF", end.toString("yyyyMMdd")),
			field("TIME_OFF", end.toString("HHmmss")),
			field("FREQ", freq), field("MODE","PSK"),
			field("APP_BRUTUS_PROTOCOL", qso.simulated ? "Brutus BPSK (simulated)" : "Brutus BPSK"),
			report("RST_SENT", qso.sent),
			report("RST_RCVD", qso.received),
			field("COMMENT", "SIMULATED - not an on-air contact"), "<EOR>"
		};
		fields.removeAll(QString{});
	
		return fields.join(' ');
	}
	
	QString appendADIF(const QString &path, const ADIFContact &qso)
	{
		if (!QDir().mkpath(QFileInfo(path).absolutePath()))
		{
			return QStringLiteral("Could not create the ADIF directory.");
		}
	
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
		{
			return file.errorString();
		}
	
		const auto original = file.size();
	
		QByteArray bytes;
	
		if (original == 0)
		{
			bytes = adifHeader;
		}
		bytes += formatADIFRecord(qso).toLatin1()+'\n';
	
		if (file.write(bytes) == bytes.size() && file.flush())
		{
			return {};
		}
	
		const auto error = file.errorString();
	
		if (!file.resize(original))
		{
			return error + QStringLiteral(" The ADIF file may contain a partial record.");
		}
	
		return error;
	}
	
	QString copyADIF(const QString &source, const QString &destination)
	{
		if (!QFileInfo::exists(source))
		{
			return Brutus::writeADIFContacts(destination, {});
		}
		if (QFile::exists(destination) && !QFile::remove(destination))
		{
			return QStringLiteral("Could not replace the existing file.");
		}
		if (!QFile::copy(source, destination))
		{
			return QStringLiteral("Could not copy the ADIF log.");
		}
		return {};
	}
	
	QString writeADIFContacts(const QString &destination, const std::vector<ADIFContact> &contacts)
	{
		QByteArray bytes = adifHeader;
		for (const auto &contact : contacts)
		{
			bytes += formatADIFRecord(contact).toLatin1() + '\n';
		}
	
		QFile file(destination);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
		{
			return file.errorString();
		}
		if (file.write(bytes) != bytes.size())
		{
			return file.errorString();
		}
		return {};
	}
	
	QString removeADIF(const QString &path, const std::set<int> &indexes)
	{
		QFile source(path);
		if (!source.open(QIODevice::ReadOnly))
		{
			return source.errorString();
		}
		const QString text = QString::fromLatin1(source.readAll());
		source.close();
	
		QString kept = text.left(bodyStart(text));
		int contact = 0;
		for (const auto &record : rawRecords(text))
		{
			if (!record.contact)
			{
				kept += record.raw;
				continue;
			}
			if (!indexes.contains(contact))
			{
				kept += record.raw;
			}
			++contact;
		}
	
		QSaveFile output(path);
		if (!output.open(QIODevice::WriteOnly))
		{
			return output.errorString();
		}
		output.write(kept.toLatin1());
		if (!output.commit())
		{
			return output.errorString();
		}
		return {};
	}
	
	QString clearADIF(const QString &path)
	{
		QDir().mkpath(QFileInfo(path).absolutePath());
		QSaveFile output(path);
		if (!output.open(QIODevice::WriteOnly))
		{
			return output.errorString();
		}
		output.write(adifHeader);
		if (!output.commit())
		{
			return output.errorString();
		}
		return {};
	}
}

