#pragma once

#include "ui/theme_palette.hpp"
#include <QIcon>
#include <QCoreApplication>
#include <QDir>
#include <QPainter>
#include <QPainterPath>

namespace patchy::ui {
inline QIcon model_portrait(const QString& identity) {
  const auto text = identity.toLower();
  QString name;
  for (const auto& [marker, portrait] : {std::pair{"deepseek","deepseek"}, {"gpt","openai"},
       {"openai","openai"}, {"qwen","qwen"}, {"千问","qwen"}, {"seed","seed"}, {"豆包","seed"},
       {"hunyuan","hunyuan"}, {"混元","hunyuan"}, {"gemini","gemini"}, {"claude","claude"},
       {"glm","glm"}, {"grok","grok"}, {"kimi","kimi"}, {"minimax","minimax"}}) {
    if (text.contains(QString::fromUtf8(marker))) {
      name = QString::fromLatin1(portrait);
      break;
    }
  }
  QDir folder(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
  if (folder.dirName() == QStringLiteral("MacOS")) folder.cd(QStringLiteral("../../.."));
#endif
  const QPixmap source(name.isEmpty() ? QString{} : folder.filePath(QStringLiteral("Model Portraits/%1.png").arg(name)));
  QPixmap result(96, 96);
  result.fill(Qt::transparent);
  QPainter painter(&result);
  painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  QPainterPath clip;
  clip.addEllipse(QRectF(1,1,94,94));
  painter.setClipPath(clip);
  if (source.isNull()) {
    painter.fillRect(result.rect(),theme().tab_selected_bg);
    painter.setPen(theme().text_primary);
    auto font = painter.font();
    font.setPixelSize(37);
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(result.rect(),Qt::AlignCenter,identity.trimmed().left(1).toUpper());
  } else {
    painter.drawPixmap(result.rect(), source);
  }
  painter.end();
  return QIcon(result);
}
}
