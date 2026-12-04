#pragma once

#include "ui/canvas_widget.hpp"
#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QNativeGestureEvent>
#include <QWheelEvent>

namespace patchy::ui {

// A picker can own keyboard focus, and screen sampling covers the desktop with
// a transparent tool window. Route navigation only over a visible canvas.
class PickerCanvasNavigation final : public QObject {
 public:
  explicit PickerCanvasNavigation(QWidget& picker) : QObject(&picker), picker_(picker) {
    qApp->installEventFilter(this);
  }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (!picker_.isVisible() || !qobject_cast<QWidget*>(watched)) return false;
    QPoint global;
    double factor;
    if (event->type() == QEvent::Wheel) {
      auto* wheel = static_cast<QWheelEvent*>(event);
      global = wheel->globalPosition().toPoint();
      factor = CanvasWidget::wheel_zoom_factor(*wheel);
    } else if (event->type() == QEvent::NativeGesture) {
      auto* gesture = static_cast<QNativeGestureEvent*>(event);
      if (gesture->gestureType() != Qt::ZoomNativeGesture) return false;
      global = gesture->globalPosition().toPoint();
      factor = 1.0 + gesture->value();
    } else if (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) {
      auto* key = static_cast<QKeyEvent*>(event);
      if (key->matches(QKeySequence::ZoomIn) ||
          (key->key() == Qt::Key_Equal && key->modifiers() == Qt::ControlModifier)) factor = 1.1;
      else if (key->matches(QKeySequence::ZoomOut)) factor = 1.0 / 1.1;
      else return false;
      global = QCursor::pos();
    } else {
      return false;
    }

    QWidget* hit = QApplication::widgetAt(global);
    // widgetAt sees the screen sampler itself. Query the picker's document
    // window underneath it, keeping controls and dock panels out of the hit.
    if (hit && hit->property("patchyScreenSampler").toBool()) {
      QWidget* root = picker_.window();
      while (root->parentWidget()) root = root->parentWidget()->window();
      hit = root->childAt(root->mapFromGlobal(global));
    }
    for (; hit; hit = hit->parentWidget()) {
      if (auto* canvas = qobject_cast<CanvasWidget*>(hit)) {
        if (event->type() != QEvent::ShortcutOverride)
          canvas->zoom_at_widget_point(canvas->mapFromGlobal(global), factor);
        event->accept();
        return true;
      }
    }
    return false;
  }

 private:
  QWidget& picker_;
};
}  // namespace patchy::ui
