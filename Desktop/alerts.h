#pragma once
#include <QHash>
#include <QString>
#include <optional>

enum Level { Unknown = -1, Quiet, Threat, Alarm };
using Levels = QHash<QString, Level>;
QString key(QString name);
std::optional<Levels> parseAlerts(const QByteArray &data);
QString communityKey(QString name);
