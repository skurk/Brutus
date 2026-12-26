#pragma once

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <optional>

struct ADIFContact
{
	QString station, ownCall;
	qint64 dialHz;
	QDateTime started, ended;
	std::optional<int> sent, received;
	bool simulated;
};

QString appendADIF(const QString &path, const ADIFContact &qso);


