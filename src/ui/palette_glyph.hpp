#pragma once
#include <QApplication>
#include <QIconEngine>
#include <QPainter>
namespace patchy::ui {
class PaletteGlyph final : public QIconEngine {
public:
  explicit PaletteGlyph(QIcon source):source_(std::move(source)) {}
  QIconEngine* clone() const override {return new PaletteGlyph(source_);}
  void paint(QPainter* p,const QRect& rect,QIcon::Mode mode,QIcon::State state) override {
    auto pm=source_.pixmap(rect.size(),p->device()->devicePixelRatioF());
    QPainter tint(&pm);tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    tint.fillRect(pm.rect(),QApplication::palette().color(mode==QIcon::Disabled ? QPalette::Disabled : QPalette::Active,
                                                         state==QIcon::On ? QPalette::HighlightedText : QPalette::ButtonText));
    tint.end();p->drawPixmap(rect,pm);
  }
private: QIcon source_;
};
}
