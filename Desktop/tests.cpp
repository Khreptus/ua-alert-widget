#include "feeds.h"
#include "viewport.h"
#include <cstdio>
#define CHECK(expr)                                                            \
  if (!(expr)) {                                                               \
    std::fprintf(stderr, "Failed: %s\n", #expr);                               \
    return 1;                                                                  \
  }
int main() {
  Viewport v;
  v.base = 368. / 680;
  const QPointF anchor(130, 172);
  const auto original = v.matrix().inverted().map(anchor);
  v.scaleAt(anchor, 3);
  CHECK(QLineF(anchor, v.matrix().map(original)).length() < 1e-6)
  v.pan({-18, 9});
  CHECK(QLineF(anchor + QPointF(-18, 9), v.matrix().map(original)).length() <
        1e-6)
  v.scaleAt(anchor, 100);
  CHECK(v.zoom == 12)
  v.pan({99999, -99999});
  CHECK(v.offset == QPointF(0, -11 * v.bounds.height()))
  v.scaleAt(anchor, -100);
  CHECK(v.zoom == 1 && v.offset.isNull())
  v.scaleAt(anchor, 1);
  v.reset();
  CHECK(v.zoom == 1 && v.offset.isNull())
  CHECK(communityKey("м. Харків та Харківська територіальна громада") ==
        communityKey("Харківська міська громада"))
  CHECK(!parseAlerts("invalid"))
  CHECK(!parseAlerts("{}"))
  CHECK(!parseAlerts(R"({"alerts":[{}]})"))
  CHECK(parseAlerts(R"({"alerts":[]})")->isEmpty())
  auto result = parseAlerts(R"({"alerts":[
      {"regionName":"Куп’янський район","activeAlerts":[{"type":"AIR","activeAlertLevels":[{"alertLevel":"Yellow"}]}]},
      {"regionName":"B","activeAlerts":[{"type":"AIR"},{"type":"AIR","activeAlertLevels":[{"alertLevel":"Orange"}]}]},
      {"regionName":"C","activeAlerts":[{"type":"ARTILLERY"}]}
    ]})");
  CHECK(result && result->size() == 2)
  CHECK(result->value("Куп'янський район") == Threat)
  CHECK(result->value("B") == Alarm)
  auto dmAlerts = backupAlerts(
      Feed::Dimap,
      R"({"alerts":[{"region":"A","color":"orange","alertType":"air"},{"region":"B","color":"red","alertType":"artillery"}]})");
  CHECK(dmAlerts && dmAlerts->size() == 1 && dmAlerts->value("A") == Threat)
  CHECK(!backupAlerts(Feed::Dimap, "{}"))
  CHECK(!backupAlerts(Feed::Radar, R"({"mapZoneStates":[]})"))
  auto radar = backupAlerts(
      Feed::Radar,
      R"({"mapZoneStates":{"A|1":{"alerted":true},"B":{"level":"yellow"}}})");
  CHECK(radar && radar->value("A") == Alarm && radar->value("B") == Threat)
  constexpr qint64 now = 1700000000;
  auto dm = parseTargets(
      Feed::Dimap,
      R"({"targets":[{"lat":50,"lng":30,"type":"shahed","count":3,"lastSeen":"2023-11-14T22:13:20Z"},{"lat":50,"lng":31,"type":"fpv"},{"lat":50,"lng":32,"lastSeen":1699999700}]})",
      now);
  CHECK(dm && dm->size() == 1 && dm->first().count == 3)
  auto ua = parseTargets(
      Feed::Ukraine,
      R"({"locations":{"targetsPoints":[{"point":{"lat":"50","lon":"30"},"direction":355}]}})",
      now);
  auto np = parseTargets(
      Feed::Neptun,
      R"({"threats":[{"lat":50.01,"lon":30,"heading":5,"updatedAt":1700000000000},{"lat":50,"lon":30,"status":"inactive"}]})",
      now);
  CHECK(ua && np && ua->size() == 1 && np->size() == 1)
  auto enriched = combine(dm, ua, np, now);
  CHECK(enriched && enriched->size() == 1 && enriched->first().heading == 355)
  CHECK(!combine({}, ua, {}, now))
  CHECK(combine(Targets{}, ua, np, now)->isEmpty())
  CHECK(combine({}, ua, np, now)->size() == 1)
  CHECK(combine({}, ua, np, now + 300)->isEmpty())
  np->first().heading = 90;
  CHECK(combine({}, ua, np, now)->isEmpty())
  np->first().heading = 5;
  np->first().lat = 51;
  CHECK(combine({}, ua, np, now)->isEmpty())
  CHECK(
      !parseTargets(Feed::Dimap, R"({"targets":[{"lat":100,"lon":30}]})", now))
  CHECK(project({0, 0, "test"}, 1, 0, 0) == QPointF(128, 128))
}
