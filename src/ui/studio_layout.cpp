#include "ui/studio_layout.hpp"
#include "core/layer_metadata.hpp"
#include "core/pixel_tools.hpp"
#include "core/vector_shape.hpp"
#include "core/vector_live_shapes.hpp"
#include "core/vector_raster.hpp"
#include "ui/main_window_shared.hpp"
#include <QJsonDocument>
#include <QRectF>
#include <algorithm>
namespace patchy::ui {
void resize_studio_vector(Document& doc, Layer& layer, const std::array<double,6>& matrix, Rect canvas) {
  std::vector<LiveShapeParams> rectangles;
  if (const auto* shape = std::as_const(layer).vector_shape(); shape && matrix[0]>0 && matrix[3]>0 &&
      std::abs(matrix[1])+std::abs(matrix[2])<1e-8 && std::abs(matrix[0]-matrix[3])>1e-8) {
    for (const auto& entry : shape->origination) {
      if (entry.kind != LiveShapeKind::RoundedRectangle) continue;
      auto p = resolve_live_shape_group(shape->path,shape->origination,entry.index);
      if (!p) continue;
      const auto radii=p->corner_radii;
      scale_live_shape_params(*p,matrix[0],matrix[3],matrix[4],matrix[5]);
      p->corner_radii=radii;
      for (auto& r:p->corner_radii) r=std::min(r,.5*std::min(p->right-p->left,p->bottom-p->top));
      populate_live_shape_box_corners(*p);
      rectangles.push_back(*p);
    }
  }
  transform_layer_vector_data(doc,layer,matrix,canvas);
  if (rectangles.empty()) return;
  auto shape=*std::as_const(layer).vector_shape();
  for (auto& entry:shape.origination)
    for (const auto& p:rectangles)
      if (p.index==entry.index && replace_live_shape_group(shape.path,p)) entry=p;
  layer.set_vector_shape(std::move(shape));
  update_vector_shape_raster(layer,canvas,&doc.metadata().patterns);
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
bool reflow_studio_group(Document &doc, Layer &group) {
  const auto settings = studio_layer_settings(group, "paut");
  const auto &children = std::as_const(group).children();
  if (settings.isEmpty() || children.size() < 2 ||
      !children.front().vector_shape())
    return false;
  const auto bounds = children.front().vector_shape()->path.bounds();
  if (!bounds)
    return false;
  QRectF old(bounds->left, bounds->top, bounds->right - bounds->left,
             bounds->bottom - bounds->top);
  if (old.width() < 0.01 || old.height() < 0.01)
    return false;
  const auto n = [&](const char *key, int fallback) {
    return std::clamp(settings[key].toInt(fallback), 0, 16384);
  };
  int left = n("left", 16), right = n("right", 16), top = n("top", 8),
      bottom = n("bottom", 8), gap = n("gap", 8);
  bool column = settings["flow"].toInt() == 1;
  int run = 0, cross = 0, count = 0;
  for (size_t i = 1; i < children.size(); ++i) {
    const auto b = children[i].bounds();
    if (!children[i].visible() || b.empty())
      continue;
    run += (count++ ? gap : 0) + (column ? b.height : b.width);
    cross = std::max(cross, column ? b.width : b.height);
  }
  if (!count)
    return false;
  const auto axis = [](int mode, int content, double fixed, int parent) {
    return mode == 2   ? double(parent)
           : mode == 1 ? fixed
                       : double(std::clamp(content, 1, 32768));
  };
  double w = axis(n("widthMode", 0), (column ? cross : run) + left + right,
                  n("width", qRound(old.width())), doc.width());
  double h = axis(n("heightMode", 0), (column ? run : cross) + top + bottom,
                  n("height", qRound(old.height())), doc.height());
  const double x = old.x() + (old.width() - w) * n("anchorX", 0) / 2.;
  const double y = old.y() + (old.height() - h) * n("anchorY", 0) / 2.;
  const double ax = n("alignX", 1) / 2., ay = n("alignY", 1) / 2.;
  double pos = column ? y + top + (h - top - bottom - run) * ay
                      : x + left + (w - left - right - run) * ax;
  bool changed = false;
  auto &layers = group.children();
  for (size_t i = 1; i < layers.size(); ++i) {
    const auto b = layers[i].bounds();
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
    resize_studio_vector(
        doc, layers.front(), {sx, 0, 0, sy, x - old.x() * sx, y - old.y() * sy},
        Rect::from_size(doc.width(), doc.height()));
    changed = true;
  }
  return changed;
}
bool reflow_text_owner(Document &doc, LayerId id) {
  const auto walk = [&](const auto &self,
                        const std::vector<Layer> &layers) -> bool {
    for (const auto &layer : layers) {
      if (std::ranges::any_of(layer.children(), [&](const auto &child) {
            return child.id() == id;
          }))
        return reflow_studio_group(doc, *doc.find_layer(layer.id()));
      if (self(self, layer.children()))
        return true;
    }
    return false;
  };
  return walk(walk, std::as_const(doc).layers());
}
} // namespace patchy::ui
