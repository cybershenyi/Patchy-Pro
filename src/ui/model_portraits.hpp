#pragma once

#include "ui/theme_palette.hpp"
#include <QIcon>
#include <QCoreApplication>
#include <QDir>
#include <QPainter>
#include <QPainterPath>

namespace patchy::ui {

struct ModelBrand {
  const char* id;
  QRgb accent;
};

inline ModelBrand model_brand(const QString& identity) {
  static const struct {
    const char* marker;
    ModelBrand brand;
  } aliases[] = {
    {"deepseek", {"deepseek", 0xFF558EDE}}, {"gpt", {"openai", 0xFF559D84}},
    {"openai", {"openai", 0xFF559D84}}, {"qwen", {"qwen", 0xFF8583DF}},
    {"千问", {"qwen", 0xFF8583DF}}, {"seed", {"seed", 0xFF728BE8}},
    {"豆包", {"seed", 0xFF728BE8}}, {"火山方舟", {"seed", 0xFF728BE8}},
    {"hunyuan", {"hunyuan", 0xFF778ED2}}, {"混元", {"hunyuan", 0xFF778ED2}},
    {"gemini", {"gemini", 0xFF9471CF}}, {"claude", {"claude", 0xFFC67F55}},
    {"anthropic", {"claude", 0xFFC67F55}}, {"glm", {"glm", 0xFF8A95A8}},
    {"grok", {"grok", 0xFFBA806D}}, {"kimi", {"kimi", 0xFF9485C6}},
    {"minimax", {"minimax", 0xFFBF78A1}}, {"flux", {"flux", 0xFF62A6BB}},
    {"black-forest-labs", {"flux", 0xFF62A6BB}}
  };
  for (const auto& [marker, brand] : aliases)
    if (identity.contains(QString::fromUtf8(marker), Qt::CaseInsensitive)) return brand;
  return {nullptr, 0};
}

inline QColor model_brand_accent(const QString& provider, const QString& model) {
  if (const auto brand = model_brand(model); brand.id) return QColor::fromRgb(brand.accent);
  if (const auto brand = model_brand(provider); brand.id) return QColor::fromRgb(brand.accent);
  const auto hue = int(qHash(provider.toCaseFolded().trimmed(), 0) % 360);
  return QColor::fromHsl(hue, 135, 151);
}

inline QIcon model_portrait(const QString& identity) {
  const auto brand = model_brand(identity);
  QPixmap source;
  if (brand.id) {
    const QDir application(QCoreApplication::applicationDirPath());
    const auto file = QStringLiteral("Model Portraits/%1.png").arg(QString::fromLatin1(brand.id));
    for (const auto& relative : {QStringLiteral("../Resources/"), QString(),
                                 QStringLiteral("../../../"), QStringLiteral("../share/patchy/")}) {
      const auto path = application.filePath(relative + file);
      if (QFile::exists(path) && source.load(path)) break;
    }
  }
  QPixmap result(96, 96);
  result.fill(Qt::transparent);
  QPainter painter(&result);
  painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  QPainterPath clip;
  clip.addEllipse(QRectF(1,1,94,94));
  painter.setClipPath(clip);
  if (!source.isNull()) {
    painter.drawPixmap(result.rect(), source);
  } else if (brand.id) {
    // An original illustrated mascot for models without a local portrait.
    const auto accent = QColor::fromRgb(brand.accent);
    painter.fillRect(result.rect(), accent.darker(220));
    painter.setPen(QPen(accent.lighter(170), 4, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(48,30), QPointF(55,19));
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent.lighter(172));
    painter.drawEllipse(QPointF(56,17), 5, 5);
    painter.setBrush(accent);
    painter.drawRoundedRect(QRectF(16,33,64,47), 19, 19);
    painter.setBrush(accent.lighter(182));
    painter.drawRoundedRect(QRectF(22,38,52,30), 14, 14);
    painter.setBrush(accent.darker(240));
    painter.drawEllipse(QPointF(37,52), 3.5, 5);
    painter.drawEllipse(QPointF(59,52), 3.5, 5);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(accent.darker(240), 2.5, Qt::SolidLine, Qt::RoundCap));
    painter.drawArc(QRectF(43,53,10,9), 210 * 16, 120 * 16);
  } else {
    painter.fillRect(result.rect(),theme().tab_selected_bg);
    painter.setPen(theme().text_primary);
    auto font = painter.font();
    font.setPixelSize(37);
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(result.rect(),Qt::AlignCenter,identity.trimmed().left(1).toUpper());
  }
  painter.end();
  return QIcon(result);
}

} // namespace patchy::ui
