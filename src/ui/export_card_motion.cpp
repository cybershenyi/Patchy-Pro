#include "ui/export_card_motion.hpp"
#include "ui/theme_palette.hpp"
#include <QPainter>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <utility>

namespace patchy::ui {
namespace {
QRectF interpolate(QRectF a, QRectF b, qreal t) {
  return QRectF(a.topLeft()*(1-t)+b.topLeft()*t, a.size()*(1-t)+b.size()*t);
}
}
ExportPhotoFrame export_photo_frame(QRectF from, QRectF to, qreal progress, ExportCardEffect effect) {
  const bool archive = effect == ExportCardEffect::Archive;
  const bool paired = archive || effect == ExportCardEffect::ArchiveReceipt;
  const auto elevation = QEasingCurve(QEasingCurve::OutCubic).valueForProgress(
      std::clamp(progress / .24, 0., 1.));
  auto raised = from.adjusted(-from.width()*.025, -from.height()*.025,
                               from.width()*.025,  from.height()*.025);
  raised.translate(0, -std::min(8., from.height()*.02));
  if (archive) raised.translate(-std::clamp(from.width()*.045, 9., 23.), -5.);
  const qreal travelEnd = paired ? .86 : 1.;
  const auto travel = QEasingCurve(QEasingCurve::InOutCubic).valueForProgress(
      std::clamp((progress - .32) / (travelEnd - .32), 0., 1.));
  const QRectF landing = archive ? to.adjusted(-3, -5, 3, 2) : to;
  auto frame = ExportPhotoFrame{interpolate(interpolate(from, raised, elevation), landing, travel),
                                travel, elevation};
  if (archive) {
    // The left copy presses into the archive slot during the final part of the paired flight.
    const auto settle = QEasingCurve(QEasingCurve::OutCubic).valueForProgress(
        std::clamp((progress - travelEnd) / (1. - travelEnd), 0., 1.));
    frame.box = interpolate(frame.box, to, settle);
    frame.elevation *= 1. - settle;
  }
  return frame;
}

ExportCardMotion::ExportCardMotion(QWidget* window, QPixmap picture, QRectF from, QRectF to,
                                   QRectF source, ExportCardEffect effect, std::function<void()> done)
    : QWidget(window), picture_(std::move(picture)), from_(from), to_(to), source_(source), effect_(effect) {
  const bool archive = effect == ExportCardEffect::Archive;
  const bool dust = effect == ExportCardEffect::Dust;
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setObjectName(archive ? "studioArchiveFlight" : dust ? "quickExportDust" : "quickExportLift");
  setStyleSheet(QStringLiteral("QWidget#quickExportLift,QWidget#quickExportDust,QWidget#studioArchiveFlight {background:transparent;border:0;}"));
  setAttribute(Qt::WA_NoSystemBackground);
  setFocusPolicy(Qt::NoFocus);
  setGeometry(window->rect());
  if (dust) {
    // Snapshot colours stay on the grains, including filename glyphs and button outlines.
    unsigned seed=19;
    auto sample=[&] { seed=1664525u*seed+1013904223u; return (seed>>8)/16777216.; };
    constexpr int cell=6;
    setGeometry(from.adjusted(-70,-80,70,12).toAlignedRect().intersected(window->rect()));
    from_.translate(-pos());
    for (int y=0;y<picture_.height();y+=cell) for(int x=0;x<picture_.width();x+=cell) {
      const auto tile=QRect(x,y,cell,cell).intersected(picture_.rect());
      grains_.push_back({tile,{(sample()-.38)*70,-12-sample()*66},
          .14*x/std::max(1,picture_.width())+.24*sample()});
    }
  }
  clock_.setStartValue(0.);
  clock_.setEndValue(1.);
  clock_.setDuration(dust ? 560 : effect == ExportCardEffect::Receipt ? 900 : 1000);
  auto finish=[this,done=std::move(done)]{
    hide(); deleteLater(); if(done) done();
  };
#ifdef Q_OS_MACOS
  if (!dust && animate_export_photo(this, picture_, from_, to_, source_, clock_.duration(), effect_)) {
    setProperty(archive ? "nativeArchiveFlight" : "nativeExportLift",true);
    QTimer::singleShot(clock_.duration(), Qt::PreciseTimer, this, finish);
    return;
  }
#endif
  show(); raise();
#ifdef Q_OS_MACOS
  if (follow_export_display(this,[this,finish,start=-1.](double now) mutable {
    if (start<0.) start=now;
    const qreal next = 1000.*(now-start)/clock_.duration();
    if (next>=1.) {finish();return false;}
    advance(next);
    return true;
  })) return;
#endif
  connect(&clock_,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){advance(value.toReal());});
  connect(&clock_,&QVariantAnimation::finished,this,finish);
  clock_.start();
}
void ExportCardMotion::advance(qreal progress) {
  const qreal previous = std::exchange(progress_, progress);
  if (effect_ == ExportCardEffect::Dust || effect_ == ExportCardEffect::Receipt) {
    update();
    return;
  }
  // The Qt fallback only needs to clear the old photograph and paint its new bounds.
  const auto before = export_photo_frame(from_, to_, previous, effect_).box;
  const auto after = export_photo_frame(from_, to_, progress, effect_).box;
  update(before.united(after).adjusted(-15,-15,15,23).toAlignedRect());
}

