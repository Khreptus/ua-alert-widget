#pragma once
#include "alerts.h"
#include <QList>
#include <QPointF>

enum class Feed { Ukraine, Dimap, Neptun, Radar };
struct Target {
  double lat, lon;
  QString type;
  double heading = -1;
  int count = 1;
  qint64 seen = 0;
  QString source;
  double speed = 0;
};
using Targets = QList<Target>;
std::optional<Levels> backupAlerts(Feed source, const QByteArray &data);
std::optional<Targets> parseTargets(Feed source, const QByteArray &data,
                                    qint64 now);
std::optional<Targets> combine(const std::optional<Targets> &dimap,
                               const std::optional<Targets> &ua,
                               const std::optional<Targets> &neptun,
                               qint64 now);
QPointF project(const Target &t, double g, double ox, double oy);
