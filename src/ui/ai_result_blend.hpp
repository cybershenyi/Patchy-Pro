#pragma once

#include "core/layer.hpp"

#include <QImage>
#include <QRect>
#include <cstdint>
#include <memory>

namespace patchy::ui {
struct AiResultBlend {
  QImage selection;
  QRect region;
  int band{};
  bool selection_only{};
  bool whole_image{};
  std::uint64_t revision{};
  Rect layer_bounds{};
  std::optional<LayerMask> applied_mask;
  // Raw, document-space brush coverage in region order. A negative sample follows the sliders.
  std::shared_ptr<const std::vector<float>> painted_coverage;
};
}  // namespace patchy::ui
