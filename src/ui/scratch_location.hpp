#pragma once

#include "ui/app_settings.hpp"
#include <QDir>
#include <QStorageInfo>
#include <QFileInfo>

namespace patchy::ui {

inline constexpr auto kScratchPath = "storage/scratchPath";
inline constexpr auto kPreviousScratchPaths = "storage/previousScratchPaths";

inline bool scratch_location_available(const QString& path) {
  if (path.isEmpty() || !QDir::isAbsolutePath(path) || !QFileInfo(path).isDir()) return false;
  const QStorageInfo volume(path);
  return volume.isValid() && volume.isReady() && !volume.isReadOnly() && QFileInfo(path).isWritable();
}

inline QString scratch_directory() {
  const QString selected = app_settings().value(kScratchPath).toString();
  return scratch_location_available(selected) ? selected : QDir::tempPath();
}

inline QString scratch_recovery_root(const QString& base) {
  return QDir(base).filePath(QStringLiteral("Patchy-AutoRecover"));
}

}  // namespace patchy::ui
