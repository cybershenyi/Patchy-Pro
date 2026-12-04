#include "ui/one_step_panel.hpp"
#include "ui/canvas_widget.hpp"
#include "ui/layer_list_widget.hpp"
#include <QApplication>
#include <QDragEnterEvent>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>

namespace patchy::ui {
OneStepPanel::OneStepPanel(QTabWidget* tabs) : QListWidget(tabs), tabs_(tabs), slide_(new QPropertyAnimation(this,"pos",this)) {
  setObjectName("studioOneStepProjects");
  setAccessibleName("OneStep");
  setViewMode(QListView::IconMode);
  setFlow(QListView::TopToBottom);
  setMovement(QListView::Static);
  setWrapping(false);
  setUniformItemSizes(true);
  setGridSize({138,112});
  setIconSize({118,78});
  setTextElideMode(Qt::ElideMiddle);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  setDragDropMode(QAbstractItemView::DropOnly);
  setDropIndicatorShown(false);
  setAcceptDrops(true);
  viewport()->setAcceptDrops(true);
  slide_->setDuration(180);
  slide_->setEasingCurve(QEasingCurve::OutCubic);
  connect(slide_, &QPropertyAnimation::finished, this, [this]{ if (!open_) hide(); });
  connect(this,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){ activate(item->data(Qt::UserRole).toLongLong()); });
  auto* timer = new QTimer(this);
  timer->setInterval(450);
  connect(timer,&QTimer::timeout,this,[this]{ if (open_ && isVisible()) sync(); });
  timer->start();
  hide();
  class InputObserver final : public QObject {
  public:
    explicit InputObserver(OneStepPanel* panel) : QObject(panel), panel_(panel) {}
    bool eventFilter(QObject* watched, QEvent* event) override { return panel_->handle_pointer_event(watched,event); }
  private:
    OneStepPanel* panel_;
  };
  qApp->installEventFilter(new InputObserver(this));
}
void OneStepPanel::sync() {
  const auto docs = projects();
  for (int i=0; i<docs.size(); ++i) {
    const auto& doc = docs[i];
    auto* row = item(i);
    if (!row || row->data(Qt::UserRole).toLongLong() != doc.id) {
      row = new QListWidgetItem;
      row->setData(Qt::UserRole, doc.id);
      insertItem(i,row);
    }
    row->setText(doc.title);
    row->setToolTip(doc.title);
    if (!row->data(Qt::UserRole+1).isValid() || row->data(Qt::UserRole+1).toLongLong() != doc.revision) {
      const auto image = thumbnail(doc.id);
      if (!image.isNull()) row->setIcon(QPixmap::fromImage(image.scaled(iconSize()*devicePixelRatioF(),Qt::KeepAspectRatio,Qt::SmoothTransformation)));
      row->setData(Qt::UserRole+1, doc.revision);
    }
    if (doc.active) setCurrentItem(row);
  }
  while (count()>docs.size()) delete takeItem(count()-1);
}
void OneStepPanel::set_position(bool animate) {
  const int top = tabs_->tabBar()->isVisible() ? tabs_->tabBar()->geometry().bottom()+1 : 0;
  resize(std::min(158,tabs_->width()), std::max(1,tabs_->height()-top));
  const QPoint end(open_ ? 0 : -width(),top);
  slide_->stop();
  if (!animate) { move(end); return; }
  slide_->setStartValue(pos());
  slide_->setEndValue(end);
  slide_->start();
}
void OneStepPanel::set_open(bool open) {
  open_ = open;
  if (open) {
    if (!isVisible()) { set_position(false); move(-width(),y()); }
    sync(); show(); raise();
  }
  set_position(true);
}
bool OneStepPanel::accept_drag(QDropEvent* event, bool drop) {
  auto* row = itemAt(event->position().toPoint());
  const auto src = layer_drag_source_session_from_mime_data(event->mimeData());
  const auto ids = layer_ids_from_mime_data(event->mimeData());
  if (!row || !src || ids.empty()) return false;
  const auto dst = row->data(Qt::UserRole).toLongLong();
  if (dst == *src) return false;
  if (drop) QTimer::singleShot(0,this,[this,src,ids,dst]{transfer(*src,ids,dst);});
  setCurrentItem(row);
  event->setDropAction(Qt::CopyAction);
  event->accept();
  return true;
}
void OneStepPanel::dragEnterEvent(QDragEnterEvent* e) {
  if (layer_drag_source_session_from_mime_data(e->mimeData())) { e->setDropAction(Qt::CopyAction); e->accept(); }
}
void OneStepPanel::dragMoveEvent(QDragMoveEvent* e) { if (!accept_drag(e,false)) e->ignore(); }
void OneStepPanel::dropEvent(QDropEvent* e) { if (!accept_drag(e,true)) e->ignore(); }
bool OneStepPanel::handle_pointer_event(QObject* watched,QEvent* event) {
  if (open_ && watched==tabs_ && event->type()==QEvent::Resize) set_position(false);
  if (open_ && isVisible() && (event->type()==QEvent::MouseMove || event->type()==QEvent::MouseButtonRelease)) {
    auto* canvas = qobject_cast<CanvasWidget*>(watched);
    auto* mouse = static_cast<QMouseEvent*>(event);
    if (!canvas || canvas->tool()!=CanvasTool::Move) return false;
    const QPoint pt=viewport()->mapFromGlobal(mouse->globalPosition().toPoint());
    auto* row = viewport()->rect().contains(pt) ? itemAt(pt) : nullptr;
    if (!row) return false;
    const auto src=source_id(canvas);
    const auto dst=row->data(Qt::UserRole).toLongLong();
    if (!src || *src==dst) return false;
    if (event->type()==QEvent::MouseMove && mouse->buttons().testFlag(Qt::LeftButton)) setCurrentItem(row);
    if (event->type()==QEvent::MouseButtonRelease && mouse->button()==Qt::LeftButton) {
      const auto ids=selection();
      QEvent finish(one_step_transfer_event());
      finish.ignore();
      if (!ids.empty()) QApplication::sendEvent(canvas,&finish);
      if (finish.isAccepted()) {
        transfer(*src,ids,dst);
        return true;
      }
    }
  }
  return false;
}
} // namespace patchy::ui
