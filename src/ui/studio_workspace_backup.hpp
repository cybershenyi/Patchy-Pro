#pragma once

#include <QCborMap>
#include <QColor>
#include <QSet>
#include <QVariant>

namespace patchy::ui {

inline bool workspace_backup_key(const QString& key) {
  static const QSet<QString> fields{
      "hotkeySets/active", "hotkeySets/toolModifiers", "window/panelLayoutVersion",
      "window/hiddenPanels", "window/collapsedPanels", "window/frontPanel", "window/frontPanels",
      "window/panelOrder", "window/panelGroups", "window/panelSplitterState", "window/showPanelTitles",
      "window/panelColumnWidth", "customActions/library", "customActions/colors", "customActions/groups", "studio/dockLayout5"};
  return fields.contains(key) || key.startsWith("hotkeys/") || key.startsWith("hotkeySets/user/") ||
         key.startsWith("studio/fold5/");
}

// CBOR carries binary text templates and export presets without converting them to text.
// Recorded color fields are read through QVariant::value<QColor>(), which accepts HexArgb.
inline QVariant workspace_portable_value(const QVariant& value) {
  if (value.metaType().id() == QMetaType::QColor)
    return value.value<QColor>().name(QColor::HexArgb);
  if (value.metaType().id() == QMetaType::QVariantMap) {
    auto map = value.toMap();
    for (auto& item : map) item = workspace_portable_value(item);
    return map;
  }
  if (value.metaType().id() == QMetaType::QVariantList) {
    auto list = value.toList();
    for (auto& item : list) item = workspace_portable_value(item);
    return list;
  }
  return value;
}

inline QByteArray encode_workspace_backup(const QVariantMap& settings) {
  return QCborValue::fromVariant(QVariantMap{
      {"format", "patchy.workspace"}, {"version", 1}, {"settings", workspace_portable_value(settings)}}).toCbor();
}

inline bool decode_workspace_backup(const QByteArray& bytes, QVariantMap& result) {
  QCborParserError error;
  const auto map = QCborValue::fromCbor(bytes, &error).toMap();
  if (error.error != QCborError::NoError || map.value(QStringLiteral("format")).toString() != "patchy.workspace" ||
      map.value(QStringLiteral("version")).toInteger() != 1) return false;
  const auto settings = map.value(QStringLiteral("settings")).toMap().toVariantMap();
  for (auto it = settings.cbegin(); it != settings.cend(); ++it)
    if (!workspace_backup_key(it.key())) return false;
  if (settings.value("studio/dockLayout5").toByteArray().isEmpty() ||
      settings.value("customActions/library").metaType().id() != QMetaType::QVariantMap ||
      settings.value("customActions/colors").metaType().id() != QMetaType::QVariantMap) return false;
  const auto actions = settings.value("customActions/library").toMap();
  for (auto it = actions.cbegin(); it != actions.cend(); ++it) {
    if (it.key().trimmed().isEmpty() || it.value().metaType().id() != QMetaType::QVariantList) return false;
    for (const auto& step : it.value().toList())
      if (step.toMap().value("kind").toString().isEmpty()) return false;
  }
  result = settings;
  return true;
}

}  // namespace patchy::ui
