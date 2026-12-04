#pragma once
#include <QImage>
#include <QJsonArray>
#include <functional>
class QWidget;
namespace patchy::ui {
struct AssistantCanvas {
  std::function<QJsonArray()> fields;
  std::function<QImage()> image;
  std::function<qint64()> revision;
  std::function<QString(const QJsonArray&)> apply;
  std::function<void()> undo;
  std::function<void(const QJsonArray&)> mark;
};
void install_canvas_assistant(QWidget* canvas, AssistantCanvas access);
}
