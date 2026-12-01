#pragma once

#include "core/pixel_tools.hpp"

namespace patchy {
bool rotate_crop_frame(Document& document, Rect frame, double angle, EditColor fill, bool trim_layers);
}
