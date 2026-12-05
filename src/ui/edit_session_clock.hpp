#pragma once
#include "formats/metadata/xmp.hpp"
#include <QDateTime>
#include <QCryptographicHash>
#include <QFileInfo>
#include "ui/app_settings.hpp"
#include <limits>
#include <algorithm>
#include <QElapsedTimer>
#include <QObject>
#include <QVector>

namespace patchy::ui {
class EditSessionClock final : public QObject {
 public:
  explicit EditSessionClock(QObject* canvas, bool opened, qint64 saved = 0, qint64 last = 0)
      : QObject(canvas), opened(opened), saved_(saved), last_(last) {
    setObjectName(QStringLiteral("editSessionClock"));
  }
  static EditSessionClock* forCanvas(QObject* canvas) {
    return canvas ? static_cast<EditSessionClock*>(canvas->findChild<QObject*>(
        QStringLiteral("editSessionClock"), Qt::FindDirectChildrenOnly)) : nullptr;
  }
  void setActive(bool active) {
    if (active == interval_.isValid()) return;
    if (active) interval_.start();
    else { accumulated_ += interval_.elapsed(); interval_.invalidate(); }
  }
  qint64 elapsed() const { return accumulated_ + (interval_.isValid() ? interval_.elapsed() : 0); }
  static constexpr std::string_view xmp_namespace = "https://github.com/ikun2027/Patchy-Pro/ns/1.0/";
  static constexpr std::string_view xmp_property = "EditingTimeMilliseconds";
  static qint64 read(const metadata::XmpPacket& packet) {
    bool ok = false;
    const auto value = QString::fromStdString(packet.text(xmp_namespace, xmp_property)).toLongLong(&ok);
    return ok ? std::max<qint64>(0, value) : 0;
  }
  qint64 total() const {
    return saved_ + std::min(elapsed(), std::numeric_limits<qint64>::max() - saved_);
  }
  static bool isPsd(const QString& path) {
    const auto extension = QFileInfo(path).suffix().toLower();
    return extension == QStringLiteral("psd") || extension == QStringLiteral("psb");
  }
  static QString checkpointKey(const QString& path) {
    const QFileInfo file(path);
    const auto canonical = file.canonicalFilePath();
    return QStringLiteral("studio/editTime/") + QString::fromLatin1(QCryptographicHash::hash(
        (canonical.isEmpty() ? file.absoluteFilePath() : canonical).toUtf8(), QCryptographicHash::Sha256).toHex());
  }
  void checkpoint(const QString& path) const {
    if (!isPsd(path) || elapsed() < 1000) return;
    app_settings().setValue(checkpointKey(path), QVariantList{total(), elapsed()});
  }
  qint64 lastSession() const { return last_; }
  static QString duration(qint64 ms) {
    const auto s = ms / 1000;
    return QStringLiteral("%1:%2:%3").arg(s/3600).arg(s/60%60,2,10,QChar('0')).arg(s%60,2,10,QChar('0'));
  }
  const QDateTime start = QDateTime::currentDateTime();
  const bool opened;
  QVector<qint64> laps;
 private:
  QElapsedTimer interval_;
  qint64 accumulated_ = 0;
  qint64 saved_ = 0;
  qint64 last_ = 0;
};
}
