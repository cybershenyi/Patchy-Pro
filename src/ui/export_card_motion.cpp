#include "ui/export_card_motion.hpp"
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace patchy::ui {
namespace {
QRectF interpolate(QRectF a, QRectF b, qreal t) {
  return QRectF(a.topLeft()*(1-t)+b.topLeft()*t, a.size()*(1-t)+b.size()*t);
}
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
    constexpr int cell=4;
    for (int y=0;y<picture_.height();y+=cell) for(int x=0;x<picture_.width();x+=cell) {
      const auto tile=QRect(x,y,cell,cell).intersected(picture_.rect());
      grains_.push_back({tile,{(sample()-.38)*70,-12-sample()*66},
          .14*x/std::max(1,picture_.width())+.24*sample()});
    }
  }
  clock_.setStartValue(0.);
  clock_.setEndValue(1.);
  clock_.setDuration(dust ? 560 : 780);
  connect(&clock_,&QVariantAnimation::valueChanged,this,[this]{update();});
  connect(&clock_,&QVariantAnimation::finished,this,[this,done=std::move(done)]{
    hide(); deleteLater(); if(done) done();
  });
  show(); raise(); clock_.start();
}
void ExportCardMotion::paintEvent(QPaintEvent*) {
  QPainter p(this);
  const qreal t=clock_.currentValue().toReal();
  if (dust_) {
    for (const auto& g : grains_) {
      const qreal age=std::clamp((t-g.delay)/(1.-g.delay),0.,1.);
      const auto d=from_.topLeft()+g.patch.center()+g.travel*(age*age);
      const QSizeF size=g.patch.size()*(1.-age*.9);
      p.setOpacity(1.-age);
      p.drawPixmap(QRectF(d-QPointF(size.width()/2,size.height()/2),size),picture_,g.patch);
    }
    return;
  }
  p.setRenderHints(QPainter::SmoothPixmapTransform|QPainter::Antialiasing);
  const auto lifted=from_.adjusted(-from_.width()*.025,-from_.height()*.025,from_.width()*.025,from_.height()*.025);
  const auto travel=QEasingCurve(QEasingCurve::InOutCubic).valueForProgress(std::clamp((t-.23)/.77,0.,1.));
  auto box=t<.23 ? interpolate(from_,lifted,QEasingCurve(QEasingCurve::OutCubic).valueForProgress(t/.23))
                 : interpolate(lifted,to_,travel);
  box.translate(0,-std::sin(travel*3.14159265)*std::min(36.,from_.height()*.1));
  p.setPen(Qt::NoPen);
  for(int ring=12;ring>0;--ring) {
    p.setBrush(QColor(0,0,0,6));
    p.drawRoundedRect(box.adjusted(-ring,4-ring,ring,8+ring),ring,ring);
  }
  p.drawPixmap(box,picture_,interpolate(source_,picture_.rect(),travel));
  if(t<.16) p.fillRect(box,QColor(255,255,255,qRound(34*(1-t/.16))));
}
}
