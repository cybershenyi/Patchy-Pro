#include "ui/picker_canvas_navigation.hpp"
#include "ui/pinned_reference.hpp"
#include "ui/studio_paint_picker.hpp"
#include <QPainterPath>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <cmath>

#include "core/blend_math.hpp"
#include "core/gradient_fill_drag.hpp"
#include "core/gradient_presets.hpp"
#include "ui/gradient_library.hpp"
#include "psd/psd_patterns.hpp"
#include "ui/canvas_widget.hpp"
#include "ui/color_panel.hpp"
#include "ui/dialog_utils.hpp"
#include "ui/edit_conversions.hpp"
#include "ui/image_document_io.hpp"
#include "ui/localization.hpp"
#include "ui/script_vector.hpp"
#include "ui/shape_appearance_dialog.hpp"
#include "ui/tool_cursors.hpp"

namespace patchy::ui {
namespace {
QString caption(const char* english, const char* chinese) {
  return LocalizationManager::instance().current_language().startsWith("zh") ? QString::fromUtf8(chinese)
                                                                             : QObject::tr(english);
}
RgbColor rgb(QColor c) { return {quint8(c.red()), quint8(c.green()), quint8(c.blue())}; }
QColor color(RgbColor c) { return QColor(c.red, c.green, c.blue); }
const auto prefix = QStringLiteral("Patchy.Paint.v2:");
QString name_of(const VectorFill& p) {
  return QString::fromStdString(p.kind == VectorFillKind::Pattern ? p.pattern_name : p.gradient.name);
}

QImage draw_image(const InspectorPaint& row, const QImage& source, QSize bounds, double previewScale = 1) {
  if (source.isNull() || bounds.isEmpty()) return {};
  QImage image(bounds, QImage::Format_ARGB32);
  if (image.isNull()) return {};
  image.fill(Qt::transparent);
  {
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (row.placement == 3) {
      const double scale = std::max(previewScale, 0.0001);
      painter.scale(scale, scale);
      painter.fillRect(QRectF(QPointF(), QSizeF(bounds) / scale), QBrush(source));
    } else {
      QSizeF size =
          QSizeF(source.size())
              .scaled(bounds, row.placement == 1 ? Qt::KeepAspectRatio : Qt::KeepAspectRatioByExpanding);
      if (row.placement == 2) size *= row.zoom / 100.;
      const double x = (bounds.width() - size.width()) * (row.placement == 2 ? row.crop_x / 100. : .5);
      const double y = (bounds.height() - size.height()) * (row.placement == 2 ? row.crop_y / 100. : .5);
      painter.drawImage(QRectF(QPointF(x, y), size), source);
    }
  }
  const auto& a = row.adjustments;
  if (std::ranges::all_of(a, [](int v) { return v == 0; })) return image;
  const double exposure = std::exp2(a[0] / 50.);
  for (int y = 0; y < image.height(); ++y) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
    for (int x = 0; x < image.width(); ++x) {
      auto p = line[x];
      const double luminance = (.2126 * qRed(p) + .7152 * qGreen(p) + .0722 * qBlue(p)) / 255.;
      const double tone = (a[5] * luminance * luminance + a[6] * (1 - luminance) * (1 - luminance)) * .9;
      const auto channel = [&](int v, double shift) {
        double value = luminance * 255 + (v - luminance * 255) * (1 + a[2] / 100.);
        return std::clamp(qRound(((value + shift + tone) * exposure - 127.5) * (1 + a[1] / 100.) + 127.5), 0,
                          255);
      };
      line[x] = qRgba(channel(qRed(p), a[3] * .45 + a[4] * .2), channel(qGreen(p), -a[4] * .4),
                      channel(qBlue(p), -a[3] * .45 + a[4] * .2), qAlpha(p));
    }
  }
  return image;
}

QImage source_image(const InspectorPaint& row, const PatternStore& patterns) {
  if (!row.imported.isNull()) return row.imported;
  const auto* p = patterns.find(row.value.pattern_id);
  return p ? qimage_from_pixel_buffer(p->tile) : QImage();
}
QJsonArray numbers(const std::array<int, 7>& a) {
  QJsonArray out;
  for (auto v : a) out.append(v);
  return out;
}
}  // namespace

QString inspector_paint_label(VectorFillKind kind) {
  if (kind == VectorFillKind::Gradient) return caption("Gradient", "渐变");
  if (kind == VectorFillKind::Pattern) return caption("Pattern", "图案");
  return caption("Solid", "纯色");
}

