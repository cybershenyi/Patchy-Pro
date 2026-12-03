#pragma once
#include <QPixmap>
#include <QVariantAnimation>
#include <QWidget>
#include <functional>
#include <vector>

namespace patchy::ui {
struct ExportPhotoFrame {
  QRectF box;
  qreal travel;
  qreal elevation;
};
ExportPhotoFrame export_photo_frame(QRectF from, QRectF to, qreal progress);
#ifdef Q_OS_MACOS
bool animate_export_photo(QWidget* owner, const QPixmap& picture, QRectF from, QRectF to, QRectF source, int duration);
bool follow_export_display(QWidget* owner, std::function<bool(double)> frame);
#endif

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
  qreal progress_{};
  std::vector<Grain> grains_;
  QVariantAnimation clock_;
};
}
