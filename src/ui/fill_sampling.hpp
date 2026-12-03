#pragma once
#include "ui/canvas_widget.hpp"
namespace patchy::ui {
std::optional<CanvasWidget::RemoveObjectComputed>
edit_fill_sampling(QWidget *, const CanvasWidget::RemoveObjectJob &);
}
