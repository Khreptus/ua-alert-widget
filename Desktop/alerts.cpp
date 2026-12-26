#include "alerts.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QString key(QString name) {
  return name.simplified()
      .replace(QChar(0x2019), QChar(39))
      .replace(QChar(0x02bc), QChar(39));
}

std::optional<Levels> parseAlerts(const QByteArray &data) {
  const auto rows = QJsonDocument::fromJson(data).object().value("alerts");
  if (!rows.isArray())
    return {};
  Levels levels;
  for (auto row : rows.toArray()) {
    const auto region = row.toObject();
    QString name = key(region.value("regionName").toString());
    if (name.endsWith(" громада"))
      name = communityKey(name);
    const auto active = region.value("activeAlerts");
    if (name.isEmpty() || !active.isArray())
      return {};
    for (auto item : active.toArray()) {
      auto alert = item.toObject();
      QString type = alert.value("type").toString();
      if (type.isEmpty())
        return {};
      if (type != "AIR")
        continue;
      auto details = alert.value("activeAlertLevels").toArray();
      Level level = details.isEmpty() ? Alarm : Threat;
      for (auto entry : details) {
        auto color = entry.toObject().value("alertLevel").toString().toLower();
        if (color != "orange" && color != "yellow")
          level = Alarm;
      }
      levels[name] = std::max(levels.value(name, Quiet), level);
    }
  }
  return levels;
}

// Feed names can include the city and omit the administrative category.
QString communityKey(QString name) {
  name = key(name);
  if (name.startsWith("м. ") && name.contains(" та "))
    name = name.section(" та ", 1);
  for (auto word : {" територіальна ", " міська ", " сільська ", " селищна "})
    name.replace(word, " ");
  return name;
}
