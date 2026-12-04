#pragma once
#include "core/document.hpp"
#include <QJsonObject>
namespace patchy::ui {
// Both settings travel with the layer in a Patchy PSD image resource.
QJsonObject studio_layer_settings(const Layer &, const char *key);
void set_studio_layer_settings(Layer &, const char *key, const QJsonObject &);
const Layer *studio_component_master(const Document &, const QString &family);
void resize_studio_vector(Document&, Layer&, const std::array<double,6>&, Rect);
bool reflow_studio_group(Document &, Layer &);
bool inherit_component_properties(Document& instance, const Document& previous, const Document& current);
bool reflow_text_owner(Document &, LayerId);
} // namespace patchy::ui
