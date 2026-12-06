#include "ui/app_style.hpp"

#include "ui/icon_theme.hpp"
#include "ui/theme_palette.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QIcon>
#include <QPainter>
#include <QWidget>

#include <algorithm>

namespace patchy::ui {

static bool inside_dock(const QWidget* widget) {
  for (; widget; widget = widget->parentWidget())
    if (qobject_cast<const QDockWidget*>(widget)) return true;
  return false;
}

void draw_disclosure_arrow(QPainter& painter, QPointF center, Qt::ArrowType direction, const QColor& ink, qreal size) {
  painter.save();
  painter.setRenderHint(QPainter::Antialiasing);
  painter.translate(center);
  switch (direction) {
    case Qt::LeftArrow: painter.rotate(90); break;
    case Qt::UpArrow: painter.rotate(180); break;
    case Qt::RightArrow: painter.rotate(-90); break;
    default: break;
  }
  painter.setPen(QPen(ink, size * .15, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  painter.setBrush(Qt::NoBrush);
  painter.drawPolyline(QPolygonF{{-size * .42, -size * .21}, {0, size * .21}, {size * .42, -size * .21}});
  painter.restore();
}

void AppStyle::polish(QWidget* widget) {
  QProxyStyle::polish(widget);
  if (qobject_cast<QSpinBox*>(widget) || qobject_cast<QDoubleSpinBox*>(widget)) {
    static_cast<QAbstractSpinBox*>(widget)->setButtonSymbols(QAbstractSpinBox::NoButtons);
  }
}

int AppStyle::pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const {
  if (metric == PM_ScrollView_ScrollBarOverlap && inside_dock(widget)) return 0;
  // QToolBarLayout asks with the bar, QToolBarExtension::sizeHint with the button itself.
  if (metric == PM_ToolBarExtensionExtent && widget != nullptr) {
    const auto* bar = widget->property(kToolBarExtensionHiddenProperty).isValid() ? widget : widget->parentWidget();
    if (bar != nullptr && bar->property(kToolBarExtensionHiddenProperty).toBool()) {
      return 0;
    }
  }
  return QProxyStyle::pixelMetric(metric, option, widget);
}

int AppStyle::styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                        QStyleHintReturn* return_data) const {
  if (hint == SH_ScrollBar_Transient && inside_dock(widget)) return 0;
  // Standalone dock tab bars require the exact horizontal flag. A stylesheet
  // alignment also carries a vertical flag, which QTabBar treats as centered.
  if (hint == SH_TabBar_Alignment && widget && widget->objectName()=="studioTitleTabs")
    return Qt::AlignLeft;
  // Sliders: a left-click anywhere on the groove jumps straight to that value and begins
  // dragging, instead of Qt's default page-step that crawls toward the cursor in chunks.
  if (hint == SH_Slider_AbsoluteSetButtons) {
    return Qt::LeftButton;
  }
  // Tool-button flyouts (DelayedPopup, e.g. the marquee/shape buttons in the tool
  // palette) open after a short Photoshop-like hold instead of Qt's much longer default
  // (600 ms). A left double-click opens them too; that lives in configure_tool_flyout
  // (main_window_actions_tool_palette.cpp).
  if (hint == SH_ToolButton_PopupDelay) {
    return 200;  // ms; press-and-hold flyout delay (300 felt sluggish)
  }
  // Dialog buttons carry text only, as on Windows. On Linux the desktop's icon theme
  // supplies OK/Cancel glyphs drawn for its own light or dark scheme, which need not match
  // Patchy's (dark checkmarks on dark buttons, GitHub issue 99).
  if (hint == SH_DialogButtonBox_ButtonsHaveIcons) {
    return 0;
  }
#ifdef Q_OS_MACOS
  // Form layouts consult the style: QMacStyle keeps fields at their size hint and
  // right-aligns labels (Aqua HIG), which shrinks line edits and combos to slivers in
  // dialogs designed around the roomy Windows form behavior (Brush Tips manager, Layer
  // Style pages). Pin the Windows behavior everywhere.
  if (hint == SH_FormLayoutFieldGrowthPolicy) {
    return QFormLayout::AllNonFixedFieldsGrow;
  }
  if (hint == SH_FormLayoutLabelAlignment) {
    return Qt::AlignLeft | Qt::AlignVCenter;
  }
#endif
  return QProxyStyle::styleHint(hint, option, widget, return_data);
}

QIcon AppStyle::standardIcon(StandardPixmap standard_icon, const QStyleOption* option,
                             const QWidget* widget) const {
  // A toolbar's overflow button: Patchy's own chevron in the scheme's icon ink, not the
  // platform's glyph (issue 99: the desktop theme's dark chevron on a dark button).
  if (standard_icon == SP_ToolBarHorizontalExtensionButton) {
    return themed_svg_icon(QStringLiteral("chevron-right"));
  }
  // A vertical bar's overflow opens extra columns to the RIGHT, so its arrow
  // points right too (GitHub issue 122: the old down arrow suggested the tools
  // would slide up). The tool palette flips it to a left arrow while expanded
  // (apply_extension_chevron in main_window_actions_tool_palette.cpp).
  if (standard_icon == SP_ToolBarVerticalExtensionButton) {
    return themed_svg_icon(QStringLiteral("chevron-right"));
  }
  return QProxyStyle::standardIcon(standard_icon, option, widget);
}

void AppStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                             const QWidget* widget) const {
  if (option && painter && widget && (element == PE_IndicatorArrowDown ||
      element == PE_IndicatorArrowUp || element == PE_IndicatorArrowLeft || element == PE_IndicatorArrowRight)) {
    const auto direction = element == PE_IndicatorArrowDown ? Qt::DownArrow :
        element == PE_IndicatorArrowUp ? Qt::UpArrow :
        element == PE_IndicatorArrowLeft ? Qt::LeftArrow : Qt::RightArrow;
    const auto ink = option->state.testFlag(State_Enabled) ? theme().icon_ink : theme().text_disabled;
    const qreal scale = std::clamp(option->fontMetrics.height() / 16.0, .8, 2.);
    const qreal size = std::min(10. * scale, qreal(option->rect.width()));
    if (size > 2.) {
      draw_disclosure_arrow(*painter, QRectF(option->rect).center(), direction, ink, size);
      return;
    }
  }
  // A separator row of a combo box's list (QComboBox::insertSeparator). Qt's list delegate
  // paints it as the base style's toolbar separator from a default option, so in that
  // style's shape and the application palette's window color, neither of which the theme
  // sets: a faint dark line on a Windows desktop in dark mode, two gray pixels in light
  // mode, and a two pixel near-white bar on Fusion with a light palette (Linux, and every
  // offscreen capture) over the Dark scheme's list (GitHub issue 696 follow-up). One line in
  // the theme's menu separator color, with the menus' side margins, in the row Qt gives it
  // (one frame width tall).
  if (element == PE_IndicatorToolBarSeparator && option != nullptr && painter != nullptr &&
      qobject_cast<const QComboBox*>(widget) != nullptr) {
    constexpr int kSideMargin = 6;
    const QRect row = option->rect;
    painter->fillRect(QRect(row.left() + kSideMargin, row.top() + (row.height() - 1) / 2,
                            std::max(0, row.width() - 2 * kSideMargin), 1),
                      theme().menu_separator);
    return;
  }
  QProxyStyle::drawPrimitive(element, option, painter, widget);
}

}  // namespace patchy::ui
