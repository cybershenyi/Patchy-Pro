#pragma once
#include <QImage>
#include <QStringList>
#include <functional>
namespace patchy { class Document; }
class QWidget;
class QMainWindow;
class QDockWidget;
namespace patchy::ui {
QDockWidget* create_big_bang_dock(QMainWindow* window);
void bind_big_bang_document(QMainWindow* window, QWidget* owner, const QString& title);
void show_ocr_clipboard(QMainWindow* parent, QImage image, const QString& title, QWidget* document_owner = nullptr);
void warm_big_bang_document(QMainWindow* window, QWidget* owner, const Document& document, qint64 revision);
void show_big_bang_document(QMainWindow* window, QWidget* owner, const QString& title,
                            const Document& document, qint64 revision, std::function<void(QWidget*)> retry);
void retry_big_bang_document(QMainWindow* window, QWidget* owner, const Document& document, qint64 revision);
#ifdef Q_OS_MACOS
QStringList mac_ocr_lines(const QImage &image, QString *error);
QStringList mac_word_tokens(const QString &text);
#endif
} // namespace patchy::ui
