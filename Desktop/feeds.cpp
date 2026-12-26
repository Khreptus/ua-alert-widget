#include "feeds.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtMath>
#include <cmath>

std::optional<Levels> backupAlerts(Feed source, const QByteArray &data) {
  auto doc = QJsonDocument::fromJson(data);
  Levels levels;
  auto add = [&](QString name, Level level) {
    name = key(name);
    if (name.endsWith(" громада"))
      name = communityKey(name);
    if (level > Quiet)
      levels[name] = std::max(levels.value(name, Quiet), level);
  };
  if (source == Feed::Dimap) {
    const auto rows = doc.object().value("alerts");
    if (!doc.isArray() && !rows.isArray())
      return {};
    for (auto item : doc.isArray() ? doc.array() : rows.toArray()) {
      auto r = item.toObject();
      auto name = r.value("region").toString();
      if (name.trimmed().isEmpty())
        return {};
      if (r.value("alertType").toString("air").toLower() != "air")
        continue;
      auto color = r.value("color").toString().toLower();
      if (color == "red")
        add(name, Alarm);
      else if (color == "yellow" || color == "orange")
        add(name, Threat);
      else
        return {};
    }
  } else if (source == Feed::Radar) {
    const auto zones = doc.object().value("mapZoneStates");
    if (!zones.isObject())
      return {};
    auto obj = zones.toObject();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
      auto r = it.value().toObject();
      auto name = it.key().section('|', 0, 0);
      auto level = r.value("level").toString().toLower();
      if (name.trimmed().isEmpty() ||
          (!r.value("alerted").isBool() && level.isEmpty()))
        return {};
      if (level == "yellow" || level == "orange")
        add(name, Threat);
      else if (r.value("alerted").toBool() || level == "red")
        add(name, Alarm);
    }
  } else
    return {};
  return levels;
}

namespace {
QJsonValue field(const QJsonObject &obj, QStringList names) {
  for (const auto &name : names)
    if (obj.value(name).isDouble() || !obj.value(name).toString().isEmpty())
      return obj.value(name);
  return QJsonValue::Undefined;
}
double number(QJsonValue v, double fallback) {
  bool ok = false;
  double n = v.toVariant().toDouble(&ok);
  return ok && std::isfinite(n) ? n : fallback;
}
qint64 timestamp(QJsonValue v, qint64 fallback) {
  if (v.isUndefined())
    return fallback;
  double n = number(v, -1);
  if (n > 0 && n < 1e14)
    return qint64(n > 1e12 ? n / 1000 : n);
  auto dt = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
  return dt.isValid() ? dt.toSecsSinceEpoch() : 0;
}
bool excluded(QString s) {
  s = s.toLower();
  for (auto word : {"fpv", "lancet", "ланцет", "molnia", "молнія"})
    if (s.contains(word))
      return true;
  return false;
}
bool fresh(const Target &t, qint64 now) {
  return t.seen > now - 300 && t.seen <= now + 60;
}
double distanceKm(const Target &a, const Target &b) {
  const double lat = qDegreesToRadians(a.lat - b.lat) / 2;
  const double lon = qDegreesToRadians(a.lon - b.lon) / 2;
  const double h = qPow(qSin(lat), 2) + qCos(qDegreesToRadians(a.lat)) *
                                            qCos(qDegreesToRadians(b.lat)) *
                                            qPow(qSin(lon), 2);
  return 12742 * qAsin(qSqrt(std::clamp(h, 0., 1.)));
}
void enrich(Targets &primary, Targets other, double radius, bool requireMatch,
            qint64 now) {
  for (auto i = primary.begin(); i != primary.end();) {
    int match = -1;
    double closest = radius;
    for (int j = 0; j < other.size(); ++j) {
      const auto &t = other.at(j);
      if (!fresh(t, now))
        continue;
      if (i->heading >= 0 && t.heading >= 0 &&
          std::abs(std::remainder(t.heading - i->heading, 360.)) >= 30)
        continue;
      double km = distanceKm(*i, t);
      if (km < closest) {
        closest = km;
        match = j;
      }
    }
    if (match >= 0) {
      auto t = other.takeAt(match);
      if (i->heading < 0)
        i->heading = t.heading;
      if (i->type.isEmpty() || i->type == "unknown")
        i->type = t.type;
      if (i->speed <= 0)
        i->speed = t.speed;
      i->source += " + " + t.source;
    } else if (requireMatch) {
      i = primary.erase(i);
      continue;
    }
    ++i;
  }
}
} // namespace

