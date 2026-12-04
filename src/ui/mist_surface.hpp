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
    bool sampled = false;
    if (canvas && canvas->view_content_rect().intersects(QRectF(origin,surface.size()))) {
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
        sampled = true;
      }
    }
    const auto& colors = theme();
    const bool dark = active_color_scheme() == ColorScheme::Dark;
    QColor tint = dark ? colors.toolbar_bg.darker(contextBar ? 155 : 170)
                       : colors.field_bg.lighter(124);
    QColor highlight = tint.lighter(dark ? 155 : 108);
    QColor base = tint.darker(dark ? 122 : 102);
    highlight.setAlpha(sampled ? 166 : 216);
    tint.setAlpha(sampled ? (dark ? 167 : 155) : 220);
    base.setAlpha(sampled ? 195 : 232);
    QLinearGradient glaze(bounds.topLeft(), bounds.bottomLeft());
    glaze.setColorAt(0, highlight);
    glaze.setColorAt(.34, tint);
    glaze.setColorAt(1, base);
    paint.fillPath(mask, glaze);

    QColor edge = colors.text_primary;
    edge.setAlpha(dark ? 60 : 44);
    paint.setPen(edge);
    paint.drawPath(mask);

    const QRectF inner = bounds.adjusted(1,1,-1,-1);
    QPainterPath bevel;
    bevel.addRoundedRect(inner, std::max(0.,radius-1), std::max(0.,radius-1));
    QColor sheen = colors.field_bg;
    sheen.setAlpha(dark ? 136 : 224);
    QColor clear = sheen;
    clear.setAlpha(0);
    QLinearGradient rim(bounds.topLeft(), bounds.bottomLeft());
    rim.setColorAt(0, sheen);
    rim.setColorAt(.46, clear);
    rim.setColorAt(.92, clear);
    sheen.setAlpha(dark ? 47 : 112);
    rim.setColorAt(1, sheen);
    paint.setPen(QPen(rim,1));
    paint.drawPath(bevel);
}
}
