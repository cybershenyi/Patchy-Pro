#pragma once

#include "ui/theme_palette.hpp"
#include "ui/app_style.hpp"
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
    const qreal size = 10. * std::clamp(h / 16., .8, 2.);
    draw_disclosure_arrow(painter, {7 + h / 2., bounds.center().y()},
                          isChecked() ? Qt::DownArrow : Qt::RightArrow, ink, size);
    painter.setPen(ink);
    painter.drawText(rect().adjusted(qRound(h)+10,0,-6,0),Qt::AlignVCenter|Qt::AlignLeft,text());
  }
};
} // namespace patchy::ui
