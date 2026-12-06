#pragma once
#include <QPixmap>
#include <QVariantAnimation>
#include <QWidget>
#include <functional>
#include <vector>

namespace patchy::ui {
enum class ExportCardEffect { Receipt, Archive, ArchiveReceipt, Dust };

struct ExportPhotoFrame {
  QRectF box;
  qreal travel;
  qreal elevation;
};
ExportPhotoFrame export_photo_frame(QRectF from, QRectF to, qreal progress, ExportCardEffect effect = ExportCardEffect::Receipt);
#ifdef Q_OS_MACOS
bool animate_export_photo(QWidget* owner, const QPixmap& picture, QRectF from, QRectF to, QRectF source, int duration, ExportCardEffect effect);
bool follow_export_display(QWidget* owner, std::function<bool(double)> frame);
#endif

// A transient, click-through layer. All coordinates are local to the editor window.
class ExportCardMotion final : public QWidget {
 public:
  ExportCardMotion(QWidget* window, QPixmap picture, QRectF from, QRectF to,
                   QRectF visible_source, ExportCardEffect effect, std::function<void()> done);
 protected:
  void paintEvent(QPaintEvent*) override;
 private:
  void advance(qreal progress);
  struct Grain { QRect patch; QPointF travel; qreal delay; };
  QPixmap picture_;
  QRectF from_, to_, source_;
  ExportCardEffect effect_;
  qreal progress_{};
  std::vector<Grain> grains_;
  QVariantAnimation clock_;
};

void show_archive_completion_burst(QWidget* window, QPoint center, std::function<void()> done);
}
