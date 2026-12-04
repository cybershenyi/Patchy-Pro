#include "ui/studio_layout.hpp"
#include "core/layer_metadata.hpp"
#include "core/pixel_tools.hpp"
#include "core/vector_live_shapes.hpp"
#include "core/vector_raster.hpp"
#include "core/vector_shape.hpp"
#include "ui/main_window_shared.hpp"
#include <QJsonDocument>
#include <QRectF>
#include <algorithm>
#include <map>
namespace patchy::ui {
void resize_studio_vector(Document &doc, Layer &layer,
                          const std::array<double, 6> &matrix, Rect canvas) {
  std::vector<LiveShapeParams> rectangles;
  if (const auto *shape = std::as_const(layer).vector_shape();
      shape && matrix[0] > 0 && matrix[3] > 0 &&
      std::abs(matrix[1]) + std::abs(matrix[2]) < 1e-8 &&
      std::abs(matrix[0] - matrix[3]) > 1e-8) {
    for (const auto &entry : shape->origination) {
      if (entry.kind != LiveShapeKind::RoundedRectangle)
        continue;
      auto p = resolve_live_shape_group(shape->path, shape->origination,
                                        entry.index);
      if (!p)
        continue;
      const auto radii = p->corner_radii;
      scale_live_shape_params(*p, matrix[0], matrix[3], matrix[4], matrix[5]);
      p->corner_radii = radii;
      for (auto &r : p->corner_radii)
        r = std::min(r, .5 * std::min(p->right - p->left, p->bottom - p->top));
      populate_live_shape_box_corners(*p);
      rectangles.push_back(*p);
    }
  }
  transform_layer_vector_data(doc, layer, matrix, canvas);
  if (rectangles.empty())
    return;
  auto shape = *std::as_const(layer).vector_shape();
  for (auto &entry : shape.origination)
    for (const auto &p : rectangles)
      if (p.index == entry.index && replace_live_shape_group(shape.path, p))
        entry = p;
  layer.set_vector_shape(std::move(shape));
  update_vector_shape_raster(layer, canvas, &doc.metadata().patterns);
}
QJsonObject studio_layer_settings(const Layer &layer, const char *key) {
  auto found = layer.metadata().find(key);
  return found == layer.metadata().end()
             ? QJsonObject{}
             : QJsonDocument::fromJson(QByteArray::fromStdString(found->second))
                   .object();
}
void set_studio_layer_settings(Layer &layer, const char *key,
                               const QJsonObject &settings) {
  if (settings.isEmpty())
    layer.metadata().erase(key);
  else
    layer.metadata()[key] =
        QJsonDocument(settings).toJson(QJsonDocument::Compact).toStdString();
}
const Layer *studio_component_master(const Document &doc,
                                     const QString &family) {
  if (family.isEmpty())
    return nullptr;
  const auto find = [&](const auto &self, const auto &layers) -> const Layer * {
    for (const auto &layer : layers) {
      const auto s = studio_layer_settings(layer, "pcmp");
      if (s["family"] == family && s["master"].toBool())
        return &layer;
      if (auto *child = self(self, layer.children()))
        return child;
    }
    return nullptr;
  };
  return find(find, doc.layers());
}
namespace {
bool layout_frame(const Layer &layer) {
  return !studio_layer_settings(layer, "paut").isEmpty() &&
         layer.children().size() >= 2 &&
         layer.children().front().vector_shape();
}
Rect item_bounds(const Layer &layer) {
  return layout_frame(layer) ? layer.children().front().bounds()
                             : layer.bounds();
}
struct FrameMetrics {
  QSize size;
  bool fillWidth{};
  bool fillHeight{};
};
using Measured = std::map<LayerId, FrameMetrics>;
FrameMetrics measure_frame(const Layer &layer, Measured &measured) {
  if (!layout_frame(layer)) {
    const auto b = layer.bounds();
    return {QSize(b.width, b.height)};
  }
  const auto settings = studio_layer_settings(layer, "paut");
  const bool column = settings["flow"].toInt() == 1;
  int run = 0, cross = 0, count = 0;
  for (size_t i = 1; i < layer.children().size(); ++i) {
    const auto &child = layer.children()[i];
    if (!child.visible())
      continue;
    const auto size = measure_frame(child, measured).size;
    if (size.isEmpty())
      continue;
    run += (count++ ? settings["gap"].toInt(8) : 0) +
           (column ? size.height() : size.width());
    cross = std::max(cross, column ? size.width() : size.height());
  }
  const auto b = item_bounds(layer);
  const int wm = settings["widthMode"].toInt(),
            hm = settings["heightMode"].toInt();
  FrameMetrics m{
      {std::clamp(wm == 1
                      ? settings["width"].toInt(b.width)
                      : (column ? cross : run) + settings["left"].toInt(16) +
                            settings["right"].toInt(16),
                  1, 32768),
       std::clamp(hm == 1 ? settings["height"].toInt(b.height)
                          : (column ? run : cross) + settings["top"].toInt(8) +
                                settings["bottom"].toInt(8),
                  1, 32768)},
      wm == 2,
      hm == 2};
  measured[layer.id()] = m;
  return m;
}
bool arrange_frame(Document &doc, Layer &group, const Measured &measured,
                   QSize available) {
  const auto settings = studio_layer_settings(group, "paut");
  const auto &children = std::as_const(group).children();
  const auto bounds = children.front().vector_shape()->path.bounds();
  if (!bounds)
    return false;
  QRectF old(bounds->left, bounds->top, bounds->right - bounds->left,
             bounds->bottom - bounds->top);
  if (old.isEmpty())
    return false;
  const auto n = [&](const char *key, int fallback) {
    return std::clamp(settings[key].toInt(fallback), 0, 16384);
  };
  const int left = n("left", 16), right = n("right", 16), top = n("top", 8),
            bottom = n("bottom", 8), gap = n("gap", 8);
  const bool column = settings["flow"].toInt() == 1;
  const auto &frame = measured.at(group.id());
  const int w = frame.fillWidth ? std::clamp(available.width(), 1, 32768)
                                : frame.size.width();
  const int h = frame.fillHeight ? std::clamp(available.height(), 1, 32768)
                                 : frame.size.height();
  int fills = 0, fixed = 0, count = 0;
  for (size_t i = 1; i < children.size(); ++i) {
    const auto &l = children[i];
    if (!l.visible())
      continue;
    const auto f = measured.find(l.id());
    const auto b = item_bounds(l);
    if (f == measured.end() && b.empty())
      continue;
    ++count;
    if (f != measured.end() &&
        (column ? f->second.fillHeight : f->second.fillWidth))
      ++fills;
    else if (f != measured.end())
      fixed += column ? f->second.size.height() : f->second.size.width();
    else
      fixed += column ? b.height : b.width;
  }
  int remaining =
      std::max(fills, (column ? h - top - bottom : w - left - right) - fixed -
                          std::max(0, count - 1) * gap);
  int run = std::max(0, count - 1) * gap;
  bool changed = false;
  for (size_t i = 1; i < children.size(); ++i) {
    auto &l = group.children()[i];
    if (!l.visible())
      continue;
    const auto f = measured.find(l.id());
    if (f != measured.end()) {
      QSize allocation(std::max(1, w - left - right),
                       std::max(1, h - top - bottom));
      if (column ? f->second.fillHeight : f->second.fillWidth) {
        const int share = remaining / fills--;
        remaining -= share;
        if (column)
          allocation.setHeight(share);
        else
          allocation.setWidth(share);
      }
      changed |= arrange_frame(doc, l, measured, allocation);
    }
    const auto b = item_bounds(l);
    if (!b.empty())
      run += column ? b.height : b.width;
  }
  const double x = old.x() + (old.width() - w) * n("anchorX", 0) / 2.;
  const double y = old.y() + (old.height() - h) * n("anchorY", 0) / 2.;
  const double ax = n("alignX", 1) / 2., ay = n("alignY", 1) / 2.;
  double pos = column ? y + top + (h - top - bottom - run) * ay
                      : x + left + (w - left - right - run) * ax;
  auto &layers = group.children();
  for (size_t i = 1; i < layers.size(); ++i) {
    const auto b = item_bounds(layers[i]);
    if (!layers[i].visible() || b.empty())
      continue;
    int dx =
        qRound(column ? x + left + (w - left - right - b.width) * ax : pos) -
        b.x;
    int dy =
        qRound(column ? pos : y + top + (h - top - bottom - b.height) * ay) -
        b.y;
    if (dx || dy) {
      offset_copied_layer_tree(layers[i], dx, dy, doc.width(), doc.height());
      changed = true;
    }
    pos += (column ? b.height : b.width) + gap;
  }
  if (qAbs(old.width() - w) > .01 || qAbs(old.height() - h) > .01) {
    const auto sx = w / old.width(), sy = h / old.height();
    resize_studio_vector(doc, layers.front(),
                         {sx, 0, 0, sy, x - old.x() * sx, y - old.y() * sy},
                         Rect::from_size(doc.width(), doc.height()));
    changed = true;
  }
  return changed;
}
} // namespace
bool reflow_studio_group(Document &doc, Layer &group) {
  if (!layout_frame(group))
    return false;
  Measured measured;
  measure_frame(group, measured);
  return arrange_frame(doc, group, measured, QSize(doc.width(), doc.height()));
}
// Match persistent Photoshop layer identifiers where available. For older
// sources without them, only use a runtime ID if its kind and name also match
// the base.
bool inherit_component_properties(Document &instance, const Document &previous,
                                  const Document &current) {
  using Index = std::map<uint32_t, const Layer *>;
  const auto index = [](const Document &document) {
    Index ids;
    auto add = [&](auto &&self, const auto &layers) -> void {
      for (const auto &layer : layers) {
        if (auto id = photoshop_layer_id(layer))
          ids.emplace(*id, &layer);
        self(self, layer.children());
      }
    };
    add(add, document.layers());
    return ids;
  };
  const auto before = index(previous), after = index(current);
  auto match = [](const Layer &layer, const Document &doc,
                  const Index &ids) -> const Layer * {
    if (auto id = photoshop_layer_id(layer)) {
      auto it = ids.find(*id);
      if (it != ids.end())
        return it->second;
    }
    const auto *found = doc.find_layer(layer.id());
    return found && found->name() == layer.name() &&
                   found->kind() == layer.kind()
               ? found
               : nullptr;
  };
  bool changed = false;
  auto walk = [&](auto &&self, auto &layers) -> void {
    for (auto &l : layers) {
      self(self, l.children());
      auto *a = match(l, previous, before);
      auto *b = match(l, current, after);
      if (!a || !b || a->kind() != l.kind() || b->kind() != l.kind())
        continue;
      auto inherit = [&](const auto &oldValue, const auto &newValue,
                         const auto &own, auto set) {
        if (own == oldValue && !(oldValue == newValue)) {
          set(newValue);
          changed = true;
        }
      };
      inherit(a->name(), b->name(), l.name(), [&](auto v) { l.set_name(v); });
      inherit(a->opacity(), b->opacity(), l.opacity(),
              [&](auto v) { l.set_opacity(v); });
      inherit(a->fill_opacity(), b->fill_opacity(), l.fill_opacity(),
              [&](auto v) { l.set_fill_opacity(v); });
      inherit(a->visible(), b->visible(), l.visible(),
              [&](auto v) { l.set_visible(v); });
      inherit(a->blend_mode(), b->blend_mode(), l.blend_mode(),
              [&](auto v) { l.set_blend_mode(v); });
      const auto *av = a->vector_shape();
      const auto *bv = b->vector_shape();
      const auto *lv = l.vector_shape();
      if (!av || !bv || !lv)
        continue;
      auto paint = *lv;
      bool redraw = false;
      inherit(av->fill, bv->fill, lv->fill, [&](auto v) {
        paint.fill = v;
        redraw = true;
      });
      inherit(av->stroke, bv->stroke, lv->stroke, [&](auto v) {
        paint.stroke = v;
        redraw = true;
      });
      if (redraw) {
        for (const auto &pattern : current.metadata().patterns.patterns)
          instance.metadata().patterns.adopt(pattern);
        l.set_vector_shape(std::move(paint));
        update_vector_shape_raster(
            l, Rect::from_size(instance.width(), instance.height()),
            &instance.metadata().patterns);
      }
    }
  };
  walk(walk, instance.layers());
  return changed;
}
bool reflow_text_owner(Document &doc, LayerId id) {
  LayerId root{};
  auto visit = [&](const auto &self, const auto &layers,
                   LayerId ancestor) -> bool {
    for (const auto &layer : layers) {
      if (layer.id() == id) {
        root = ancestor;
        return true;
      }
      if (self(self, layer.children(),
               ancestor              ? ancestor
               : layout_frame(layer) ? layer.id()
                                     : 0))
        return true;
    }
    return false;
  };
  visit(visit, std::as_const(doc).layers(), 0);
  return root && reflow_studio_group(doc, *doc.find_layer(root));
}
} // namespace patchy::ui
