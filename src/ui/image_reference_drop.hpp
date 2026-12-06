#pragma once

#include <QDropEvent>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeData>
#include <QWidget>

#include <functional>
#include <utility>

namespace patchy::ui {

// Local image files among copied file URLs (a file copied in the file manager).
inline QStringList clipboard_image_files(const QMimeData* mime) {
  QStringList paths;
  if (mime == nullptr || !mime->hasUrls()) {
    return paths;
  }
  const auto formats = QImageReader::supportedImageFormats();
  for (const auto& url : mime->urls()) {
    const auto path = url.toLocalFile();
    if (!path.isEmpty() && formats.contains(QFileInfo(path).suffix().toLower().toLatin1())) {
      paths.push_back(path);
    }
  }
  return paths;
}

inline bool mime_offers_reference(const QMimeData* mime) {
  return mime != nullptr && (mime->hasImage() || !clipboard_image_files(mime).isEmpty());
}

// Install on the actual drag surface, such as an item view's viewport. Handling
// the drop here keeps local file drags from falling through to the document area.
class ImageReferenceDrop final : public QObject {
 public:
  using Receiver = std::function<void(const QMimeData*)>;
  ImageReferenceDrop(QWidget& target, Receiver receiver)
      : QObject(&target), receiver_(std::move(receiver)) {
    target.setProperty("studioImageReferenceDrop", true);
    target.setAcceptDrops(true);
    target.installEventFilter(this);
  }

 protected:
  bool eventFilter(QObject*, QEvent* event) override {
    const auto type = event->type();
    if (type != QEvent::DragEnter && type != QEvent::DragMove && type != QEvent::Drop) return false;
    auto* drop = static_cast<QDropEvent*>(event);
    if (!mime_offers_reference(drop->mimeData())) return false;
    drop->setDropAction(Qt::CopyAction);
    drop->accept();
    if (type == QEvent::Drop) receiver_(drop->mimeData());
    return true;
  }

 private:
  Receiver receiver_;
};

}  // namespace patchy::ui
