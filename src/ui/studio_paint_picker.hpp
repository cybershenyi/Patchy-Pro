#pragma once
#include <QColor>
#include <QImage>
#include <QRect>
#include <array>
#include <optional>
#include <functional>

#include "core/pattern_resource.hpp"
#include "core/vector_shape.hpp"

class QWidget;
namespace patchy { class Document; }
namespace patchy::ui {
class CanvasWidget;
class ScriptEngineHost;

QList<QColor> used_picker_colors(const Document&, CanvasWidget&, ScriptEngineHost&);

struct InspectorPaint {
  QColor color{Qt::black};  // color-literal-ok: initial document paint color
  int opacity{100};
  bool visible{true};
  VectorFill value{};
  int placement{};  // Fill, Fit, Crop, Tile
  std::array<int, 7> adjustments{};
  int crop_x{50}, crop_y{50}, zoom{100};
  QImage imported{};
};

std::optional<InspectorPaint> pick_inspector_paint(QWidget* anchor, QWidget* dock_edge, CanvasWidget* canvas,
                                                   InspectorPaint initial, const PatternStore& patterns,
                                                   QRect area,
                                                   std::function<void(std::optional<InspectorPaint>)> preview);
std::vector<InspectorPaint> decode_inspector_paints(const VectorFill&, ScriptEngineHost&, const PatternStore&);
bool encode_inspector_paints(const std::vector<InspectorPaint>&, QRect bounds, QPointF anchor,
                             const PatternStore& existing, PatternStore& added, VectorFill& result);
QString inspector_paint_label(VectorFillKind kind);
}  // namespace patchy::ui
