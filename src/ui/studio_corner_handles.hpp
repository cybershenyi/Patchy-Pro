#pragma once
#include "ui/canvas_widget.hpp"
#include "ui/theme_palette.hpp"
#include "core/vector_shape.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <functional>

namespace patchy::ui {
struct CornerHandleTarget { LayerId id; LiveShapeParams shape; };

// A small child only covers its own hit area. The rest of the canvas keeps its ordinary tools.
class StudioCornerHandle final : public QWidget {
public:
  using Read = std::function<std::optional<CornerHandleTarget>()>;
  using Write = std::function<void(LayerId,int,double,bool)>;
  StudioCornerHandle(CanvasWidget* canvas, int corner, Read read, Write write)
      : QWidget(canvas), canvas_(canvas), corner_(corner), read_(std::move(read)), write_(std::move(write)) {
    setObjectName(QString("shapeCornerHandle%1").arg(corner));
    setFixedSize(16,16);
    setStyleSheet(QStringLiteral("background: transparent;"));
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    hide();
    canvas->installEventFilter(this);
  }
protected:
  bool eventFilter(QObject*, QEvent* event) override {
    if (event->type() == QEvent::Paint) {
      const auto target = read_();
      if (!target) { hide(); return false; }
      const auto& s = target->shape;
      const double side = std::min(s.right-s.left, s.bottom-s.top);
      if (side * canvas_->zoom() < 36) { hide(); return false; }
      const double inset = std::min(side * .43, 12 / canvas_->zoom() + s.corner_radii[corner_] * .5);
      const double x = right() ? s.right-inset : s.left+inset;
      const double y = bottom() ? s.bottom-inset : s.top+inset;
      move(canvas_->widget_position_f(QPointF(x,y) + canvas_->live_shape_move_offset(target->id)).toPoint()-QPoint(8,8));
      if (isHidden()) { show(); raise(); }
    }
    return false;
  }
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& colors = theme();
    const bool active = underMouse() || initial_.has_value();
    p.setPen(QPen(colors.accent, active ? 2.0 : 1.25));
    p.setBrush(colors.text_on_accent);
    p.drawEllipse(QPointF(8,8),4.5,4.5);
  }
  void mousePressEvent(QMouseEvent* e) override {
    if (e->button() != Qt::LeftButton) return;
    initial_ = read_();
    origin_ = documentPoint(e);
    first_ = true;
    single_ = e->modifiers().testFlag(Qt::AltModifier);
  }
  void mouseMoveEvent(QMouseEvent* e) override { drag(e); }
  void mouseReleaseEvent(QMouseEvent* e) override {
    if (e->button()==Qt::LeftButton) { drag(e); initial_.reset(); }
  }
private:
  bool right() const { return corner_==1 || corner_==2; }
  bool bottom() const { return corner_>=2; }
  QPointF documentPoint(QMouseEvent* e) const {
    return canvas_->document_point_for_widget_position(canvas_->mapFromGlobal(e->globalPosition()));
  }
  void drag(QMouseEvent* e) {
    if (!initial_) return;
    const auto target=read_();
    if (!target || target->id!=initial_->id) { initial_.reset(); return; }
    const auto& s=initial_->shape;
    const auto delta=documentPoint(e)-origin_;
    const double radius=std::clamp(s.corner_radii[corner_]+(right()?-delta.x():delta.x())+
                                  (bottom()?-delta.y():delta.y()), 0., std::min(s.right-s.left,s.bottom-s.top)*.5);
    if (std::abs(radius-target->shape.corner_radii[corner_])<.01) return;
    write_(target->id,single_?corner_:-1,radius,first_);
    first_=false;
  }
  CanvasWidget* canvas_;
  int corner_;
  Read read_;
  Write write_;
  std::optional<CornerHandleTarget> initial_;
  QPointF origin_;
  bool first_=true, single_=false;
};
}
