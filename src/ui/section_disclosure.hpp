#pragma once

#include "ui/theme_palette.hpp"
#include <QPainter>
#include <QToolButton>
#include <algorithm>

namespace patchy::ui {

// Draw the caret independently of the platform button style, which otherwise
// scales a menu arrow to the full height of the row on macOS.
class SectionDisclosure final : public QToolButton {
public:
  explicit SectionDisclosure(QWidget* parent = nullptr) : QToolButton(parent) {
    setCheckable(true);
    setAutoRaise(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
  }
  QSize sizeHint() const override {
    const auto metrics = fontMetrics();
    return {metrics.horizontalAdvance(text()) + metrics.height() + 18, metrics.height() + 10};
  }
  QSize minimumSizeHint() const override { return sizeHint(); }
protected:
  void paintEvent(QPaintEvent*) override {
    const auto& colors = theme();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto bounds = QRectF(rect()).adjusted(1,1,-1,-1);
    painter.setPen(hasFocus() ? QPen(colors.accent_ring,1) : QPen(Qt::NoPen));
    painter.setBrush(underMouse() || isDown() ? colors.button_hover_bg : colors.panel_inset_bg);
    painter.drawRoundedRect(bounds,4,4);
    const auto ink = isEnabled() ? colors.text_primary : colors.text_disabled;
    const qreal h = fontMetrics().height();
    painter.save();
    painter.translate(7+h/2.,bounds.center().y());
    if (isChecked()) painter.rotate(90);
    const qreal a = std::clamp(h*.17,2.,4.);
    painter.setPen(QPen(ink,1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolyline(QPolygonF{{-a/2,-a},{a/2,0},{-a/2,a}});
    painter.restore();
    painter.setPen(ink);
    painter.drawText(rect().adjusted(qRound(h)+10,0,-6,0),Qt::AlignVCenter|Qt::AlignLeft,text());
  }
};
} // namespace patchy::ui
