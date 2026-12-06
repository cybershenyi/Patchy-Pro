#pragma once

#include <QPainter>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace patchy::ui {

inline qreal big_bang_wavefront(qreal progress) {
  return 1.65 * (1 - std::pow(1 - progress, 1.6));
}

// The same cyan pulse and trails are used on the OCR result panel and canvas.
inline void paint_big_bang_burst(QPainter& painter, QRectF field, qreal progress, bool overflow = false) {
  if (field.isEmpty() || progress <= 0. || progress >= 1.) return;
  painter.save();
  if (!overflow) painter.setClipRect(field, Qt::IntersectClip);
  painter.setRenderHint(QPainter::Antialiasing);
  const auto center = field.center();
  const qreal halfWidth = field.width() / 2.;
  const qreal halfHeight = field.height() / 2.;
  const qreal front = big_bang_wavefront(progress);
  const qreal envelope = std::sin(progress * std::numbers::pi);

  painter.save();
  painter.translate(center);
  painter.scale(halfWidth, halfHeight);
  const qreal radius = front + .16;
  QRadialGradient wave(QPointF(), radius);
  wave.setColorAt(0., Qt::transparent);
  wave.setColorAt(std::max(0., front - .25) / radius, QColor(29, 132, 211, qRound(32 * envelope)));  // color-literal-ok: cyan burst artwork
  wave.setColorAt(front / radius, QColor(95, 224, 255, qRound(160 * envelope)));  // color-literal-ok: cyan burst artwork
  wave.setColorAt(1., Qt::transparent);
  painter.fillRect(QRectF(-radius, -radius, 2. * radius, 2. * radius), wave);
  painter.restore();

  const QColor bright(178, 242, 255);  // color-literal-ok: cyan burst artwork
  const QColor ocean(55, 169, 251);  // color-literal-ok: blue burst artwork
  for (int i = 0; i < 64; ++i) {
    const qreal angle = i * 2.39996323;
    const QPointF direction(std::cos(angle) * halfWidth, std::sin(angle) * halfHeight);
    const qreal travel = front * (.65 + (i % 11) * .065);
    const QPointF tip = center + direction * travel;
    const QPointF tail = center + direction * std::max(0., travel - .14 * envelope);
    painter.setOpacity(.9 * envelope);
    painter.setPen(QPen(i % 3 ? bright : ocean, 1.6, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(tail, tip);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);  // color-literal-ok: white spark artwork
    painter.drawEllipse(tip, 1.35, 1.35);
  }
  painter.restore();
}

}  // namespace patchy::ui
