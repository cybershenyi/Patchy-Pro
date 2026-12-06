#pragma once

#include "ui/theme_palette.hpp"
#include "ui/localization.hpp"
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <optional>
#include <algorithm>

namespace patchy::ui {

inline QString assistant_text(const char* chinese, const char* english) {
  return QString::fromUtf8(LocalizationManager::instance().current_language().startsWith("zh") ? chinese : english);
}

struct PhotoCritique {
  int score;
  QStringList sections;

  static std::optional<PhotoCritique> parse(const QJsonObject& response, bool praise = false) {
    const int score = response.value("score").toInt(-1);
    if (score < 1 || score > 10) return std::nullopt;
    QStringList sections;
    const std::pair<const char*, QString> fields[] = {
        {"impression", assistant_text("第一观感", "First impression")},
        {"strength", assistant_text("优点", "Strengths")},
        {"weakness", praise ? assistant_text("值得留意的细节", "Details worth noticing")
                            : assistant_text("短板", "What could improve")},
        {"advice", praise ? assistant_text("下次值得保留", "What to keep next time")
                          : assistant_text("下次怎么拍", "What to try next")}};
    for (const auto& [key, title] : fields) {
      const auto value = response.value(key).toString().trimmed();
      if (value.isEmpty()) return std::nullopt;
      sections << title + "\n" + value;
    }
    return PhotoCritique{score, sections};
  }
};

class PhotoScore final : public QWidget {
public:
  explicit PhotoScore(QWidget* parent) : QWidget(parent) {
    setObjectName("assistantPhotoScore");
    setFixedHeight(168);
    animation_.setDuration(680);
    animation_.setStartValue(0.);
    animation_.setEndValue(1.);
    animation_.setEasingCurve(QEasingCurve::OutCubic);
    connect(&animation_, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
      progress_ = value.toReal();
      update();
    });
  }

  void reveal(int score, QImage photo = {}) {
    photo_ = std::move(photo);
    animation_.stop();
    progress_ = 0;
    score_ = score;
    setAccessibleName(assistant_text("照片得分 %1 / 10", "Photo score %1 / 10").arg(score));
    show();
    animation_.start();
  }

protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto& t = theme();
    const QRectF outer = QRectF(rect()).adjusted(.5,.5,-.5,-.5);
    painter.setPen(t.field_border);
    painter.setBrush(t.panel_inset_bg);
    painter.drawRoundedRect(outer, 12, 12);

    const int badgeWidth = std::min(168,std::max(126,width()/3));
    const QRect photoArea(12,12,width()-badgeWidth-24,height()-24);
    if (!photo_.isNull() && !photoArea.isEmpty()) {
      QRect target(QPoint(), photo_.size().scaled(photoArea.size(), Qt::KeepAspectRatio));
      target.moveCenter(photoArea.center());
      QPainterPath clip;
      clip.addRoundedRect(target, 7, 7);
      painter.save();
      painter.setClipPath(clip);
      painter.setRenderHint(QPainter::SmoothPixmapTransform);
      painter.setOpacity(.35 + .65 * progress_);
      painter.drawImage(target, photo_);
      painter.restore();
    }

    const QPointF center(photo_.isNull() ? width()/2. : width()-badgeWidth/2. - 8,
                         height()/2. - 7);
    const qreal diameter = std::min(96.0, height() - 43.0);
    const QRectF ring(center.x()-diameter/2,center.y()-diameter/2,diameter,diameter);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(t.field_border,5,Qt::SolidLine,Qt::RoundCap));
    painter.drawEllipse(ring);
    const qreal value = score_ * progress_;
    painter.setPen(QPen(t.accent,5,Qt::SolidLine,Qt::RoundCap));
    if (value > 0)
      painter.drawArc(ring,90*16,-qRound(36*value*16));
    QFont digits=font();
    digits.setPixelSize(36);
    digits.setWeight(QFont::DemiBold);
    painter.setFont(digits);
    painter.setPen(t.text_primary);
    painter.drawText(QRectF(ring.left(),center.y()-27,ring.width(),40),
                     Qt::AlignCenter,QString::number(qRound(value)));
    QFont caption=font();
    caption.setPixelSize(12);
    painter.setFont(caption);
    painter.setPen(t.text_secondary);
    painter.drawText(QRectF(ring.left(),center.y()+12,ring.width(),16),
                     Qt::AlignCenter,QStringLiteral("/ 10"));
    painter.drawText(QRectF(center.x()-60,ring.bottom()+8,120,18),
                     Qt::AlignCenter,assistant_text("照片评分", "Photo score"));
  }

private:
  QImage photo_;
  int score_{};
  qreal progress_{};
  QVariantAnimation animation_;
};

}  // namespace patchy::ui
