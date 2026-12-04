#pragma once

#include "ui/app_settings.hpp"
#include <QDir>
#include <QStorageInfo>
#include <QFileInfo>

#ifdef Q_OS_MACOS
#include <sys/mount.h>
#endif

namespace patchy::ui {

inline constexpr auto kScratchPath = "storage/scratchPath";
inline constexpr auto kScratchOrder = "storage/scratchOrder";
inline constexpr auto kPreviousScratchPaths = "storage/previousScratchPaths";

inline QStorageInfo scratch_volume(const QString& path) {
#ifdef Q_OS_MACOS
  // Resolve APFS firmlinks such as /Users onto the writable Data volume.
  struct statfs info {};
  if (::statfs(QFile::encodeName(path).constData(), &info) == 0) {
    return QStorageInfo(QFile::decodeName(info.f_mntonname));
  }
#endif
  return QStorageInfo(path);
}

inline bool scratch_location_available(const QString& path) {
  if (path.isEmpty() || !QDir::isAbsolutePath(path) || !QFileInfo(path).isDir()) return false;
  const auto volume = scratch_volume(path);
  return volume.isValid() && volume.isReady() && !volume.isReadOnly() && QFileInfo(path).isWritable();
}

inline QString scratch_directory() {
  const auto disks=app_settings().value(kScratchOrder).toStringList();
  for(const auto& path:disks)
    if(scratch_location_available(path) && scratch_volume(path).bytesAvailable()>0)return path;
  if(!disks.isEmpty())return QDir::tempPath();
  const QString selected = app_settings().value(kScratchPath).toString();
  return scratch_location_available(selected) ? selected : QDir::tempPath();
}

inline QString scratch_recovery_root(const QString& base) {
  return QDir(base).filePath(QStringLiteral("Patchy-AutoRecover"));
}

}  // namespace patchy::ui
