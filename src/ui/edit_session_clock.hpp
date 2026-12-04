#pragma once
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QVector>

namespace patchy::ui {
class EditSessionClock final : public QObject {
 public:
  explicit EditSessionClock(QObject* canvas, bool opened) : QObject(canvas), opened(opened) {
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
};
}
