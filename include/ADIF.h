#pragma once

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <optional>
#include <set>
#include <vector>

namespace Brutus
{

	struct ADIFContact
	{
		QString station, ownCall;
		qint64 dialHz;
		QDateTime started, ended;
		std::optional<int> sent, received;
		bool simulated;
	};

	QString appendADIF(const QString &path, const ADIFContact &qso);

	std::vector<ADIFContact> readADIF(const QString &path);

	QString copyADIF(const QString &source, const QString &destination);
	QString writeADIFContacts(const QString &destination, const std::vector<ADIFContact> &contacts);
	QString removeADIF(const QString &path, const std::set<int> &indexes);
	QString clearADIF(const QString &path);
}


