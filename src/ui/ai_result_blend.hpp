#pragma once

#include <QImage>
#include <QRect>
#include <cstdint>

namespace patchy::ui {
struct AiResultBlend {
  QImage selection;
  QRect region;
  int band{};
  bool selection_only{};
  bool whole_image{};
  std::uint64_t revision{};
};
}  // namespace patchy::ui
