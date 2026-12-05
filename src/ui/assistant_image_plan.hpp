#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QPolygon>
#include <QSize>
#include <optional>

namespace patchy::ui {

struct AssistantImagePlan {
  enum class Operation { Edit, Remove, Create };
  Operation operation;
  QString prompt;
  QPolygon outline;

  static std::optional<AssistantImagePlan> parse(const QJsonObject& json, QSize canvas) {
    const auto kind = json["operation"].toString();
    const auto prompt = json["prompt"].toString().trimmed();
    if (canvas.isEmpty() || prompt.isEmpty() || prompt.size() > 4000) return std::nullopt;
    if (kind == "create") return AssistantImagePlan{Operation::Create, prompt, {}};
    if (kind != "edit" && kind != "remove") return std::nullopt;
    const auto vertices = json["outline"].toArray();
    if (vertices.size() < 3 || vertices.size() > 32) return std::nullopt;
    QPolygon outline;
    for (const auto& vertex : vertices) {
      const auto pair = vertex.toArray();
      if (pair.size() != 2 || !pair.at(0).isDouble() || !pair.at(1).isDouble()) return std::nullopt;
      const auto x = pair.at(0).toDouble(), y = pair.at(1).toDouble();
      if (x < 0 || x > 1000 || y < 0 || y > 1000) return std::nullopt;
      outline.append({qRound(x * canvas.width() / 1000.), qRound(y * canvas.height() / 1000.)});
    }
    const auto box = outline.boundingRect();
    if (box.width() <= 2 || box.height() <= 2) return std::nullopt;
    return AssistantImagePlan{kind == "remove" ? Operation::Remove : Operation::Edit, prompt, outline};
  }
};

}  // namespace patchy::ui
