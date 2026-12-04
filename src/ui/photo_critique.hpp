#pragma once

#include "ui/theme_palette.hpp"
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <optional>
#include <algorithm>

namespace patchy::ui {

struct PhotoCritique {
  int score;
  QStringList sections;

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
    return PhotoCritique{score, sections};
  }
};

class PhotoScore final : public QWidget {
public:
  explicit PhotoScore(QWidget* parent) : QWidget(parent) {
    setFixedHeight(194);
    animation_.setDuration(900);
    animation_.setStartValue(0.);
    animation_.setEndValue(1.);
    animation_.setEasingCurve(QEasingCurve::OutCubic);
    connect(&animation_, &QVariantAnimation::valueChanged, this, [this] { update(); });
  }

  void reveal(int score, QImage photo = {}) {
    photo_ = std::move(photo);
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
    painter.fillRect(rect(), theme().field_bg_large);
    const QRect photoArea(0, 0, width() * 59 / 100, height());
    if (!photo_.isNull()) {
      QRect target(QPoint(), photo_.size().scaled(photoArea.size(), Qt::KeepAspectRatio));
      target.moveCenter(photoArea.center());
      QPainterPath clip;
      clip.addRoundedRect(target, 9, 9);
      painter.save();
      painter.setClipPath(clip);
      painter.setRenderHint(QPainter::SmoothPixmapTransform);
      painter.drawImage(target, photo_);
      painter.restore();
    }
    const int left = photoArea.right() + 17;
    const int span = width() - left - 5;
    const qreal value = score_ * animation_.currentValue().toReal();
    QFont numeral = font();
    numeral.setPixelSize(66);
    numeral.setBold(true);
    painter.setFont(numeral);
    painter.setPen(theme().icon_success);
    const QString digits = QString::number(qRound(value));
    const int baseline = height()/2 + 12;
    painter.drawText(left, baseline, digits);
    const int afterScore = left + painter.fontMetrics().horizontalAdvance(digits) + 8;
    QFont denominator = font();
    denominator.setPixelSize(28);
    painter.setFont(denominator);
    painter.setPen(theme().text_primary);
    painter.drawText(afterScore, baseline, QStringLiteral("/ 10"));
    painter.setPen(Qt::NoPen);
    for (int i = 0; i < 10; ++i) {
      QRectF tick(left + i * span/10., baseline + 18, span/10. - 2, 9);
      painter.setBrush(theme().option_separator);
      painter.drawRoundedRect(tick, 3, 3);
      tick.setWidth(tick.width() * std::clamp(value - i, 0., 1.));
      painter.setBrush(theme().icon_success);
      painter.drawRoundedRect(tick, 3, 3);
    }
  }

private:
  QImage photo_;
  int score_{};
  QVariantAnimation animation_;
};

}  // namespace patchy::ui
