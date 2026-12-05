#pragma once
#include "ui/assistant_image_plan.hpp"
#include <QImage>
#include <QRegion>
#include <QJsonArray>
#include <QJsonObject>
#include <functional>
class QWidget;
class QAction;
class QFrame;
namespace patchy::ui {
struct AssistantLayerPreview {
  QJsonObject details;
  QImage image;
};
struct AssistantCanvas {
  std::function<QJsonArray()> fields;
  std::function<QImage()> image;
  std::function<qint64()> revision;
  std::function<QString(const QJsonArray&)> apply;
  std::function<void()> undo;
  std::function<void(const QJsonArray&)> mark;
  std::function<QList<AssistantLayerPreview>(bool)> layers;
  std::function<int(const QJsonArray&)> rename;
  std::function<QJsonObject()> milestoneContext;
  std::function<QImage()> milestoneImage;
  std::function<bool(const QJsonObject&)> importOrder;
  std::function<bool(const AssistantImagePlan&, const QList<QImage>&, bool)> stageImage;
  std::function<QRegion()> photoRegion;
  std::function<QImage(const QRegion&)> photoSelection;
};
QAction* ai_settings_changed();
QWidget* make_ai_settings_page(QWidget* parent);
void install_canvas_assistant(QWidget* canvas, AssistantCanvas access);
QFrame* create_assistant_milestone_notice(QWidget* parent, const QString& text, const QString& receipt, const QString& model = {});
}
