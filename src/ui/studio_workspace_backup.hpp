#pragma once

#include <QCborMap>
#include <QColor>
#include <QSet>
#include "ui/app_settings.hpp"
#include <QVariant>

namespace patchy::ui {

inline bool workspace_backup_key(const QString& key) {
  static const QSet<QString> fields{
      "hotkeySets/active", "hotkeySets/toolModifiers", "window/panelLayoutVersion",
      "window/hiddenPanels", "window/collapsedPanels", "window/frontPanel", "window/frontPanels",
      "window/panelOrder", "window/panelGroups", "window/panelSplitterState", "window/showPanelTitles",
      "window/panelColumnWidth", "customActions/library", "customActions/colors", "customActions/groups", "studio/dockLayout5", "studio/dockTabOrder"};
  return fields.contains(key) || key.startsWith("hotkeys/") || key.startsWith("hotkeySets/user/") ||
         key.startsWith("studio/fold5/") || key.startsWith("studio/workspaces/");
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

enum class BackupCategory { Shortcuts, Workspace, Actions, Preferences, Excluded };

inline BackupCategory backup_category(const QString& key) {
  if (key.startsWith("hotkeys/") || key.startsWith("hotkeySets/") ||
      key == "studio/qiuKeysInitialized" || key == "studio/exportKeysAssigned") return BackupCategory::Shortcuts;
  if (key.startsWith("customActions/")) return BackupCategory::Actions;
  if (workspace_backup_key(key) || key == "studio/oneStepOpen") return BackupCategory::Workspace;
  // Portable preferences only. Account credentials and device-specific file locations
  // are deliberately outside this list.
  for (const auto* prefix : {"tools/", "view/", "input/", "imports/", "newDocument/", "saveOptions/",
                             "exportForWeb/", "color/", "layersPanel/", "layerStyle/", "snap/", "snapping/",
                             "guideLayout/", "cropPresets/", "imageTrace/", "tightCrop/", "exportProof/"})
    if (key.startsWith(QLatin1String(prefix))) return BackupCategory::Preferences;
  static const QSet<QString> portable{
      "studio/typePoints", "studio/cropFill", "studio/archiveDaily", "studio/bigBangPhrases",
      "studio/defaultExportMetadata", "studio/guiScalePercentV3", "preferences/uiTextSizePercent",
      "preferences/colorScheme", "preferences/toolbarIconSize", "preferences/toolFlyoutOpenMode",
      "preferences/useShiftForToolSwitch", "preferences/layerFooterIconSize", "window/systemTitleBar", "studio/workspaceTheme5"};
  return portable.contains(key) ? BackupCategory::Preferences : BackupCategory::Excluded;
}

inline constexpr auto pending_backup_key = "migration/pendingBackup";

inline QByteArray encode_settings_backup(const QVariantMap& values, int categories) {
  return QCborValue::fromVariant(QVariantMap{
      {"format","patchy.settings"}, {"version",1}, {"categories",categories},
      {"settings",workspace_portable_value(values)}}).toCbor();
}

inline bool decode_settings_backup(const QByteArray& bytes, QVariantMap& values, int& categories) {
  QCborParserError error;
  const auto backup=QCborValue::fromCbor(bytes,&error).toMap();
  if (error.error != QCborError::NoError || backup.value(QStringLiteral("format")).toString() != "patchy.settings" ||
      backup.value(QStringLiteral("version")).toInteger() != 1) return false;
  categories=static_cast<int>(backup.value(QStringLiteral("categories")).toInteger());
  const auto data=backup.value(QStringLiteral("settings"));
  if (categories <= 0 || categories > 15 || !data.isMap()) return false;
  const auto settings=data.toMap().toVariantMap();
  for (auto it=settings.cbegin();it!=settings.cend();++it) {
    const auto category=backup_category(it.key());
    if (category==BackupCategory::Excluded || !(categories & (1 << static_cast<int>(category)))) return false;
  }
  if (categories & (1 << static_cast<int>(BackupCategory::Actions))) {
    if (settings.value("customActions/library").metaType().id()!=QMetaType::QVariantMap) return false;
    const auto actions=settings.value("customActions/library").toMap();
    for (auto it=actions.cbegin();it!=actions.cend();++it) {
      if (it.key().trimmed().isEmpty() || it.value().metaType().id()!=QMetaType::QVariantList) return false;
      for (const auto& step : it.value().toList())
        if (step.toMap().value("kind").toString().isEmpty()) return false;
    }
  }
  values=settings;
  return true;
}

inline void apply_pending_settings_backup() {
  auto settings=app_settings();
  if (!settings.contains(pending_backup_key)) return;
  QVariantMap values;
  int categories=0;
  if (!decode_settings_backup(settings.value(pending_backup_key).toByteArray(), values, categories)) return;
  for (const auto& key : settings.allKeys()) {
    const auto category=backup_category(key);
    if (category!=BackupCategory::Excluded && (categories & (1 << static_cast<int>(category)))) settings.remove(key);
  }
  for (auto it=values.cbegin();it!=values.cend();++it) settings.setValue(it.key(),it.value());
  settings.remove(pending_backup_key);
  settings.sync();
}

}  // namespace patchy::ui
