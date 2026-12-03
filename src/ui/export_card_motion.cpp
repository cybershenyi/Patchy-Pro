#include "ui/export_card_motion.hpp"
#include <QPainter>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace patchy::ui {
namespace {
QRectF interpolate(QRectF a, QRectF b, qreal t) {
  return QRectF(a.topLeft()*(1-t)+b.topLeft()*t, a.size()*(1-t)+b.size()*t);
}
}
ExportPhotoFrame export_photo_frame(QRectF from, QRectF to, qreal progress) {
  // Lift on the canvas, hold the shadow briefly, then travel directly to the card.
  const auto elevation = QEasingCurve(QEasingCurve::OutCubic).valueForProgress(
      std::clamp(progress / .24, 0., 1.));
  const auto travel = QEasingCurve(QEasingCurve::InOutCubic).valueForProgress(
      std::clamp((progress - .32) / .68, 0., 1.));
  auto raised = from.adjusted(-from.width()*.025, -from.height()*.025,
                               from.width()*.025,  from.height()*.025);
  raised.translate(0, -std::min(8., from.height()*.02));
  return {interpolate(interpolate(from, raised, elevation), to, travel), travel, elevation};
}
ExportCardMotion::ExportCardMotion(QWidget* window, QPixmap picture, QRectF from, QRectF to,
                                   QRectF source, bool dust, std::function<void()> done)
    : QWidget(window), picture_(std::move(picture)), from_(from), to_(to), source_(source), dust_(dust) {
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setObjectName(dust ? "quickExportDust" : "quickExportLift");
  setStyleSheet(QStringLiteral("QWidget#quickExportLift,QWidget#quickExportDust {background:transparent;border:0;}"));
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
  clock_.setDuration(dust ? 560 : 900);
  auto finish=[this,done=std::move(done)]{
    hide(); deleteLater(); if(done) done();
  };
#ifdef Q_OS_MACOS
  if (!dust && animate_export_photo(this, picture_, from_, to_, source_, clock_.duration())) {
    setProperty("nativeExportLift",true);
    QTimer::singleShot(clock_.duration(), Qt::PreciseTimer, this, finish);
    return;
  }
#endif
  show(); raise();
#ifdef Q_OS_MACOS
  if (follow_export_display(this,[this,finish,start=-1.](double now) mutable {
    if (start<0.) start=now;
    progress_=std::min(1.,1000.*(now-start)/clock_.duration());
    if (progress_>=1.) {finish();return false;}
    update();
    return true;
  })) return;
#endif
  connect(&clock_,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){progress_=value.toReal();update();});
  connect(&clock_,&QVariantAnimation::finished,this,finish);
  clock_.start();
}
void ExportCardMotion::paintEvent(QPaintEvent*) {
  QPainter p(this);
  const qreal t=progress_;
  if (dust_) {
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
  const auto [box, travel, elevation] = export_photo_frame(from_, to_, t);
  p.setPen(Qt::NoPen);
  for(int ring=12;ring>0;--ring) {
    p.setPen(QPen(QColor(0,0,0,qRound((5+(12-ring)*2)*elevation)),1.5));  // color-literal-ok: Optical shadow cast by the lifted photograph.
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(box.adjusted(-ring,4-ring,ring,8+ring),ring,ring);
  }
  p.drawPixmap(box,picture_,interpolate(source_,picture_.rect(),travel));
  if(t<.16) p.fillRect(box,QColor(255,255,255,qRound(34*(1-t/.16))));  // color-literal-ok: White camera flash across the exported photograph.
}
}
