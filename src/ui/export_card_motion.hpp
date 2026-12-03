#pragma once
#include <QPixmap>
#include <QVariantAnimation>
#include <QWidget>
#include <functional>
#include <vector>

namespace patchy::ui {
// A transient, click-through layer. All coordinates are local to the editor window.
class ExportCardMotion final : public QWidget {
 public:
  ExportCardMotion(QWidget* window, QPixmap picture, QRectF from, QRectF to,
                   QRectF visible_source, bool dust, std::function<void()> done);
 protected:
  void paintEvent(QPaintEvent*) override;
 private:
  struct Grain { QRect patch; QPointF travel; qreal delay; };
  QPixmap picture_;
  QRectF from_, to_, source_;
  bool dust_;
  std::vector<Grain> grains_;
  QVariantAnimation clock_;
};
}
