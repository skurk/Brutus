#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <optional>
#include "ADIF.h"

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

	QByteArray bytes;

	if (original == 0)
	{
		bytes = "<ADIF_VER:5>3.1.6 <PROGRAMID:6>BRUTUS <EOH>\n";
	}
	bytes += fields.join(' ').toLatin1()+'\n';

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

