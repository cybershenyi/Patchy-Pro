#include "ui/pinned_reference.hpp"
#include "ui/app_settings.hpp"
#include "ui/tool_cursors.hpp"
#include <QApplication>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QToolTip>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace patchy::ui {
namespace {
QIcon red_pin() {
  QPixmap pix(96,96);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(3,3);
  p.translate(16,15);
  p.rotate(12);
  QLinearGradient metal(-1,0,2,0);
  metal.setColorAt(0,QColor("#717a84")); metal.setColorAt(.55,Qt::white); metal.setColorAt(1,QColor("#69747b"));
  p.setPen(Qt::NoPen); p.setBrush(metal);
  p.drawPolygon(QPolygonF{{-1.4,2},{1.6,2},{.4,15},{-.5,13}});
  QLinearGradient lacquer(-8,0,8,0);
  lacquer.setColorAt(0,QColor("#851525")); lacquer.setColorAt(.24,QColor("#f3414a"));
  lacquer.setColorAt(.48,QColor("#ff7970")); lacquer.setColorAt(.76,QColor("#d72230")); lacquer.setColorAt(1,QColor("#98192c"));
  QPainterPath body;
  body.moveTo(-5,-9);body.cubicTo(-4,-5,-3,-2,-6,0);body.cubicTo(-12,4,-7,7,0,7);
  body.cubicTo(7,7,12,4,6,0);body.cubicTo(3,-2,4,-6,5,-9);body.closeSubpath();
  p.setPen(QPen(QColor("#861626"),.65));p.setBrush(lacquer);p.drawPath(body);
  p.drawRoundedRect(QRectF(-6.4,-12.3,12.8,5.3),2.5,2);
  p.setPen(QPen(QColor("#ffd0bb"),.85,Qt::SolidLine,Qt::RoundCap));p.drawLine(QPointF(-3,-11),QPointF(1,-11.2));
  p.end(); pix.setDevicePixelRatio(3); return QIcon(pix);
}
QImage read_image(const QString& path) {
  QImageReader reader(path); reader.setAutoTransform(true); return reader.read();
}
QRect fitted(QSize image,QSize box) {
  QSize size=image.scaled(box,Qt::KeepAspectRatio);
  return QRect(QPoint((box.width()-size.width())/2,(box.height()-size.height())/2),size);
}
class PinWindow final : public QWidget {
public:
  PinWindow(QWidget* parent,QImage img,QString title,
            std::function<void(const QImage&,const QString&)> open,
            std::function<bool(std::optional<QColor>,bool)> sample)
      : QWidget(parent,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint),
        image_(std::move(img)),sample_(std::move(sample)) {
    setObjectName("studioPinnedReference");
    setWindowTitle(title);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_MacAlwaysShowToolWindow);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setMouseTracking(true);
    const auto available=screen()->availableGeometry();
    QSize initial=image_.size();
    initial.scale(std::min(400,available.width()/2),std::min(440,available.height()/2),Qt::KeepAspectRatio);
    resize(initial.expandedTo({90,70}));
    auto tool=[this](QString text,QString tooltip) {
      auto* b=new QToolButton(this);b->setText(text);b->setToolTip(tooltip);b->setAccessibleName(tooltip);
      b->setStyleSheet("QToolButton { background:#302e32; color:white; border:1px solid #767378; border-radius:5px; padding:3px 6px; }");
      b->adjustSize();b->hide();return b;
    };
    open_=tool(QStringLiteral("↗"),QObject::tr("Open as document"));
    close_=tool(QStringLiteral("×"),QObject::tr("Close"));
    open_->setObjectName("pinOpenDocument");close_->setObjectName("pinClose");
    connect(close_,&QToolButton::clicked,this,&QWidget::close);
    connect(open_,&QToolButton::clicked,this,[this,open,title]{open(image_,title);});
  }
protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);p.fillRect(rect(),QColor("#313136"));
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(fitted(image_.size(),size()),image_);
    p.setPen(QColor(0,0,0,120));p.drawRect(rect().adjusted(0,0,-1,-1));
    red_pin_icon_.paint(&p,QRect(3,0,28,28));
    if (underMouse()) {
      p.setPen(QPen(Qt::white,1.5));for (int k : {5,9,13}) p.drawLine(width()-k,height()-3,width()-3,height()-k);
    }
  }
  void resizeEvent(QResizeEvent*) override {
    if (close_) {close_->move(width()-close_->width()-4,4);open_->move(close_->x()-open_->width()-3,4);}
  }
  void enterEvent(QEnterEvent*) override {open_->show();close_->show();update();}
  void leaveEvent(QEvent*) override {open_->hide();close_->hide();update();}
  void mousePressEvent(QMouseEvent* e) override {
    if(e->button()!=Qt::LeftButton)return;
    start_=e->globalPosition().toPoint(); original_=geometry();
    const auto pt=e->position().toPoint();
    resizing_=pt.x()>=width()-17 && pt.y()>=height()-17;
    picking_=!resizing_ && !QRect(0,0,32,30).contains(pt) && sample_(std::nullopt,false);
    if(picking_) pick(pt);
  }
  void mouseMoveEvent(QMouseEvent* e) override {
    const auto pt=e->position().toPoint();
    if(!e->buttons().testFlag(Qt::LeftButton)) {
      if(pt.x()>=width()-17 && pt.y()>=height()-17)setCursor(Qt::SizeFDiagCursor);
      else if(!QRect(0,0,32,30).contains(pt) && sample_(std::nullopt,false))setCursor(eyedropper_cursor());
      else setCursor(Qt::OpenHandCursor);
      return;
    }
    const QPoint delta=e->globalPosition().toPoint()-start_;
    if(picking_) pick(pt);
    else if(resizing_) {
      const double scale=std::abs(delta.x())>=std::abs(delta.y()) ?
          (original_.width()+delta.x())/double(original_.width()) :
          (original_.height()+delta.y())/double(original_.height());
      scale_window(original_.size()*std::max(0.05,scale));
    } else move(original_.topLeft()+delta);
  }
  void mouseReleaseEvent(QMouseEvent* e) override {
    if (picking_ && e->button()==Qt::LeftButton) {pick(e->position().toPoint(),true); picking_=false;}
  }
  void wheelEvent(QWheelEvent* e) override {
    const auto d=e->pixelDelta().isNull() ? e->angleDelta().y()/120. : e->pixelDelta().y()/60.;
    scale_window(size()*std::pow(1.12,d));e->accept();
  }
