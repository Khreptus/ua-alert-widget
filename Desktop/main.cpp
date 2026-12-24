#include "feeds.h"
#include "platform.h"
#include "preferences.h"
#include "viewport.h"
#include <QApplication>
#include <QMessageBox>
#include <QRegularExpression>
#include <QToolButton>
#include <QWheelEvent>
#include <functional>
#ifdef Q_OS_LINUX
#include <QDBusInterface>
#endif
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QSignalBlocker>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QToolTip>

namespace {
const QColor colors[] = {QColor("#37485e"), QColor("#ffc260"),
                         QColor("#fc5864")};
struct Shape {
  QString name, state;
  QPainterPath path;
};

QList<Shape> shapes(QJsonArray rows) {
  QList<Shape> result;
  for (auto row : rows) {
    auto obj = row.toObject();
    Shape shape{key(obj["name"].toString()), key(obj["oblast"].toString()), {}};
    for (auto ring : obj["rings"].toArray()) {
      auto points = ring.toArray();
      QPolygonF polygon;
      for (int i = 0; i + 1 < points.size(); i += 2)
        polygon << QPointF(points[i].toDouble(), points[i + 1].toDouble());
      shape.path.addPolygon(polygon);
      shape.path.closeSubpath();
    }
    result << shape;
  }
  return result;
}
} // namespace

class Widget : public QWidget {
  QSettings settings;
  QNetworkAccessManager network;
  QSystemTrayIcon tray{QApplication::windowIcon()};
  QMenu menu;
  QList<Shape> regions, states;
  QHash<QString, QStringList> communities;
  Levels levels;
  QString selected = settings.value("region", "м. Київ").toString();
  int corner = settings.value("corner", 1).toInt();
  bool sound = settings.value("sound", false).toBool();
  bool notify = settings.value("notify", true).toBool();
  bool pending = false, preview = false;
  QDateTime updated;
  Level previous = Unknown;
  Viewport view;
  std::optional<QPointF> drag;
  QStringList unmatched;