std::vector<InspectorPaint> decode_inspector_paints(const VectorFill& paint, ScriptEngineHost& host,
                                                    const PatternStore& patterns) {
  auto name = name_of(paint);
  if (!name.startsWith(prefix)) return {};
  const int sep = name.indexOf(';', prefix.size());
  if (sep < 0) return {};
  const auto entries = QJsonDocument::fromJson(QByteArray::fromBase64(name.mid(sep + 1).toLatin1())).array();
  std::vector<InspectorPaint> rows;
  PatternStore resources = patterns;
  try {
    for (const auto& v : entries) {
      const auto o = v.toObject();
      InspectorPaint row;
      auto spec = o["paint"].toObject();
      if (spec["type"] == "pattern") {
        row.value.kind = VectorFillKind::Pattern;
        row.value.pattern_id = spec["resourceId"].toString().toStdString();
      } else
        row.value = script_vector::paint(host, spec, resources);
      row.color = color(row.value.color);
      row.opacity = std::clamp(o["opacity"].toInt(100), 0, 100);
      row.visible = o["visible"].toBool(true);
      row.placement = std::clamp(o["placement"].toInt(), 0, 3);
      auto a = o["adjust"].toArray();
      for (int i = 0; i < std::min<int>(7, a.size()); ++i)
        row.adjustments[i] = std::clamp(a[i].toInt(), -100, 100);
      row.crop_x = std::clamp(o["x"].toInt(50), 0, 100);
      row.crop_y = std::clamp(o["y"].toInt(50), 0, 100);
      row.zoom = std::clamp(o["zoom"].toInt(100), 100, 400);
      rows.push_back(std::move(row));
    }
  } catch (const std::exception&) {
    return {};
  }
  return rows;
}

bool encode_inspector_paints(const std::vector<InspectorPaint>& rows, QRect bounds, QPointF anchor,
                             const PatternStore& existing, PatternStore& added, VectorFill& result) {
  QJsonArray records;
  QStringList dependencies;
  const bool oneGradient = rows.size() == 1 && rows[0].value.kind == VectorFillKind::Gradient;
  QImage tile;
  if (!oneGradient) {
    if (!psd::pattern_tile_fits(bounds.width(), bounds.height())) return false;
    tile = QImage(bounds.size(), QImage::Format_ARGB32_Premultiplied);
    if (tile.isNull()) return false;
    tile.fill(Qt::transparent);
  }
  for (const auto& row : rows) {
    auto paint = row.value;
    QImage image;
    if (paint.kind == VectorFillKind::Solid) paint.color = rgb(row.color);
    if (paint.kind == VectorFillKind::Pattern) {
      auto source = source_image(row, existing);
      if (!psd::pattern_tile_fits(source.width(), source.height())) return false;
      if (!row.imported.isNull()) {
        paint.pattern_id = generate_pattern_uuid();
        added.adopt({paint.pattern_id, "Image source",
                     pixels_from_image_native(source.convertToFormat(QImage::Format_RGBA8888))});
      }
      auto id = QString::fromStdString(paint.pattern_id);
      if (!dependencies.contains(id)) dependencies.append(id);
      if (row.visible) image = draw_image(row, source, bounds.size());
      if (row.visible && image.isNull()) return false;
    } else if (!oneGradient && paint.kind == VectorFillKind::Gradient && row.visible) {
      image = QImage(bounds.size(), QImage::Format_ARGB32);
      if (image.isNull()) return false;
      const auto area = Rect::from_size(image.width(), image.height());
      for (int y = 0; y < image.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
          const auto t = gradient_position(paint.gradient, area, x, y);
          const auto c = gradient_color(paint.gradient, t, true);
          line[x] = qRgba(c.red, c.green, c.blue, qRound(255 * gradient_stop_opacity(paint.gradient, t, true)));
        }
      }
    }
    if (!oneGradient && row.visible) {
      QPainter painter(&tile);
      painter.setOpacity(row.opacity / 100.);
      if (image.isNull())
        painter.fillRect(tile.rect(), row.color);
      else
        painter.drawImage(0, 0, image);
    }
    records.append(QJsonObject{{"paint", script_vector::paint_json(paint)},
                               {"visible", row.visible},
                               {"opacity", row.opacity},
                               {"placement", row.placement},
                               {"adjust", numbers(row.adjustments)},
                               {"x", row.crop_x},
                               {"y", row.crop_y},
                               {"zoom", row.zoom}});
  }
  const auto description =
      (prefix + dependencies.join(',') + ";" +
       QString::fromLatin1(QJsonDocument(records).toJson(QJsonDocument::Compact).toBase64()))
          .toStdString();
  if (oneGradient) {
    result = rows[0].value;
    result.gradient.name = description;
    if (result.gradient.alpha_stops.empty()) result.gradient.alpha_stops = {{0, 1}, {1, 1}};
    for (auto& stop : result.gradient.alpha_stops) stop.opacity *= rows[0].opacity / 100.f;
  } else {
    result = {};
    result.kind = VectorFillKind::Pattern;
    result.pattern_id = generate_pattern_uuid();
    result.pattern_name = description;
    result.pattern_phase_x = bounds.x() - anchor.x();
    result.pattern_phase_y = bounds.y() - anchor.y();
    added.adopt({result.pattern_id, "Shape paint",
                 pixels_from_image_native(tile.convertToFormat(QImage::Format_RGBA8888))});
  }
  return true;
}