std::optional<Targets> parseTargets(Feed source, const QByteArray &data,
                                    qint64 now) {
  auto doc = QJsonDocument::fromJson(data);
  auto root = doc.object();
  QJsonArray rows;
  QString label;
  if (source == Feed::Ukraine) {
    auto loc = root.value("locations").toObject();
    if (!loc.value("targets").isArray() &&
        !loc.value("targetsPoints").isArray())
      return {};
    rows = loc.value("targets").toArray();
    for (auto item : loc.value("targetsPoints").toArray())
      rows.append(item);
    label = "UkraineAlarm";
  } else if (source == Feed::Neptun) {
    if (!root.value("threats").isArray())
      return {};
    rows = root.value("threats").toArray();
    label = "Neptun";
  } else if (source == Feed::Dimap) {
    if (!doc.isArray() && !root.value("targets").isArray())
      return {};
    rows = doc.isArray() ? doc.array() : root.value("targets").toArray();
    label = "Dimap";
  } else
    return {};
  Targets result;
  bool recognized = rows.isEmpty();
  for (auto item : rows) {
    auto r = item.toObject();
    if (r.value("status").toString("active") != "active") {
      recognized = true;
      continue;
    }
    auto point = r.value("point").toObject();
    if (point.isEmpty())
      point = r.value("location").toObject();
    if (point.isEmpty())
      point = r;
    double lat = number(field(point, {"lat", "latitude"}), 999);
    double lon = number(field(point, {"lng", "lon", "longitude"}), 999);
    if (std::abs(lat) > 85 || std::abs(lon) > 180)
      continue;
    recognized = true;
    QString type =
        field(r, {"type", "targetType", "kind", "title"}).toString().left(64);
    if (excluded(type + " " + r.value("title").toString() + " " +
                 r.value("name").toString()))
      continue;
    Target t{lat, lon, type};
    t.source = label;
    t.seen = timestamp(field(r, {"lastSeen", "updatedAt", "lastUpdate",
                                 "lastSeenAt", "timestamp", "time"}),
                       now);
    if (!fresh(t, now))
      continue;
    t.heading = number(
        field(r, {"bearing", "course", "direction", "heading", "azimuth"}), -1);
    if (t.heading < 0 || t.heading > 360)
      t.heading = -1;
    t.speed =
        std::clamp(number(field(r, {"speed", "speedKmh"}), 0), 0., 30000.);
    t.count = int(std::clamp(number(r.value("count"), 1), 1., 999.));
    result.append(t);
    if (result.size() >= 1000)
      break;
  }
  if (!recognized)
    return {};
  return result;
}

std::optional<Targets> combine(const std::optional<Targets> &dimap,
                               const std::optional<Targets> &ua,
                               const std::optional<Targets> &neptun,
                               qint64 now) {
  if (!dimap && (!ua || !neptun))
    return {};
  Targets result = dimap ? *dimap : *ua;
  result.removeIf([now](const Target &t) { return !fresh(t, now); });
  if (dimap && ua)
    enrich(result, *ua, 10, false, now);
  if (neptun)
    enrich(result, *neptun, 15, !dimap, now);
  return result;
}

QPointF project(const Target &t, double g, double ox, double oy) {
  double r = qDegreesToRadians(t.lat);
  return {(t.lon + 180) / 360 * 256 * g - ox,
          (1 - std::asinh(std::tan(r)) / qDegreesToRadians(180.)) * 128 * g -
              oy};
}