  Level level(const Shape &s) const {
    Level value =
        std::max(levels.value(s.name, Quiet), levels.value(s.state, Quiet));
    for (const auto &community : communities.value(s.name))
      value = std::max(value, levels.value(community, Quiet));
    return value;
  }
  Level local() const {
    if (updated.isNull())
      return Unknown;
    for (const auto &s : regions)
      if (s.name == selected)
        return level(s);
    return Unknown;
  }
  QString status() const {
    switch (local()) {
    case Alarm:
      return "Тривога";
    case Threat:
      return "Загроза";
    case Quiet:
      return "Немає позначки";
    default:
      return pending ? "Оновлення…" : "Немає даних";
    }
  }
  double g = 0, ox = 0, oy = 0;
  QString provider;
  bool showTargets = settings.value("targets", true).toBool(),
       fastPending = false, slowPending = false;
  struct Sample {
    std::optional<Targets> rows;
    qint64 received = 0;
    void set(Feed feed, const QByteArray &data) {
      received = QDateTime::currentSecsSinceEpoch();
      rows = parseTargets(feed, data, received);
    }
    std::optional<Targets> valid(qint64 now) const {
      return now >= received && now - received < 20 ? rows : std::nullopt;
    }
  } dm, ua, np;
  std::optional<Targets> targets;
  void merge() {
    auto now = QDateTime::currentSecsSinceEpoch();
    targets = combine(dm.valid(now), ua.valid(now), np.valid(now), now);
    update();
  }
  void get(QString url, QByteArray site, std::function<void(QByteArray)> done) {
    QNetworkRequest request{QUrl(url)};
    request.setRawHeader("Origin", site);
    request.setRawHeader("Referer", site + "/");
    request.setRawHeader("Cache-Control", "no-cache");
    request.setTransferTimeout(4500);
    auto reply = network.get(request);
    QTimer::singleShot(5000, reply, [reply] {
      if (reply->isRunning())
        reply->abort();
    });
    connect(reply, &QNetworkReply::readyRead, this, [reply] {
      if (reply->bytesAvailable() > 8000000)
        reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
      reply->deleteLater();
      done(reply->error() == QNetworkReply::NoError &&
                   reply->bytesAvailable() <= 8000000
               ? reply->readAll()
               : QByteArray{});
    });
  }
  void fast() {
    if (!showTargets || fastPending)
      return;
    fastPending = true;
    get("https://api.dimap.live/api/targets?_refresh=" +
            QString::number(QDateTime::currentMSecsSinceEpoch()),
        "https://dimap.live", [this](auto data) {
          fastPending = false;
          dm.set(Feed::Dimap, data);
          merge();
        });
  }
  void refresh() {
    if (preview)
      return;
    if (showTargets && !slowPending) {
      slowPending = true;
      get("https://neptun.in.ua/api/v1/threats", "https://neptun.in.ua",
          [this](auto data) {
            slowPending = false;
            np.set(Feed::Neptun, data);
            merge();
          });
    }
    if (pending)
      return;
    pending = true;
    get("https://map.ukrainealarm.com/api/v2/data/mapUpdate",
        "https://map.ukrainealarm.com", [this](auto data) {
          ua.set(Feed::Ukraine, data);
          merge();
          if (auto official = parseAlerts(data)) {
            publish(official, "UkraineAlarm");
            return;
          }
          get("https://api.dimap.live/api/alerts?_refresh=" +
                  QString::number(QDateTime::currentMSecsSinceEpoch()),
              "https://dimap.live", [this](auto data) {
                if (auto secondary = backupAlerts(Feed::Dimap, data)) {
                  publish(secondary, "Резерв · Dimap");
                  return;
                }
                get("https://radarua.com/api/alerts", "https://radarua.com",
                    [this](auto data) {
                      publish(backupAlerts(Feed::Radar, data),
                              "Резерв · RadarUA");
                    });
              });
        });
  }
  void publish(const std::optional<Levels> &result, QString name) {
    pending = false;
    provider = result ? name : QString();
    if (!result) {
      updated = {};
      provider.clear();
      levels.clear();
      unmatched.clear();
    } else {
      apply(*result);
      auto current = local();
      if (current != previous &&
          (current > Quiet || (previous > Quiet && name == "UkraineAlarm"))) {
        if (notify) {
          const QString message =
              selected + " · " + status() + " · " + provider;
#ifdef Q_OS_LINUX
          QDBusInterface service("org.freedesktop.Notifications",
                                 "/org/freedesktop/Notifications",
                                 "org.freedesktop.Notifications");
          if (service.isValid())
            service.asyncCall("Notify", QString("UA Alert"), uint(0),
                              QString("ua-alert"), QString("Тривога UA"),
                              message, QStringList{}, QVariantMap{}, -1);
          else
#endif
            tray.showMessage("Тривога UA", message);
        }
        if (sound && current > Quiet)
          QApplication::beep();
      }
      previous = current;
    }
    tray.setToolTip(selected + " · " + status());
    update();
  }
  void apply(const Levels &data) {
    levels = data;
    updated = QDateTime::currentDateTime();
    unmatched = data.keys();
    for (const auto &s : regions) {
      unmatched.removeAll(s.name);
      unmatched.removeAll(s.state);
      for (const auto &name : communities.value(s.name))
        unmatched.removeAll(name);
    }
    unmatched.sort();
  }
  void selectRegion(QString name) {
    selected = name;
    settings.setValue("region", name);
    previous = local();
    tray.setToolTip(name + " · " + status());
    update();
  }
  QStringList corners = {"Вгорі ліворуч", "Вгорі праворуч", "Внизу ліворуч",
                         "Внизу праворуч"};

