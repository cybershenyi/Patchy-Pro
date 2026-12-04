#pragma once
#include "ui/canvas_widget.hpp"
#include "ui/theme_palette.hpp"
#include <QPainter>
#include <QPainterPath>
namespace patchy::ui {
// Downsample the existing canvas composite underneath the control.
inline void paint_mist_surface(QWidget& surface, CanvasWidget* canvas, QPoint origin, bool contextBar=false) {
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
          // Average a neighborhood in screen space before enlarging the frosted sample.
          const QPointF center = QPointF(origin) + QPointF((x+.5)*surface.width()/mist.width(),
                                                           (y+.5)*surface.height()/mist.height());
          int r=0,g=0,b=0,alpha=0;
          for(int dy : {-6,0,6}) for(int dx : {-6,0,6}) {
            const QPoint at=map.map(center+QPointF(dx,dy)).toPoint();
            if(!composite.rect().contains(at)) continue;
            const QColor pixel=composite.pixelColor(at);
            r+=pixel.red()*pixel.alpha();
            g+=pixel.green()*pixel.alpha();
            b+=pixel.blue()*pixel.alpha();
            alpha+=pixel.alpha();
          }
          mist.setPixelColor(x,y,alpha ? QColor(r/alpha,g/alpha,b/alpha,alpha/9) : QColor(Qt::transparent));
        }
        paint.drawImage(surface.rect(),mist);
      }
    }
    QColor tint=active_color_scheme()==ColorScheme::Dark?theme().window_bg.darker(180):theme().field_bg.lighter(128);
    tint.setAlpha(active_color_scheme()==ColorScheme::Dark ? 150 : 164);
    if(contextBar && active_color_scheme()==ColorScheme::Dark) {
      tint=theme().toolbar_bg;
      tint.setAlpha(237);
    }
    QLinearGradient glaze(0,0,0,bounds.height());
    QColor highlight=tint.lighter(118);
    highlight.setAlpha(tint.alpha());
    glaze.setColorAt(0,highlight);
    glaze.setColorAt(1,tint);
    paint.fillPath(mask,glaze);
    QColor edge=theme().text_primary;edge.setAlpha(40);
    paint.setPen(edge);paint.drawPath(mask);
}
}
