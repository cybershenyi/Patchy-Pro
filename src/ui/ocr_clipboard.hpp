#pragma once
#include <QImage>
#include <QStringList>
class QWidget;
namespace patchy::ui {
void show_ocr_clipboard(QWidget *parent, QImage image, const QString &title);
#ifdef Q_OS_MACOS
QStringList mac_ocr_lines(const QImage &image, QString *error);
QStringList mac_word_tokens(const QString &text);
#endif
} // namespace patchy::ui
