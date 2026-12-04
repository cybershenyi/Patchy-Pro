#pragma once
#include <QImage>
#include <QJsonArray>
#include <functional>
class QWidget;
class QAction;
namespace patchy::ui {
struct AssistantCanvas {
  std::function<QJsonArray()> fields;
  std::function<QImage()> image;
  std::function<qint64()> revision;
  std::function<QString(const QJsonArray&)> apply;
  std::function<void()> undo;
  std::function<void(const QJsonArray&)> mark;
};
QAction* ai_settings_changed();
QWidget* make_ai_settings_page(QWidget* parent);
void install_canvas_assistant(QWidget* canvas, AssistantCanvas access);
}
