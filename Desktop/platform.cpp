#include "platform.h"
#include <QDir>
#include <QSettings>
#include <QSaveFile>
#include <QStandardPaths>
#include <QApplication>
#include <QScreen>
#include <QWidget>
#include <QWindow>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#ifdef HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#endif

namespace {
bool floating() { return qEnvironmentVariableIsSet("UA_ALERT_WINDOW"); }
#ifdef HAVE_LAYER_SHELL
bool plasma() {
  return qEnvironmentVariable("XDG_CURRENT_DESKTOP")
             .contains("KDE", Qt::CaseInsensitive) &&
         !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
}
bool layered() {
  return !floating() && plasma() &&
         QApplication::platformName().startsWith("wayland");
}
#endif
#ifdef Q_OS_WIN
// Explorer places its desktop list inside SHELLDLL_DefView on Progman or
// WorkerW.
BOOL CALLBACK findDesktop(HWND top, LPARAM result) {
  HWND view = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
  if (!view || !FindWindowExW(view, nullptr, L"SysListView32", L"FolderView"))
    return TRUE;
  *reinterpret_cast<HWND *>(result) = view;
  return FALSE;
}
#endif
} // namespace

void chooseBackend() {
#ifdef Q_OS_LINUX
#ifdef HAVE_LAYER_SHELL
  if (plasma())
    return;
#endif
  if (!floating() && !qEnvironmentVariableIsEmpty("DISPLAY") &&
      qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "xcb");
#endif
}

void prepareWidget(QWidget &widget) {
  if (floating())
    return;
#ifdef HAVE_LAYER_SHELL
  if (layered()) {
    widget.winId();
    auto layer = LayerShellQt::Window::get(widget.windowHandle());
    layer->setLayer(LayerShellQt::Window::LayerBottom);
    layer->setExclusiveZone(0);
    layer->setMargins(QMargins(24, 24, 24, 24));
    layer->setScope("ua-alert");
    return;
  }
#endif
  widget.setWindowFlag(Qt::WindowStaysOnBottomHint);
}

void pinWidget(QWidget &widget, int corner) {
  const bool right = corner & 1, bottom = corner & 2;
  auto area = QApplication::primaryScreen()->availableGeometry();
  QPoint pos(right ? area.right() - widget.width() - 23 : area.left() + 24,
             bottom ? area.bottom() - widget.height() - 23 : area.top() + 24);
  if (floating()) {
    widget.move(pos);
    return;
  }
#ifdef HAVE_LAYER_SHELL
  if (layered()) {
    using Layer = LayerShellQt::Window;
    Layer::get(widget.windowHandle())
        ->setAnchors(
            Layer::Anchors(right ? Layer::AnchorRight : Layer::AnchorLeft) |
            (bottom ? Layer::AnchorBottom : Layer::AnchorTop));
    return;
  }
#endif
#ifdef Q_OS_WIN
  HWND view = nullptr;
  EnumWindows(findDesktop, reinterpret_cast<LPARAM>(&view));
  auto handle = reinterpret_cast<HWND>(widget.winId());
  if (view) {
    LONG_PTR style = GetWindowLongPtrW(handle, GWL_STYLE);
    if (!(style & WS_CHILD)) {
      SetWindowLongPtrW(handle, GWL_STYLE, (style & ~WS_POPUP) | WS_CHILD);
      SetLastError(0);
      if (!SetParent(handle, view) && GetLastError() != 0)
        SetWindowLongPtrW(handle, GWL_STYLE, style);
    }
    if (GetParent(handle) == view) {
      POINT point{qRound(pos.x() * widget.devicePixelRatioF()),
                  qRound(pos.y() * widget.devicePixelRatioF())};
      ScreenToClient(view, &point);
      SetWindowPos(handle, HWND_TOP, point.x, point.y, 0, 0,
                   SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
      return;
    }
  }
#else
  // EWMH desktop hints for KWin, Mutter, Xfwm and Muffin (including XWayland).
  if (QApplication::platformName() == "xcb") {
    if (Display *display = XOpenDisplay(nullptr)) {
      unsigned long all = 0xffffffff;
      XChangeProperty(display, widget.winId(),
                      XInternAtom(display, "_NET_WM_DESKTOP", False),
                      XA_CARDINAL, 32, PropModeReplace,
                      reinterpret_cast<unsigned char *>(&all), 1);
      if (widget.isVisible()) {
        XEvent event{};
        event.xclient.type = ClientMessage;
        event.xclient.window = widget.winId();
        event.xclient.message_type =
            XInternAtom(display, "_NET_WM_DESKTOP", False);
        event.xclient.format = 32;
        event.xclient.data.l[0] = all;
        event.xclient.data.l[1] = 1;
        XSendEvent(display, DefaultRootWindow(display), False,
                   SubstructureRedirectMask | SubstructureNotifyMask, &event);
      }
      XCloseDisplay(display);
    }
  }
#endif
  widget.move(pos);
}

#ifdef Q_OS_WIN
static const QString runKey =
    "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
bool autoStartEnabled() {
  return QSettings(runKey, QSettings::NativeFormat).contains("UAAlert");
}
bool setAutoStart(bool enabled) {
  QSettings startup(runKey, QSettings::NativeFormat);
  if (enabled)
    startup.setValue("UAAlert", QString("\"%1\"").arg(QDir::toNativeSeparators(
                                    QApplication::applicationFilePath())));
  else
    startup.remove("UAAlert");
  startup.sync();
  return startup.status() == QSettings::NoError;
}
#else
static QString startupFile() {
  return QStandardPaths::writableLocation(
             QStandardPaths::GenericConfigLocation) +
         "/autostart/ua-alert.desktop";
}
bool autoStartEnabled() { return QFile::exists(startupFile()); }
bool setAutoStart(bool enabled) {
  if (!enabled)
    return QFile::remove(startupFile());
  if (!QDir().mkpath(QFileInfo(startupFile()).absolutePath()))
    return false;
  QString path = QApplication::applicationFilePath();
  path.replace("%", "%%");
  for (auto ch : QString("\\\"$`"))
    path.replace(ch, QString("\\") + ch);
  path.replace("\\", "\\\\");
  QSaveFile file(startupFile());
  if (!file.open(QIODevice::WriteOnly))
    return false;
  auto data =
      QString("[Desktop Entry]\nType=Application\nName=UA Alert\nExec=\"%1\"\n")
          .arg(path)
          .toUtf8();
  return file.write(data) == data.size() && file.commit();
}
#endif