namespace {
class PaintModeTabs final : public QTabWidget {
 public:
  QSize sizeHint() const override { return selected_size(false); }
  QSize minimumSizeHint() const override { return selected_size(true); }

 private:
  QSize selected_size(bool minimum) const {
    const auto* page = currentWidget();
    const QSize content = page ? (minimum ? page->minimumSizeHint() : page->sizeHint()) : QSize(0, 0);
    const auto header = minimum ? tabBar()->minimumSizeHint() : tabBar()->sizeHint();
    const int frame = style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, this);
    return {std::max(content.width(), header.width()) + 2 * frame,
            content.height() + header.height() + 2 * frame};
  }
};

class ShapeColorEditor final : public QWidget {
 public:
  std::function<void(QColor)> changed;
  explicit ShapeColorEditor(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    picker_ = new PatchyColorPicker(Qt::black,this);  // color-literal-ok: default document fill
    layout->addWidget(picker_);
    connect(picker_,&PatchyColorPicker::colorSelected,this,[this](QColor c){if(changed) changed(c);});
  }
  void set(QColor c) {
    const QSignalBlocker block(picker_);
    picker_->setCurrentColor(c);

  }
  void pick(QColor c) { picker_->sampleColor(c); }
 private:
  PatchyColorPicker* picker_;

};

QSpinBox* percent_spin(int maximum = 100) {
  auto* box = new QSpinBox;
  box->setRange(0, maximum);
  box->setSuffix(" %");
  box->setKeyboardTracking(false);
  return box;
}
}  // namespace

namespace {
class GradientRail final : public QWidget {
 public:
  GradientRail(CanvasWidget* canvas, const LayerStyleGradient& gradient, Rect bounds)
      : QWidget(canvas), canvas_(canvas), gradient_(gradient), bounds_(bounds) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setGeometry(canvas->rect());
  }
  QLineF rail() const {
    const auto l = gradient_fill_line(gradient_,bounds_);
    return {canvas_->widget_position_f({l.start_x,l.start_y}),canvas_->widget_position_f({l.end_x,l.end_y})};
  }
  QPointF pointAt(double t) const {
    auto line = rail();
    if (gradient_.reverse)
      t = 1 - t;
    if (gradient_.type == LayerStyleGradientType::Angle) {
      line.setAngle(line.angle() - 360 * t);
      return line.p2();
    }
    return line.pointAt(t);
  }
  QPointF stopOffset(double t) const {
    const auto axis = rail().unitVector();
    const auto d = axis.p2() - axis.p1();
    return QPointF(-d.y(), d.x()) *
           ((gradient_.type == LayerStyleGradientType::Angle && t > .5) ? -17
                                                                        : 17);
  }
  QPointF stopPosition(float t) const { return pointAt(t) + stopOffset(t); }
  double locationAt(QPointF pt) const {
    const auto line = rail();
    double t;
    if (gradient_.type == LayerStyleGradientType::Angle) {
      t = QLineF(line.p1(), pt).angleTo(line) / 360.;
    } else {
      const auto d = line.p2() - line.p1();
      t = QPointF::dotProduct(pt - line.p1(), d) /
          std::max(0.0001, QPointF::dotProduct(d, d));
    }
    return std::clamp(gradient_.reverse ? 1 - t : t, 0., 1.);
  }
  float midpoint(int i) const {
    const auto &a = gradient_.color_stops[i - 1];
    const auto &b = gradient_.color_stops[i];
    return a.location + (b.location - a.location) * b.midpoint;
  }
  int activeStop{};

protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto line = rail();
    const auto center = line.p1();
    const auto d = line.p2() - center;
    const QPointF side(-d.y(), d.x());
    QPainterPath path;
    path.moveTo(center);
    path.lineTo(line.p2());
    if (gradient_.type == LayerStyleGradientType::Radial ||
        gradient_.type == LayerStyleGradientType::Angle)
      path.addEllipse(center, line.length(), line.length());
    else if (gradient_.type == LayerStyleGradientType::Diamond) {
      path.moveTo(center + d);
      path.lineTo(center + side);
      path.lineTo(center - d);
      path.lineTo(center - side);
      path.closeSubpath();
    }
    p.setPen(QPen(QColor(0, 0, 0, 135), 3));  // color-literal-ok: contrast shadow over artwork
    p.drawPath(path);
    p.setPen(QPen(Qt::white,1));  // color-literal-ok: paired light gradient guide over artwork
    p.drawPath(path);
    p.setBrush(Qt::white);  // color-literal-ok: gradient endpoint over artwork
    for (auto pt : {line.p1(), line.p2()})
      p.drawEllipse(pt, 4, 4);
    for (int i = 1; i < int(gradient_.color_stops.size()); ++i) {
      p.save();
      p.translate(pointAt(midpoint(i)));
      p.rotate(45);
      p.setBrush(Qt::white);  // color-literal-ok: gradient center handle over artwork
      p.setPen(palette().mid().color());
      p.drawRect(QRectF(-3, -3, 6, 6));
      p.restore();
    }
    for (int i = 0; i < int(gradient_.color_stops.size()); ++i) {
      const auto &stop = gradient_.color_stops[i];
      const auto rect =
          QRectF(stopPosition(stop.location) - QPointF(7, 7), QSizeF(14, 14));
      p.fillRect(rect, Qt::white);  // color-literal-ok: transparency swatch base
      for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x)
          p.fillRect(QRectF(rect.x() + 7 * x, rect.y() + 7 * y, 7, 7),
                     (x + y) % 2 ? Qt::white : Qt::lightGray);  // color-literal-ok: transparency checkerboard
      auto c = color(stop.color);
      c.setAlphaF(gradient_stop_opacity(gradient_, stop.location));
      p.fillRect(rect, c);
      p.setPen(QPen(i == activeStop ? palette().highlight().color()
                                    : QColor(Qt::white),  // color-literal-ok: outline against gradient stop colors
                    2));
      p.setBrush(Qt::NoBrush);
      p.drawRect(rect);
    }
  }
 private:
  CanvasWidget* canvas_;
  const LayerStyleGradient& gradient_;
  Rect bounds_;
};
}  // namespace

