#pragma once
#include <QTransform>
#include <algorithm>
#include <cmath>

// Logical widget coordinates. Keep the map inside its own viewport and
// prevent panning beyond the original extent at every zoom level.
struct Viewport {
  const QRectF bounds{20, 60, 368, 246};
  double base = 1;
  double zoom = 1;
  QPointF offset;

  QTransform matrix() const {
    const auto origin = bounds.topLeft() + offset;
    return QTransform(base * zoom, 0, 0, base * zoom, origin.x(), origin.y());
  }
  void pan(QPointF delta) {
    offset += delta;
    offset.setX(std::clamp(offset.x(), bounds.width() * (1 - zoom), 0.0));
    offset.setY(std::clamp(offset.y(), bounds.height() * (1 - zoom), 0.0));
  }
  void scaleAt(QPointF cursor, double steps) {
    const auto old = zoom;
    zoom = std::clamp(old * std::pow(1.25, steps), 1.0, 12.0);
    pan((cursor - bounds.topLeft() - offset) * (1 - zoom / old));
  }
  void reset() {
    zoom = 1;
    offset = {};
  }
};