void ExportCardMotion::paintEvent(QPaintEvent*) {
  QPainter p(this);
  const qreal t=progress_;
  if (effect_ == ExportCardEffect::Dust) {
    std::vector<QPainter::PixmapFragment> fragments;
    fragments.reserve(grains_.size());
    for (const auto& g : grains_) {
      const qreal age=std::clamp((t-g.delay)/(1.-g.delay),0.,1.);
      const auto d=from_.topLeft()+g.patch.center()+g.travel*(age*age);
      const qreal scale=1.-age*.9;
      fragments.push_back(QPainter::PixmapFragment::create(d,g.patch,scale,scale,0.,1.-age));
    }
    p.drawPixmapFragments(fragments.data(),static_cast<int>(fragments.size()),picture_);
    return;
  }
  p.setRenderHints(QPainter::SmoothPixmapTransform|QPainter::Antialiasing);
  const auto [box, travel, elevation] = export_photo_frame(from_, to_, t, effect_);
  p.setPen(Qt::NoPen);
  for(int ring=12;ring>0;--ring) {
    p.setPen(QPen(QColor(0,0,0,qRound((5+(12-ring)*2)*elevation)),1.5));  // color-literal-ok: Optical shadow cast by the lifted photograph.
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(box.adjusted(-ring,4-ring,ring,8+ring),ring,ring);
  }
  p.drawPixmap(box,picture_,interpolate(source_,picture_.rect(),travel));
  if(t<.16) p.fillRect(box,QColor(255,255,255,qRound(34*(1-t/.16))));  // color-literal-ok: White camera flash across the exported photograph.
}

namespace {
class ArchiveCompletionBurst final : public QWidget {
public:
  ArchiveCompletionBurst(QWidget* parent, QPoint center, std::function<void()> done)
      : QWidget(parent), animation_(this) {
    setObjectName(QStringLiteral("studioArchiveBurst"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    constexpr int edge = 280;
    setGeometry(center.x() - edge / 2, center.y() - edge / 2, edge, edge);
    animation_.setDuration(390);
    animation_.setStartValue(0.);
    animation_.setEndValue(1.);
    connect(&animation_, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
      progress_ = value.toReal();
      update();
    });
    connect(&animation_, &QVariantAnimation::finished, this, [this, done = std::move(done)] {
      hide();
      deleteLater();
      done();
    });
    show();
    raise();
    animation_.start();
  }

protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPointF center(width() / 2., height() / 2.);
    const qreal t = progress_;
    const qreal expansion = 1. - std::pow(1. - t, 3);
    auto accent = theme().accent;
    auto highlight = theme().canvas_hud_text;
    accent.setAlphaF(.52 * (1. - t) * (1. - t));
    highlight.setAlphaF(.88 * (1. - t));
    const qreal ring = 13. + 84. * expansion;
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(accent, 1.5));
    painter.drawEllipse(center, ring, ring);
    constexpr int count = 28;
    for (int i=0; i<count; ++i) {
      const qreal angle = i * 6.283185307179586 / count;
      const QPointF direction(std::cos(angle), std::sin(angle));
      const qreal reach = 42. + (i * 47 % 78);
      const qreal distance = 5. + reach * expansion;
      const auto point = center + distance * direction;
      painter.setPen(QPen(i % 3 == 0 ? highlight : accent, i % 2 == 0 ? 2.4 : 1.5,
                          Qt::SolidLine, Qt::RoundCap));
      painter.drawLine(point - (3. + i % 7) * (1. - t) * direction, point);
    }
  }

private:
  QVariantAnimation animation_;
  qreal progress_{};
};
}

void show_archive_completion_burst(QWidget* window, QPoint center, std::function<void()> done) {
  new ArchiveCompletionBurst(window, center, std::move(done));
}
}