std::optional<InspectorPaint> pick_inspector_paint(QWidget* anchor, QWidget* dock_edge, CanvasWidget* canvas, InspectorPaint row,
                                                   const PatternStore& patterns, QRect area,
                                                   std::function<void(std::optional<InspectorPaint>)> livePreview) {
  const auto bounds = area.size();
  QDialog dialog(anchor->window(), Qt::Tool | Qt::WindowTitleHint | Qt::WindowCloseButtonHint);
  PickerCanvasNavigation navigation(dialog);
  dialog.setObjectName("inspectorPaintPicker");
  dialog.setProperty("pickerCanvas",QVariant::fromValue(static_cast<QObject*>(canvas)));
  dialog.setWindowTitle(caption("Shape paint", "形状颜色"));
  auto* layout = new QVBoxLayout(&dialog);
  layout->setContentsMargins(10, 8, 10, 8);
  layout->setSpacing(6);
  layout->setSizeConstraint(QLayout::SetFixedSize);
  auto* tabs = new PaintModeTabs;
  tabs->setObjectName("paintModes");
  layout->addWidget(tabs);
  auto* solid = new QWidget;
  auto* grad = new QWidget;
  auto* picture = new QWidget;
  for (auto [page, kind] : {std::pair{solid, VectorFillKind::Solid},
                            {grad, VectorFillKind::Gradient},
                            {picture, VectorFillKind::Pattern}})
    tabs->addTab(page, inspector_paint_label(kind));
  auto* solids = new QVBoxLayout(solid);
  solids->setContentsMargins(6, 6, 6, 4);
  auto* solidEditor = new ShapeColorEditor(solid);
  solids->addWidget(solidEditor);
  auto initial = row.color;
  initial.setAlphaF(row.opacity / 100.);
  solidEditor->set(initial);

  auto& g = row.value.gradient;
  if (row.value.kind != VectorFillKind::Gradient || g.color_stops.empty()) {
    g = {};
    g.color_stops = {{0, rgb(row.color)}, {1, {255, 255, 255}}};
    g.alpha_stops = {{0, 1}, {1, 1}};
  }
  auto* gradientLayout = new QVBoxLayout(grad);
  auto* tools = new QHBoxLayout;
  gradientLayout->addLayout(tools);
  auto* type = new QComboBox;
  type->addItems({QObject::tr("Linear"), QObject::tr("Radial"), QObject::tr("Angle"), QObject::tr("Reflected"),
                  QObject::tr("Diamond")});
  type->setCurrentIndex(int(g.type));
  tools->addWidget(type, 1);
  auto* angle = new QSpinBox;
  angle->setRange(-360, 360);
  angle->setSuffix(QStringLiteral("°"));
  angle->setValue(qRound(g.angle_degrees));
  tools->addWidget(angle);
  auto* reverse = new QToolButton;
  reverse->setText(QStringLiteral("⇄"));
  reverse->setToolTip(caption("Reverse gradient", "反转渐变"));
  reverse->setCheckable(true);
  reverse->setChecked(g.reverse);
  tools->addWidget(reverse);
  auto* ramp = new QLabel;
  ramp->setFixedHeight(30);
  gradientLayout->addWidget(ramp);
  auto* stops = new QHBoxLayout;
  gradientLayout->addLayout(stops);
  stops->addWidget(new QLabel(caption("Stops", "色标")));
  stops->addStretch();
  auto* location = percent_spin();
  stops->addWidget(location);
  auto* add = new QToolButton;
  add->setText("+");
  stops->addWidget(add);
  auto* remove = new QToolButton;
  remove->setText(QStringLiteral("−"));
  stops->addWidget(remove);
  auto* which = new QTreeWidget;
  which->setObjectName("paintStops");
  which->setRootIsDecorated(false);
  which->setHeaderHidden(true);
  which->setColumnCount(3);
  which->setUniformRowHeights(true);
  which->setMaximumHeight(82);
  which->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  which->header()->setStretchLastSection(true);
  gradientLayout->addWidget(which);
  auto* stopEditor = new ShapeColorEditor(grad);
  gradientLayout->addWidget(stopEditor);
  gradientLayout->addStretch();
  int selected = 0;
  const Rect gradientBounds{area.x(),area.y(),area.width(),area.height()};
  GradientRail rail(canvas,g,gradientBounds);
  rail.hide();
  QTimer previewTimer;
  previewTimer.setSingleShot(true);
  QObject::connect(&previewTimer, &QTimer::timeout, &dialog, [&] {
    if (tabs->currentIndex() == 2) {
      livePreview(std::nullopt);
      return;
    }
    auto draft=row;
    draft.value.kind = tabs->currentIndex() == 0 ? VectorFillKind::Solid
                                                 : VectorFillKind::Gradient;
    if (draft.value.kind == VectorFillKind::Solid)
      draft.value.color = rgb(row.color);
    livePreview(draft);
  });
  const auto refreshCanvas = [&] {
    rail.activeStop = selected;
    rail.setGeometry(canvas->rect());
    rail.setVisible(tabs->currentIndex()==1);
    if (rail.isVisible()) {
      rail.raise();
      rail.update();
    }
    if (!previewTimer.isActive())
      previewTimer.start(24);
  };
  solidEditor->changed = [&](QColor c) {
    row.color = c.toRgb();
    row.color.setAlpha(255);
    row.opacity = qRound(100 * c.alphaF());
    refreshCanvas();
  };
  const auto redraw = [&] {
    refreshCanvas();
    QPixmap swatch(300, 30);
    QPainter painter(&swatch);
    for (int x = 0; x < 300; ++x) {
      const float t = g.reverse ? 1 - x / 299.f : x / 299.f;
      auto c = color(gradient_color(g, t, true));
      c.setAlphaF(gradient_stop_opacity(g, t, true));
      painter.fillRect(x, 0, 1, 30, dialog.palette().base());
      painter.fillRect(x, 0, 1, 30, c);
    }
    painter.end();
    ramp->setPixmap(swatch);
    ramp->setScaledContents(true);
    const QSignalBlocker cb(which), lb(location);
    which->clear();
    for (const auto& stop : g.color_stops) {
      const auto c = color(stop.color);
      auto* item = new QTreeWidgetItem(
          which, {QString::number(qRound(100 * stop.location)) + " %", c.name().mid(1).toUpper(),
                  QString::number(qRound(100 * gradient_stop_opacity(g, stop.location))) + " %"});
      QPixmap chip(14, 14);
      chip.fill(c);
      item->setIcon(1, chip);
    }
    which->setCurrentItem(which->topLevelItem(selected));
    const auto& stop = g.color_stops.at(selected);
    location->setValue(qRound(100 * stop.location));
    auto c = color(stop.color);
    c.setAlphaF(gradient_stop_opacity(g, stop.location));
    stopEditor->set(c);
    remove->setEnabled(g.color_stops.size() > 2);
    add->setEnabled(g.color_stops.size() < 256);
  };
  auto* metals = new QComboBox(grad);
  metals->setObjectName(QStringLiteral("shapeMetallicGoldPresets"));
  metals->setPlaceholderText(QObject::tr("Metallic Gold"));
  metals->setAccessibleName(QObject::tr("Metallic Gold"));
  metals->setIconSize(QSize(66, 16));
  for (const auto& preset : builtin_gradient_presets()) {
    if (std::string_view(preset.english_folder) == "Metallic Gold") {
      metals->addItem(gradient_thumbnail(preset.definition, 66, 16),
                      QObject::tr(preset.english_name), QString::fromLatin1(preset.id));
    }
  }
  metals->setCurrentIndex(-1);
  gradientLayout->insertWidget(1, metals);
  QObject::connect(metals, &QComboBox::activated, &dialog, [&](int index) {
    const auto* preset = find_builtin_gradient_preset(metals->itemData(index).toString().toStdString());
    if (!preset) return;
    static_cast<GradientDefinition&>(g) = preset->definition;
    g.name = preset->english_name;
    selected = 0;
    metals->setCurrentIndex(-1);
    redraw();
  });
  const auto editStop = [&](float newLocation, QColor newColor) {
    const auto old = g.color_stops[selected].location;
    auto it = std::ranges::find_if(g.alpha_stops, [&](auto s) { return std::abs(s.location - old) < .00001; });
    if (it != g.alpha_stops.end()) g.alpha_stops.erase(it);
    g.alpha_stops.push_back({newLocation, newColor.alphaF()});
    g.color_stops[selected].location = newLocation;
    g.color_stops[selected].color = rgb(newColor);
    std::stable_sort(g.color_stops.begin(), g.color_stops.end(),
                     [](auto a, auto b) { return a.location < b.location; });
    std::stable_sort(g.alpha_stops.begin(), g.alpha_stops.end(),
                     [](auto a, auto b) { return a.location < b.location; });
    selected =
        int(std::ranges::find_if(
                g.color_stops, [&](auto s) { return s.location == newLocation && s.color == rgb(newColor); }) -
            g.color_stops.begin());
    redraw();
  };
  QObject::connect(type, &QComboBox::currentIndexChanged, &dialog,
                   [&](int index) { g.type = LayerStyleGradientType(index); refreshCanvas(); });
  QObject::connect(angle, &QSpinBox::valueChanged, &dialog, [&](int degrees) { g.angle_degrees = degrees; refreshCanvas(); });
  QObject::connect(reverse, &QToolButton::toggled, &dialog, [&](bool on) {
    g.reverse = on;
    redraw();
  });
  QObject::connect(which, &QTreeWidget::currentItemChanged, &dialog, [&](QTreeWidgetItem* item) {
    if (!item) return;
    selected = which->indexOfTopLevelItem(item);
    rail.activeStop = selected;
    rail.update();
    const auto& stop = g.color_stops[selected];
    const QSignalBlocker block(location);
    location->setValue(qRound(100 * stop.location));
    auto c = color(stop.color);
    c.setAlphaF(gradient_stop_opacity(g, stop.location));
    stopEditor->set(c);
  });
  QObject::connect(location, &QSpinBox::valueChanged, &dialog, [&](int pos) {
    const auto& stop = g.color_stops[selected];
    auto c = color(stop.color);
    c.setAlphaF(gradient_stop_opacity(g, stop.location));
    editStop(pos / 100.f, c);
  });
  stopEditor->changed = [&](QColor c) { editStop(g.color_stops[selected].location, c); };
  QObject::connect(add, &QToolButton::clicked, &dialog, [&] {
    float start = 0, end = 1, gap = -1, last = 0;
    for (const auto& stop : g.color_stops) {
      if (stop.location - last > gap) {
        gap = stop.location - last;
        start = last;
        end = stop.location;
      }
      last = stop.location;
    }
    if (1 - last > gap) {
      start = last;
      end = 1;
    }
    const float t = (start + end) * .5f;
    auto c = color(gradient_color(g, t, true));
    c.setAlphaF(gradient_stop_opacity(g, t));
    selected = int(g.color_stops.size());
    g.color_stops.push_back({t, rgb(c)});
    editStop(t, c);
  });
  QObject::connect(remove, &QToolButton::clicked, &dialog, [&] {
    if (g.color_stops.size() <= 2) return;
    const float pos = g.color_stops[selected].location;
    g.color_stops.erase(g.color_stops.begin() + selected);
    std::erase_if(g.alpha_stops, [&](auto s) { return s.location == pos; });
    selected = std::min(selected, int(g.color_stops.size()) - 1);
    redraw();
  });
  redraw();
  auto* images = new QVBoxLayout(picture);
  auto* placement = new QComboBox;
  placement->setObjectName("imagePlacement");
  placement->addItems(
      {caption("Fill", "填满"), caption("Fit", "适应"), caption("Crop", "裁剪"), caption("Tile", "平铺")});
  placement->setCurrentIndex(row.placement);
  images->addWidget(placement);
  auto* preview = new QLabel;
  preview->setAlignment(Qt::AlignCenter);
  preview->setMinimumHeight(140);
  auto* imageArea = new QGridLayout;
  images->addLayout(imageArea);
  imageArea->addWidget(preview, 0, 0);
  auto* upload = new QPushButton(caption("Choose image…", "从电脑选择图片…"));
  upload->setObjectName("inspectorChooseImage");
  imageArea->addWidget(upload, 0, 0, Qt::AlignBottom | Qt::AlignHCenter);
  auto* notice = new QLabel;
  notice->setWordWrap(true);
  notice->hide();
  images->addWidget(notice);
  auto* crop = new QWidget;
  auto* cropForm = new QFormLayout(crop);
  cropForm->setContentsMargins(0, 0, 0, 0);
  images->addWidget(crop);
  auto* x = percent_spin();
  auto* y = percent_spin();
  auto* zoom = percent_spin(400);
  zoom->setMinimum(100);
  x->setValue(row.crop_x);
  y->setValue(row.crop_y);
  zoom->setValue(row.zoom);
  cropForm->addRow("X", x);
  cropForm->addRow("Y", y);
  cropForm->addRow(caption("Zoom", "缩放"), zoom);
  auto* adjust = new QFormLayout;
  images->addLayout(adjust);
  const QStringList labels = {caption("Exposure", "曝光"),     caption("Contrast", "对比度"),
                              caption("Saturation", "饱和度"), caption("Temperature", "色温"),
                              caption("Tint", "色调"),         caption("Highlights", "高光"),
                              caption("Shadows", "阴影")};
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  QImage pictureSource = source_image(row, patterns);
  const auto redrawImage = [&] {
    const auto fit = bounds.scaled(250, 130, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
    const auto img = draw_image(row, pictureSource, fit, fit.width() / double(std::max(1, bounds.width())));
    QPixmap swatch(250, 140);
    QPainter background(&swatch);
    auto checker = dialog.palette().mid().color();
    for (int y0 = 0; y0 < 140; y0 += 10)
      for (int x0 = 0; x0 < 250; x0 += 10)
        background.fillRect(x0, y0, 10, 10, ((x0 + y0) / 10) % 2 ? checker : dialog.palette().base().color());
    if (!img.isNull()) background.drawImage(QPoint((250 - img.width()) / 2, (140 - img.height()) / 2), img);
    background.end();
    preview->setPixmap(swatch);
    crop->setVisible(row.placement == 2);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(tabs->currentIndex() != 2 || !img.isNull());
  };
  for (int i = 0; i < 7; ++i) {
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setRange(-100, 100);
    slider->setValue(row.adjustments[i]);
    adjust->addRow(labels[i], slider);
    QObject::connect(slider, &QSlider::valueChanged, &dialog, [&, i](int value) {
      row.adjustments[i] = value;
      redrawImage();
    });
  }
  QObject::connect(placement, &QComboBox::currentIndexChanged, &dialog, [&](int v) {
    row.placement = v;
    redrawImage();
  });
  for (auto* sp : {x, y, zoom})
    QObject::connect(sp, &QSpinBox::valueChanged, &dialog, [&] {
      row.crop_x = x->value();
      row.crop_y = y->value();
      row.zoom = zoom->value();
      redrawImage();
    });
  QObject::connect(upload, &QPushButton::clicked, &dialog, [&] {
    const auto path = get_open_file_name(&dialog, upload->text(), {},
                                         caption("Images", "图片") +
                                             " (*.png *.jpg *.jpeg *.webp *.tif *.tiff *.bmp *.gif *.heic);;" +
                                             caption("All files", "所有文件") + " (*)");
    if (path.isEmpty()) return;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    auto img = reader.read();
    if (img.isNull()) {
      notice->setText(reader.errorString());
      notice->show();
      return;
    }
    if (!psd::pattern_tile_fits(img.width(), img.height())) {
      notice->setText(caption("PSD image paints support up to 30,000 px per side and 67.1 MP per image.",
                              "PSD 图片填充每边最多 30,000 像素，每张最多约 6,710 万像素。"));
      notice->show();
      return;
    }
    notice->hide();
    row.imported = img;
    pictureSource = img;
    redrawImage();
  });
  const auto fitPage = [&] {
    for (int i = 0; i < tabs->count(); ++i) {
      const auto policy = i == tabs->currentIndex() ? QSizePolicy::Preferred : QSizePolicy::Ignored;
      tabs->widget(i)->setSizePolicy(policy, policy);
    }
    tabs->updateGeometry();
    layout->invalidate();
    layout->activate();
    const QSize preferred = layout->sizeHint();
    dialog.resize(std::max(dialog.isVisible() ? dialog.width() : dialog.minimumWidth(), preferred.width()),
                  preferred.height());
  };
  QObject::connect(tabs, &QTabWidget::currentChanged, &dialog, [&] {
    redrawImage();
    refreshCanvas();
    fitPage();
  });
  tabs->setCurrentIndex(row.value.kind == VectorFillKind::Gradient  ? 1
                        : row.value.kind == VectorFillKind::Pattern ? 2
                                                                    : 0);
  redrawImage();
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  QPointer<CanvasWidget> target(canvas);
  ReferenceSampleFilter pinned_sample;
  pinned_sample.receive = [&](std::optional<QColor> color) {
    if (tabs->currentIndex()==2) return false;
    if (color) (tabs->currentIndex()==0 ? solidEditor : stopEditor)->pick(*color);
    return true;
  };
  dialog.installEventFilter(&pinned_sample);
  QImage sampleSource;
  enum class Drag { None, Start, End, Rail, Stop, Midpoint };
  Drag drag=Drag::None;
  int midpointIndex = 0;
  QPoint press;
  QPointF stopDragOffset;
  GradientFillLine initialLine{};
  if (target)
    target->set_transient_read_interaction(
        [&](const CanvasReadGesture& event) {
          if (event.phase == CanvasReadPhase::Dismiss) {
            dialog.reject();
            return;
          }
          if (target && tabs->currentIndex()==1) {
            const auto pt=QPointF(target->mapFromGlobal(event.global_position));
            const auto line=rail.rail();
            const auto delta=line.p2()-line.p1();
            const auto length2=QPointF::dotProduct(delta,delta);
            const auto t=length2>0 ? std::clamp(QPointF::dotProduct(pt-line.p1(),delta)/length2,0.,1.) : 0.;
            if (event.phase==CanvasReadPhase::Press) {
              press=event.document_position;
              initialLine=gradient_fill_line(g,gradientBounds);
              if (QLineF(pt, line.p1()).length() < 9)
                drag = g.type == LayerStyleGradientType::Linear ? Drag::Start
                                                                : Drag::Rail;
              else if (QLineF(pt,line.p2()).length()<9) drag=Drag::End;
              else {
                for (int i=0; i<int(g.color_stops.size()); ++i)
                  if (QLineF(pt,rail.stopPosition(g.color_stops[i].location)).length()<9) {
                    selected = i;
                    stopDragOffset = rail.stopOffset(g.color_stops[i].location);
                    which->setCurrentItem(which->topLevelItem(i));
                    drag = Drag::Stop;
                    break;
                  }
                for (int i = 1;
                     drag == Drag::None && i < int(g.color_stops.size()); ++i)
                  if (QLineF(pt, rail.pointAt(rail.midpoint(i))).length() < 7) {
                    midpointIndex = i;
                    drag = Drag::Midpoint;
                  }
                if (drag==Drag::None && QLineF(pt,line.pointAt(t)).length()<6) drag=Drag::Rail;
              }
              if (drag!=Drag::None) return;
            } else if (drag!=Drag::None) {
              if (event.phase == CanvasReadPhase::Release ||
                  event.phase == CanvasReadPhase::Cancel) {
                drag = Drag::None;
                return;
              }
              if (event.phase!=CanvasReadPhase::Drag) return;
              if (drag==Drag::Stop) {
                const auto stop=g.color_stops[selected];
                auto c=color(stop.color); c.setAlphaF(gradient_stop_opacity(g,stop.location));
                editStop(rail.locationAt(pt - stopDragOffset), c);
              } else if (drag == Drag::Midpoint) {
                const auto start = g.color_stops[midpointIndex - 1].location;
                const auto end = g.color_stops[midpointIndex].location;
                if (end > start) {
                  const auto mid =
                      (rail.locationAt(pt) - start) / (end - start);
                  set_gradient_color_midpoint(g, midpointIndex, mid);
                  for (size_t i = 1; i < g.alpha_stops.size(); ++i)
                    if (g.alpha_stops[i - 1].location == start &&
                        g.alpha_stops[i].location == end)
                      set_gradient_alpha_midpoint(g, i, mid);
                  redraw();
                }
              } else {
                auto moved=initialLine;
                const auto d=event.document_position-press;
                if (drag!=Drag::End) { moved.start_x+=d.x(); moved.start_y+=d.y(); }
                if (drag!=Drag::Start) { moved.end_x+=d.x(); moved.end_y+=d.y(); }
                place_gradient_fill_line(g,gradientBounds,moved);
                const QSignalBlocker block(angle);
                angle->setValue(qRound(g.angle_degrees));
                refreshCanvas();
              }
              return;
            }
          }
          if (!target || tabs->currentIndex() == 2)
            return;
          if (event.phase == CanvasReadPhase::Press)
            sampleSource = target->automatic_selection_source(true, nullptr);
          if (event.phase != CanvasReadPhase::Press)
            return;
          if (sampleSource.rect().contains(event.document_position))
            (tabs->currentIndex() == 0 ? solidEditor : stopEditor)
                ->pick(sampleSource.pixelColor(event.document_position));
        },
        eyedropper_cursor());
  auto cleanup = qScopeGuard([&] {
    if (target) target->clear_transient_read_interaction();
  });
  dialog.setMinimumWidth(304);
  fitPage();
  if (dock_edge && dock_edge->isVisible()) {
    const QPoint top = anchor->mapToGlobal(QPoint{});
    const int left = dock_edge->mapToGlobal(QPoint{}).x() - 6;
    dialog.setProperty("studioLeftDialogAnchor", QRect(QPoint(left, top.y()), QSize(1, 1)));
  }
  place_picker_near_pointer(dialog, anchor, dock_edge);
  if (run_non_modal_dialog(dialog) != QDialog::Accepted) return {};
  row.value.kind = tabs->currentIndex() == 0   ? VectorFillKind::Solid
                   : tabs->currentIndex() == 1 ? VectorFillKind::Gradient
                                               : VectorFillKind::Pattern;
  if (row.value.kind == VectorFillKind::Solid) {
    row.value.color = rgb(row.color);
    remember_shape_recent_color(row.value.color);
  }
  return row;
}
}  // namespace patchy::ui
