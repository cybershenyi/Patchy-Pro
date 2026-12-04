#pragma once

#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <optional>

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
    setMinimumHeight(124);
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
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette().brush(QPalette::AlternateBase));
    painter.drawRoundedRect(card, 12, 12);
    painter.translate(width() / 2., height() / 2. + (1. - progress) * 10.);
    const QRectF ring(-47, -47, 94, 94);
    painter.setPen(QPen(palette().color(QPalette::Mid), 3));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(ring);
    painter.setPen(QPen(palette().color(QPalette::Highlight), 5, Qt::SolidLine, Qt::RoundCap));
    painter.drawArc(ring, 90 * 16, -qRound(360 * 16 * progress * score_ / 10.));
    painter.setOpacity(progress);
    painter.setPen(palette().color(QPalette::Text));
    auto number = font();
    number.setPixelSize(37);
    number.setBold(true);
    painter.setFont(number);
    painter.drawText(QRectF(-43, -32, 86, 53), Qt::AlignCenter, QString::number(score_));
    painter.setFont(font());
    painter.drawText(QRectF(-43, 15, 86, 21), Qt::AlignCenter, QStringLiteral("满分 10"));
  }

private:
  int score_{};
  QVariantAnimation animation_;
};

}  // namespace patchy::ui
