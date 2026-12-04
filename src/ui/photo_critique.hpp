#pragma once

#include "ui/theme_palette.hpp"
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <optional>
#include <algorithm>

namespace patchy::ui {

struct PhotoCritique {
  int score;
  QString notes;

  static std::optional<PhotoCritique> parse(const QJsonObject& response) {
    const int score = response.value("score").toInt(-1);
    if (score < 1 || score > 10) return std::nullopt;
    QStringList sections;
    const std::pair<const char*, QString> fields[] = {
        {"impression", "第一观感"}, {"strength", "优点"}, {"weakness", "短板"}, {"advice", "下次怎么拍"}};
    for (const auto& [key, title] : fields) {
      const auto value = response.value(key).toString().trimmed();
      if (value.isEmpty()) return std::nullopt;
      sections << title + "\n" + value;
    }
    return PhotoCritique{score, sections.join("\n\n")};
  }
};

class PhotoScore final : public QWidget {
public:
  explicit PhotoScore(QWidget* parent) : QWidget(parent) {
    setFixedHeight(76);
    animation_.setDuration(900);
    animation_.setStartValue(0.);
    animation_.setEndValue(1.);
    animation_.setEasingCurve(QEasingCurve::OutCubic);
    connect(&animation_, &QVariantAnimation::valueChanged, this, [this] { update(); });
  }

  void reveal(int score) {
    animation_.stop();
    score_ = score;
    setAccessibleName(QStringLiteral("照片得分 %1 / 10").arg(score));
    show();
    animation_.start();
  }

protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF card = QRectF(rect()).adjusted(1, 1, -1, -1);
    const qreal progress = animation_.currentValue().toReal();
    const bool dark = theme().window_bg.lightness() < 145;
    const QColor ink = dark ? QColor("#f3faf8") : QColor("#123630");
    const QColor muted = dark ? QColor("#bad0c8") : QColor("#425e55");
    const QColor accent = dark ? QColor("#72e4bd") : QColor("#007a59");
    painter.setPen(Qt::NoPen);
    painter.setBrush(dark ? QColor("#233630") : QColor("#edf7f2"));
    painter.drawRoundedRect(card, 10, 10);
    auto number = font();
    number.setPixelSize(38);
    number.setBold(true);
    painter.setFont(number);
    painter.setPen(ink);
    painter.drawText(QRect(12,4,64,height()-8),Qt::AlignCenter,QString::number(qRound(score_*progress)));
    painter.setFont(font());
    painter.setPen(muted);
    painter.drawText(QRect(80,10,width()-100,24),Qt::AlignLeft|Qt::AlignVCenter,QStringLiteral("照片评分   /   10"));
    const qreal segment = (width()-98.)/10.;
    for(int i=0;i<10;++i){
      const QRectF tick(80+i*segment,43,segment-3,8);
      painter.setPen(Qt::NoPen);
      painter.setBrush(dark ? QColor("#456057") : QColor("#c5d9d1"));
      painter.drawRoundedRect(tick,3,3);
      const qreal filled = std::clamp(score_*progress-i,0.,1.);
      if(filled>0){painter.setBrush(accent);painter.drawRoundedRect(QRectF(tick.x(),tick.y(),tick.width()*filled,tick.height()),3,3);}
    }
  }

private:
  int score_{};
  QVariantAnimation animation_;
};

}  // namespace patchy::ui
