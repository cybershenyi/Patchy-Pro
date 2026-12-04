#pragma once
#include "ui/canvas_widget.hpp"
#include "ui/theme_palette.hpp"
#include <QPainter>
#include <QPainterPath>
namespace patchy::ui {
// Downsample the existing canvas composite underneath the control.
inline void paint_mist_surface(QWidget& surface, CanvasWidget* canvas, QPoint origin) {
    QPainter paint(&surface);
    paint.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QRectF bounds = QRectF(surface.rect()).adjusted(.5,.5,-.5,-.5);
    const qreal radius = std::min(17., bounds.height()/2);
    QPainterPath mask;
    mask.addRoundedRect(bounds,radius,radius);
    paint.setClipPath(mask);
    if (canvas && canvas->rect().intersects(QRect(origin,surface.size()))) {
      const auto composite = canvas->current_composite();
      if (!composite.isNull()) {
        const auto map = canvas->view_transform().to_document();
        QImage mist(std::max(2,surface.width()/10),std::max(2,surface.height()/10),QImage::Format_ARGB32_Premultiplied);
        for(int y=0;y<mist.height();++y) for(int x=0;x<mist.width();++x) {
          const auto pixel=map.map(QPointF(origin)+QPointF((x+.5)*surface.width()/mist.width(),(y+.5)*surface.height()/mist.height())).toPoint();
          mist.setPixelColor(x,y,composite.rect().contains(pixel)?composite.pixelColor(pixel):QColor(Qt::transparent));
        }
        paint.drawImage(surface.rect(),mist);
      }
    }
    QColor tint=active_color_scheme()==ColorScheme::Dark?theme().window_bg.darker(180):theme().field_bg.lighter(128);
    tint.setAlpha(218);
    paint.fillPath(mask,tint);
    QColor edge=theme().text_primary;edge.setAlpha(40);
    paint.setPen(edge);paint.drawPath(mask);
}
}