private:
  void scale_window(QSize next) {
    const auto limit=screen()->availableGeometry().size();
    next=next.boundedTo(limit).expandedTo({72,56});
    resize(image_.size().scaled(next,Qt::KeepAspectRatio).expandedTo({72,56}));
  }
  void pick(QPoint pt,bool finish=false) {
    const auto dst=fitted(image_.size(),size());
    if (dst.isEmpty() || (!dst.contains(pt) && !finish)) return;
    pt.setX(std::clamp(pt.x(), dst.left(), dst.right()));
    pt.setY(std::clamp(pt.y(), dst.top(), dst.bottom()));
    QPoint pos((pt.x()-dst.x())*qint64(image_.width())/dst.width(),(pt.y()-dst.y())*qint64(image_.height())/dst.height());
    sample_(image_.pixelColor(pos),finish);
  }
  QImage image_;
  std::function<bool(std::optional<QColor>,bool)> sample_;
  QIcon red_pin_icon_{red_pin()};
  QToolButton *open_{},*close_{};
  QPoint start_;QRect original_;
  bool resizing_{},picking_{};
};
}
PinReferenceButton::PinReferenceButton(QWidget* parent):QToolButton(parent) {
  setObjectName("studioPinReference");
  setIcon(red_pin());setAcceptDrops(true);
  connect(this,&QToolButton::clicked,this,[this]{
    const auto paths=QFileDialog::getOpenFileNames(this,QObject::tr("Pin reference image"),
        app_settings().value("studio/pinnedReferenceDirectory").toString(),QObject::tr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff *.heic *.avif);;All files (*)"));
    for(const auto& path:paths) {
      auto image=read_image(path);
      if(image.isNull()){QToolTip::showText(mapToGlobal(rect().center()),QObject::tr("Could not read image"),this);continue;}
      app_settings().setValue("studio/pinnedReferenceDirectory",QFileInfo(path).absolutePath());
      pin(std::move(image),QFileInfo(path).fileName());
    }
  });
}
void PinReferenceButton::pin(QImage image,QString title) {
  auto* ref=new PinWindow(window(),std::move(image),std::move(title),open_project,sample);
  auto* screen=this->screen();
  const auto bounds=screen->availableGeometry();
  auto point=mapToGlobal(QPoint(0,height()+8));
  point.setX(std::clamp(point.x(),bounds.left(),std::max(bounds.left(),bounds.right()-ref->width()+1)));
  point.setY(std::clamp(point.y(),bounds.top(),std::max(bounds.top(),bounds.bottom()-ref->height()+1)));
  ref->move(point);ref->show();ref->raise();
}
void PinReferenceButton::dragEnterEvent(QDragEnterEvent* e) {
  if(e->mimeData()->hasUrls() || e->mimeData()->hasImage()) {e->setDropAction(Qt::CopyAction);e->accept();}
}
void PinReferenceButton::dropEvent(QDropEvent* e) {
  bool added=false;
  for(const auto& url:e->mimeData()->urls()) {
    if(!url.isLocalFile())continue;
    auto image=read_image(url.toLocalFile());
    if(!image.isNull()){pin(std::move(image),QFileInfo(url.toLocalFile()).fileName());added=true;}
  }
  if(!added && e->mimeData()->hasImage()){
    const auto image=qvariant_cast<QImage>(e->mimeData()->imageData());
    if(!image.isNull()){pin(image,QObject::tr("Reference image"));added=true;}
  }
  if(added){e->setDropAction(Qt::CopyAction);e->accept();}
}
} // namespace patchy::ui