  QAction *targetAction = nullptr, *notifyAction = nullptr,
          *soundAction = nullptr, *startupAction = nullptr;
  void openPreferences() {
    QMap<QString, QStringList> areas;
    for (const auto &s : regions)
      areas[s.state.isEmpty() ? QString("Міста") : s.state] << s.name;
    Preferences dialog(areas, selected, corners);
    dialog.corner.setCurrentIndex(corner);
    dialog.targets.setChecked(showTargets);
    dialog.notify.setChecked(notify);
    dialog.sound.setChecked(sound);
    const bool initialStartup = autoStartEnabled();
    dialog.startup.setChecked(initialStartup);
    connect(&dialog.buttons, &QDialogButtonBox::accepted, &dialog, [&] {
      if (dialog.startup.isChecked() != initialStartup &&
          !setAutoStart(dialog.startup.isChecked())) {
        QMessageBox::warning(&dialog, "UA Alert",
                             "Не вдалося змінити автозапуск.");
        return;
      }
      dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted)
      return;
    selectRegion(dialog.region.currentText());
    notifyAction->setChecked(dialog.notify.isChecked());
    soundAction->setChecked(dialog.sound.isChecked());
    targetAction->setChecked(dialog.targets.isChecked());
    const QSignalBlocker blocker(startupAction);
    startupAction->setChecked(dialog.startup.isChecked());
    if (corner != dialog.corner.currentIndex()) {
      corner = dialog.corner.currentIndex();
      settings.setValue("corner", corner);
      pinWidget(*this, corner);
    }
    settings.sync();
    if (settings.status() != QSettings::NoError)
      QMessageBox::warning(nullptr, "UA Alert",
                           "Не вдалося зберегти налаштування.");
  }
  void buildMenu() {
    auto button = new QToolButton(this);
    button->setObjectName("preferences");
    button->setGeometry(318, 7, 36, 32);
    button->setText("⚙");
    button->setToolTip("Налаштування");
    button->setAccessibleName("Налаштування");
    button->setStyleSheet(
        "QToolButton { background:transparent; color:#edf4ff; border:none; "
        "border-radius:6px; font-size:21px; } QToolButton:hover, "
        "QToolButton:focus {background:#37485e;}");
    connect(button, &QToolButton::clicked, this, &Widget::openPreferences);
    auto configure =
        menu.addAction("Налаштування…", this, &Widget::openPreferences);
    configure->setShortcut(QKeySequence("Ctrl+,"));
    addAction(configure);
    menu.addSeparator();
    menu.addAction("Оновити", this, [this] { refresh(); });
    menu.addAction("Показати всю карту", this, [this] {
      view.reset();
      update();
    });
    auto locations = menu.addMenu("Мій район");
    QMap<QString, QMenu *> groups;
    QStringList names;
    for (const auto &s : regions)
      names << s.state;
    names.removeDuplicates();
    names.sort();
    for (auto state : names)
      groups[state] = locations->addMenu(state.isEmpty() ? "Міста" : state);
    for (const auto &s : regions)
      groups[s.state]->addAction(s.name, this,
                                 [this, name = s.name] { selectRegion(name); });
    auto position = menu.addMenu("Розташування");
    for (int i = 0; i < 4; i++)
      position->addAction(corners[i], this, [this, i] {
        settings.setValue("corner", corner = i);
        pinWidget(*this, i);
      });
    auto toggle = [this](QString title, QString id, bool &flag) {
      auto action = menu.addAction(title);
      action->setCheckable(true);
      action->setChecked(flag);
      connect(action, &QAction::toggled, this,
              [this, id, &flag](bool on) { settings.setValue(id, flag = on); });
      return action;
    };
    targetAction = toggle("Повітряні цілі", "targets", showTargets);
    connect(targetAction, &QAction::toggled, this, [this] {
      fast();
      refresh();
      update();
    });
    auto sources = menu.addMenu("Джерела");
    connect(&menu, &QMenu::aboutToShow, this, [this, sources] {
      sources->clear();
      sources
          ->addAction("Тривоги · " + (updated.isValid() ? provider : status()))
          ->setEnabled(false);
      if (showTargets) {
        auto now = QDateTime::currentSecsSinceEpoch();
        auto show = [&](QString name, const Sample &sample) {
          auto rows = sample.valid(now);
          sources
              ->addAction(name + " · " +
                          (rows ? QString::number(rows->size())
                                : QString("немає даних")))
              ->setEnabled(false);
        };
        show("Цілі Dimap", dm);
        show("Цілі UkraineAlarm", ua);
        show("Цілі Neptun", np);
      }
    });
    notifyAction = toggle("Сповіщення", "notify", notify);
    soundAction = toggle("Звуковий сигнал", "sound", sound);
    auto startup = menu.addAction("Запускати після входу");
    startupAction = startup;
    startup->setCheckable(true);
    startup->setChecked(autoStartEnabled());
    connect(startup, &QAction::toggled, this, [startup](bool enabled) {
      if (!setAutoStart(enabled)) {
        QSignalBlocker blocker(startup);
        startup->setChecked(autoStartEnabled());
        startup->setText("Не вдалося змінити автозапуск");
      }
    });
    auto missing = menu.addMenu("Поза картою");
    connect(&menu, &QMenu::aboutToShow, this, [this, missing] {
      missing->clear();
      for (auto name : unmatched)
        missing->addAction(name)->setEnabled(false);
      missing->menuAction()->setVisible(!unmatched.isEmpty());
    });
    menu.addSeparator();
    menu.addAction("Вийти", qApp, &QApplication::quit);
    tray.setContextMenu(&menu);
  }

public:
#ifdef UA_SETTINGS_TEST
  bool checkNikopol() {
    const QString city = "м. Нікополь", district = "Нікопольський район";
    if (hit(view.matrix().map(QPointF(460.19, 281.06))) != city ||
        hit(view.matrix().map(QPointF(459.41, 268.51))) != district)
      return false;
    const auto saved = selected;
    for (const auto &source : {city, district, QString("Нікопольська громада"),
                               QString("Дніпропетровська область")}) {
      apply({{ source, Alarm }});
      selected = city;
      if ((local() == Alarm) != (source != district))
        return false;
      selected = district;
      if ((local() == Alarm) !=
          (source == district || source == "Дніпропетровська область"))
        return false;
    }
    selected = saved;
    apply({});
    return true;
  }
  bool checkKharkiv() {
    const QString district = "Харківський район", city = "м. Харків",
                  village = "Липецька громада";
    if (hit(view.matrix().map(QPointF(530.06, 143.54))) != city ||
        hit(view.matrix().map(QPointF(540.75, 130.33))) != village ||
        hit(view.matrix().map(QPointF(525.61, 136.31))) != district)
      return false;
    const auto saved = selected;
    for (const auto &source :
         {district, city, village, QString("Харківська громада"),
          QString("Харківська область")}) {
      apply({{ source, Alarm }});
      for (const auto &zone : {district, city, village}) {
        selected = zone;
        const bool expected = source == zone ||
                              source == "Харківська область" ||
                              (source == "Харківська громада" && zone == city);
        if ((local() == Alarm) != expected)
          return false;
      }
    }
    selected = saved;
    apply({});
    return true;
  }
#endif
  explicit Widget(bool demo) : preview(demo) {
    setWindowTitle("Тривога UA");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setFixedSize(408, 362);
    QFile geo(":/Shared/Resources/geo.json"),
        places(":/Shared/Resources/hromady.json");
    if (!geo.open(QIODevice::ReadOnly) || !places.open(QIODevice::ReadOnly))
      qFatal("Missing map");
    auto map = QJsonDocument::fromJson(geo.readAll()).object();
    regions = shapes(map["raions"].toArray()) + shapes(map["cities"].toArray());
    // Draw local zones last. Reverse hit testing gives them priority too.
    QFile zones(":/Desktop/local-zones.json");
    if (!zones.open(QIODevice::ReadOnly))
      qFatal("Missing local boundaries");
    const auto localZones = QJsonDocument::fromJson(zones.readAll()).array();
    regions += shapes(localZones);
    states = shapes(map["oblasts"].toArray());
    if (regions.isEmpty() || states.isEmpty())
      qFatal("Invalid map");
    QHash<QString, QStringList> districts;
    for (auto item : QJsonDocument::fromJson(places.readAll()).array()) {
      auto place = item.toObject();
      districts[communityKey(place["name"].toString())]
          << key(place["raion"].toString());
    }
    // A local alert must not also raise the parent district's status.
    for (auto row : localZones) {
      const auto zone = row.toObject();
      const auto name = zone["name"].toString();
      districts.remove(name);
      for (auto alias : zone["aliases"].toArray()) {
        districts.remove(alias.toString());
        communities[name] << alias.toString();
      }
    }
    // Never guess between identically named communities.
    for (auto it = districts.cbegin(); it != districts.cend(); ++it)
      if (it.value().size() == 1)
        communities[it.value().first()] << it.key();
    auto proj = map.value("proj").toObject();
    g = proj.value("g").toDouble();
    ox = proj.value("ox").toDouble();
    oy = proj.value("oy").toDouble();
    view.base = view.bounds.width() / map["width"].toDouble();
    if (preview) {
      selected = "м. Київ";
      showTargets = true;
      provider = "ДЕМО";
      targets = Targets{{49.2, 28.5, "shahed", 70, 3},
                        {48.6, 34.7, "missile", 310},
                        {50.1, 25.8, "recon", 125},
                        {47.4, 32.1, "aircraft", 30}};
      apply({{"м. Київ", Alarm},
             {"Полтавська область", Threat},
             {"Сумський район", Alarm}});
      return;
    }
    buildMenu();
#ifdef UA_SETTINGS_TEST
    show();
    return;
#endif
    prepareWidget(*this);
    pinWidget(*this, corner);
    show();
    QTimer::singleShot(0, this, [this] { pinWidget(*this, corner); });
    tray.show();
    auto timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
      if (updated.isValid() &&
          updated.secsTo(QDateTime::currentDateTime()) > 20) {
        updated = {};
        provider.clear();
        levels.clear();
        unmatched.clear();
        tray.setToolTip("Немає даних");
        update();
      }
      refresh();
    });
    timer->start(6000);
    auto quick = new QTimer(this);
    connect(quick, &QTimer::timeout, this, [this] {
      if (showTargets) {
        merge();
        fast();
      }
    });
    quick->start(1000);
    fast();
    refresh();
  }
  QPointF location(const Target &t) const {
    return view.matrix().map(project(t, g, ox, oy));
  }
  void drawTargets(QPainter &p) {
    if (!showTargets)
      return;
    int total = 0;
    p.save();
    p.setClipRect(view.bounds);
    if (targets)
      for (const auto &t : *targets) {
        auto pt = location(t);
        if (!view.bounds.contains(pt))
          continue;
        total += t.count;
        p.save();
        p.translate(pt);
        p.setPen(QPen(QColor("#091523"), 1.5, Qt::SolidLine, Qt::RoundCap,
                      Qt::RoundJoin));
        const auto type = t.type.toLower();
        const bool rocket = type.contains(
            QRegularExpression("missile|ballist|rocket|kinzhal|kalibr|cruise|"
                               "iskander|ракет|x[0-9]"));
        const bool recon = type.contains(
            QRegularExpression("recon|orlan|scout|zala|supercam|розвід"));
        const bool plane = type.contains(
            QRegularExpression("aircraft|avia|plane|su-|mig|heli"));
        p.setBrush(QColor(rocket ? "#ffbf63" : recon ? "#9eeaff" : "#ffffff"));
        p.save();
        if (t.heading < 0)
          p.drawEllipse(QPointF(0, 0), 4, 4);
        else {
          p.rotate(t.heading);
          if (rocket)
            p.drawPolygon(
                QPolygonF{{0, -9}, {2, 2}, {4, 6}, {0, 5}, {-4, 6}, {-2, 2}});
          else if (plane)
            p.drawPolygon(QPolygonF{{0, -9},
                                    {2, -2},
                                    {8, 2},
                                    {2, 1},
                                    {3, 7},
                                    {0, 5},
                                    {-3, 7},
                                    {-2, 1},
                                    {-8, 2},
                                    {-2, -2}});
          else
            p.drawPolygon(QPolygonF{{0, -7}, {7, 5}, {0, 2}, {-7, 5}});
        }
        p.restore();
        if (t.count > 1) {
          p.setPen(Qt::NoPen);
          p.setBrush(QColor("#0c1726"));
          p.drawRoundedRect(QRectF(6, -10, 32, 15), 4, 4);
          QFont f = font();
          f.setPixelSize(11);
          f.setBold(true);
          p.setFont(f);
          p.setPen(Qt::white);
          p.drawText(QRectF(6, -10, 32, 15), Qt::AlignCenter,
                     QString("×%1").arg(t.count));
        }
        p.restore();
      }
    p.restore();
    QFont f = font();
    f.setPixelSize(12);
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor("#c5e6ff"));
    p.drawText(QRect(274, 34, 118, 20), Qt::AlignVCenter,
               targets ? QString("Цілі · %1").arg(total)
                       : QString("Цілі · н/д"));
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QColor("#354153"));
    p.setBrush(QColor(17, 25, 38, 248));
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 20, 20);
    auto label = [&](QRect box, QString text, int size, QColor ink,
                     bool bold = false) {
      QFont f = font();
      f.setPixelSize(size);
      f.setBold(bold);
      p.setFont(f);
      p.setPen(ink);
      p.drawText(box, Qt::AlignVCenter,
                 p.fontMetrics().elidedText(text, Qt::ElideRight, box.width()));
    };
    QColor light("#edf4ff"), muted("#abbcd2");
    label({20, 10, 293, 24}, selected, 17, light, true);
    label({20, 34, 174, 20}, status(), 13,
          local() > Quiet ? colors[local()] : muted, true);
    label({202, 34, 158, 20}, preview ? "ДЕМО" : updated.toString("HH:mm:ss"),
          12, muted);
    label({358, 11, 40, 32}, "•••", 16, light);
    p.save();
    p.setClipRect(view.bounds);
    p.setTransform(view.matrix());
    for (const auto &s : regions) {
      p.setPen(QPen(QColor("#152131"), 1 / view.zoom));
      p.setBrush(updated.isValid() ? colors[level(s)] : QColor("#293444"));
      p.drawPath(s.path);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#9eaec1"), 1.35 / view.zoom));
    for (const auto &s : states)
      p.drawPath(s.path);
    p.setPen(QPen(light, 3 / view.zoom));
    for (const auto &s : regions)
      if (s.name == selected)
        p.drawPath(s.path);
    p.restore();
    drawTargets(p);
    for (int i = 0; i < 2; i++) {
      p.setPen(Qt::NoPen);
      p.setBrush(colors[2 - i]);
      p.drawEllipse(QPoint(25 + i * 105, 318), 5, 5);
      label({36 + i * 105, 308, 92, 20}, i ? "Загроза" : "Тривога", 12, light);
    }
    label({231, 308, 165, 20},
          provider + (unmatched.isEmpty()
                          ? QString()
                          : QString(" · +%1").arg(unmatched.size())),
          12, muted);
    label({20, 329, 370, 22}, "Не замінює офіційні сповіщення та сирени", 12,
          muted);
  }
  QString hit(QPointF point) const {
    if (!view.bounds.contains(point))
      return {};
    auto xy = view.matrix().inverted().map(point);
    for (auto it = regions.crbegin(); it != regions.crend(); ++it)
      if (it->path.contains(xy))
        return it->name;
    return {};
  }
  void wheelEvent(QWheelEvent *event) override {
    if (!view.bounds.contains(event->position())) {
      event->ignore();
      return;
    }
    const double steps = event->angleDelta().y()
                             ? event->angleDelta().y() / 120.
                             : event->pixelDelta().y() / 80.;
    QToolTip::hideText();
    view.scaleAt(event->position(), steps);
    event->accept();
    update();
  }
  void mouseReleaseEvent(QMouseEvent *event) override {
    if (event->button() == Qt::MiddleButton) {
      drag.reset();
      unsetCursor();
    }
  }
  void mouseDoubleClickEvent(QMouseEvent *event) override {
    if (event->button() == Qt::MiddleButton &&
        view.bounds.contains(event->position())) {
      view.reset();
      update();
    }
  }
  void mouseMoveEvent(QMouseEvent *event) override {
    if (drag) {
      if (event->buttons() & Qt::MiddleButton) {
        view.pan(event->position() - *drag);
        drag = event->position();
        update();
        return;
      }
      drag.reset();
      unsetCursor();
    }
    if (!view.bounds.contains(event->position())) {
      QToolTip::hideText();
      return;
    }
    if (showTargets && targets)
      for (const auto &t : *targets) {
        if (QLineF(location(t), event->position()).length() > 9)
          continue;
        QString text = (t.type.isEmpty() ? QString("Ціль") : t.type) + " ×" +
                       QString::number(t.count);
        if (t.heading >= 0)
          text += QString(" · %1°").arg(qRound(t.heading));
        if (t.speed > 0)
          text += QString(" · %1 км/год").arg(qRound(t.speed));
        QToolTip::showText(event->globalPosition().toPoint(),
                           (text + " · " + t.source).toHtmlEscaped(), this);
        return;
      }
    auto name = hit(event->position());
    if (name.isEmpty())
      QToolTip::hideText();
    else
      QToolTip::showText(event->globalPosition().toPoint(), name, this);
  }
  void mousePressEvent(QMouseEvent *event) override {
    if (event->button() == Qt::MiddleButton) {
      if (view.bounds.contains(event->position())) {
        drag = event->position();
        setCursor(Qt::ClosedHandCursor);
        QToolTip::hideText();
      }
      return;
    }
    if (event->button() == Qt::RightButton || event->position().y() < 58)
      menu.popup(event->globalPosition().toPoint());
    else if (auto name = hit(event->position()); !name.isEmpty())
      selectRegion(name);
  }
};

#ifdef UA_SETTINGS_TEST
#include "settings_test.h"
#else
int main(int argc, char **argv) {
  chooseBackend();
  QApplication app(argc, argv);
  app.setOrganizationName("UAAlert");
  app.setApplicationName("UAAlert");
  app.setWindowIcon(QIcon(":/docs/icon.png"));
  bool preview =
      app.arguments().size() == 3 && app.arguments().at(1) == "--preview";
  Widget widget(preview);
  if (preview)
    return widget.grab().save(app.arguments().at(2)) ? 0 : 1;
  if (app.arguments().contains("--settings"))
    QTimer::singleShot(0, &widget, [&widget] {
      widget.findChild<QToolButton *>("preferences")->click();
    });
  return app.exec();
}
#endif
