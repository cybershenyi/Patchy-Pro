#include "ui/one_step_panel.hpp"
#include "ui/canvas_widget.hpp"
#include "ui/layer_list_widget.hpp"
#include "ui/start_panel.hpp"
#include <algorithm>
#include <QApplication>
#include "ui/app_settings.hpp"
#include <QGraphicsOpacityEffect>
#include <QScrollBar>
#include <QMenu>
#include <QToolButton>
#include <QLabel>
#include "ui/theme_qss.hpp"
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include "ui/localization.hpp"
#include "ui/theme_palette.hpp"
#include "ui/theme_manager.hpp"
#include <QDragEnterEvent>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>

namespace patchy::ui {
namespace {
constexpr int kPreviewHeightRole = Qt::UserRole + 6;
constexpr int kLandscapePreviewHeight = 88;
constexpr int kMaximumPreviewHeight = 244;
constexpr int kCaptionGap = 6;

int caption_height(const QFontMetrics& font) { return 2 * font.lineSpacing(); }

class ProjectCard final : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  QSize sizeHint(const QStyleOptionViewItem& opt,const QModelIndex& index) const override {
    if (parent()->property("compact").toBool()) return {70, 47 + caption_height(opt.fontMetrics)};
    return {144, std::max(kLandscapePreviewHeight, index.data(kPreviewHeightRole).toInt()) +
                     caption_height(opt.fontMetrics) + 9 + kCaptionGap};
  }
  void paint(QPainter* p,const QStyleOptionViewItem& opt,const QModelIndex& index) const override {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const int depth=index.data(Qt::UserRole+2).toInt();
    const int inset=std::min(depth,4)*7;
    const bool inFamily=depth>0 || index.data(Qt::UserRole+4).toBool();
    const bool firstInFamily=inFamily && depth==0;
    const bool last=inFamily && index.data(Qt::UserRole+5).toBool();
    if(inFamily){
      auto tint=theme().text_secondary;tint.setAlpha(22);
      p->save();p->setClipRect(opt.rect,Qt::IntersectClip);p->setPen(Qt::NoPen);p->setBrush(tint);
      p->drawRoundedRect(QRectF(opt.rect).adjusted(3,firstInFamily?3:-10,-3,last?-3:10),9,9);
      p->restore();
    }
    const int margin=inFamily?9:4;
    const auto r=opt.rect.adjusted(margin+inset,firstInFamily?9:3,-margin-inset,last?-9:-3);
    const bool active=opt.state.testFlag(QStyle::State_Selected);
    const bool builtInDark = active_color_scheme() == ColorScheme::Dark &&
        !ThemeManager::instance().active_custom_theme_id();
    // Paint the built-in Dark selection with the matching roles from medium-gray.patchytheme.
    const auto selectedStroke = builtInDark ? QColor(0x14, 0x73, 0xe6) : theme().accent;  // color-literal-ok: Medium Gray accent
    const auto selectedFill = builtInDark ? QColor(0x2d, 0x4c, 0x6d) : theme().layer_row_selected_bg;  // color-literal-ok: Medium Gray selection
    p->setPen(active ? selectedStroke : theme().panel_border_strong);
    p->setBrush(active ? selectedFill : theme().window_bg);
    p->drawRoundedRect(r,6,6);
    const QRect image = r.adjusted(6, 6, -6, -2 - kCaptionGap - caption_height(opt.fontMetrics));
    const bool small=index.data(Qt::UserRole+3).toBool();
    qvariant_cast<QIcon>(index.data(Qt::DecorationRole)).paint(p,small ? image.adjusted(8,6,-8,-6) : image,Qt::AlignCenter);
    const auto name=index.data().toString();
    const QRect caption(r.left() + 6, image.bottom() + kCaptionGap + 1, r.width() - 12,
                        caption_height(opt.fontMetrics));
    QTextLayout text(name,opt.font);
    QTextOption options; options.setWrapMode(QTextOption::WrapAnywhere); text.setTextOption(options);
    text.beginLayout();
    auto first=text.createLine();
    if (first.isValid()) first.setLineWidth(caption.width());
    text.endLayout();
    if(first.isValid()) {
      const auto length=first.textLength();
      p->setFont(opt.font);
      p->setPen(theme().text_primary);
      QRect line=caption; line.setHeight(opt.fontMetrics.lineSpacing());
      p->drawText(line,Qt::AlignCenter,name.left(length));
      line.translate(0,line.height());
      p->drawText(line,Qt::AlignCenter,opt.fontMetrics.elidedText(name.mid(length),Qt::ElideLeft,line.width()));
    }
    p->restore();
  }
};
}
QRect home_rect_with_project_sidebar(const QTabWidget& tabs) {
  const auto* sidebar = tabs.findChild<QWidget*>(QStringLiteral("studioOneStepProjects"), Qt::FindDirectChildrenOnly);
  const int occupied = sidebar && !sidebar->isHidden() ? std::max(0, sidebar->x() + sidebar->width()) : 0;
  return tabs.rect().adjusted(occupied, 0, 0, 0);
}

OneStepPanel::OneStepPanel(QTabWidget* tabs) : QListWidget(tabs), tabs_(tabs), slide_(new QPropertyAnimation(this,"pos",this)), width_slide_(new QPropertyAnimation(this,"size",this)) {
  setObjectName("studioOneStepProjects");
  setAccessibleName("OneStep");
  close_button_ = new QToolButton(this);
  close_button_->setObjectName("oneStepClose");
  close_button_->setText(QStringLiteral("×"));
  close_button_->setAutoRaise(true);
  close_button_->setFixedSize(28, 26);
  connect(close_button_, &QToolButton::clicked, this, [this]{ if (request_close) request_close(); });
  credit_=new QLabel(this);
  credit_->setObjectName("oneStepCredit");
  credit_->setAlignment(Qt::AlignCenter);
  credit_->setWordWrap(true);
  credit_->setTextFormat(Qt::RichText);
  set_themed_style(*credit_,"font-size:10px;font-weight:normal;color:@text_disabled;background:transparent;");
  layoutCredit();
  setViewMode(QListView::ListMode);
  setItemDelegate(new ProjectCard(this));
  setFlow(QListView::TopToBottom);
  setMovement(QListView::Static);
  setWrapping(false);
  setUniformItemSizes(false);
  setSpacing(0);
  setContextMenuPolicy(Qt::CustomContextMenu);
  connect(this,&QWidget::customContextMenuRequested,this,[this](QPoint pos) {
    const auto* card=itemAt(pos);
    const qint64 id=card ? card->data(Qt::UserRole).toLongLong() : -1;
    const bool zh=LocalizationManager::instance().current_language().startsWith("zh");
    QMenu menu(this);
    auto* views = menu.addMenu(zh ? "缩略图布局" : "Thumbnail layout");
    const QStringList labels = zh ? QStringList{"大图单列","小图单列"}
                                  : QStringList{"Large single column","Small single column"};
    static constexpr int kModes[] = {0, 2};
    for (int i=0;i<labels.size();++i) {
      const int mode=kModes[i];
      auto* action=views->addAction(labels[i]);
      action->setCheckable(true);
      action->setChecked(property("thumbnailMode").toInt()==mode);
      connect(action,&QAction::triggered,this,[this,mode]{ set_thumbnail_mode(mode,true); });
    }
    auto* hide=card ? menu.addAction(zh ? QStringLiteral("从 OneStep 移除") : QStringLiteral("Remove from OneStep")) : nullptr;
    auto* restore=excluded_.isEmpty() ? nullptr : menu.addAction(zh ? QStringLiteral("显示已移除的工程") : QStringLiteral("Restore hidden projects"));
    if (menu.isEmpty()) return;
    if (hide) connect(hide,&QAction::triggered,this,[this,id] { excluded_.insert(id); sync(); });
    if (restore) connect(restore,&QAction::triggered,this,[this] { excluded_.clear(); sync(); });
    menu.exec(viewport()->mapToGlobal(pos));
  });
  setIconSize({118,78});
  int saved_mode = app_settings().value("studio/oneStepThumbnailMode",0).toInt();
  // The retired two-column layout keeps its small-thumbnail preference.
  if (saved_mode == 1) saved_mode = 2;
  set_thumbnail_mode(saved_mode,false);
  setTextElideMode(Qt::ElideMiddle);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  setDragDropMode(QAbstractItemView::DropOnly);
  setDropIndicatorShown(false);
  setAcceptDrops(true);
  viewport()->setAcceptDrops(true);
  // The tab pages share a stack, so one inset also covers document switches.
  auto* pages = tabs_->findChild<QStackedWidget*>(QStringLiteral("qt_tabwidget_stackedwidget"), Qt::FindDirectChildrenOnly);
  if (pages) {
    const auto margins = pages->contentsMargins();
    auto update_inset = [this, pages, margins] {
      auto inset = margins;
      inset.setLeft(margins.left() + std::clamp(x() + width(), 0, width()));
      pages->setContentsMargins(inset);
      if (auto* home = tabs_->findChild<StartPanel*>(QString{}, Qt::FindDirectChildrenOnly)) {
        home->setGeometry(home_rect_with_project_sidebar(*tabs_));
      }
    };
    connect(slide_, &QVariantAnimation::valueChanged, pages, update_inset);
    connect(slide_, &QPropertyAnimation::finished, pages, update_inset);
    connect(width_slide_, &QVariantAnimation::valueChanged, pages, update_inset);
    connect(width_slide_, &QPropertyAnimation::finished, pages, update_inset);
  }
  slide_->setDuration(180);
  slide_->setEasingCurve(QEasingCurve::OutCubic);
  width_slide_->setDuration(180);
  width_slide_->setEasingCurve(QEasingCurve::OutCubic);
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
void OneStepPanel::set_thumbnail_mode(int mode,bool user) {
  mode=mode==2 ? 2 : 0;
  setProperty("thumbnailMode",mode);
  setProperty("compact",mode!=0);
  setFlow(QListView::TopToBottom);
  setWrapping(false);
  setResizeMode(QListView::Adjust);
  setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  set_position(user);
  setGridSize({});
  doItemsLayout();
  if (user) {
    app_settings().setValue("studio/oneStepThumbnailMode",mode);
    if (currentItem()) scrollToItem(currentItem());
    auto* effect=new QGraphicsOpacityEffect(viewport());
    viewport()->setGraphicsEffect(effect);
    auto* fade=new QPropertyAnimation(effect,"opacity",effect);
    fade->setStartValue(.65);fade->setEndValue(1.0);fade->setDuration(140);
    connect(fade,&QPropertyAnimation::finished,viewport(),[this]{ viewport()->setGraphicsEffect(nullptr); });
    fade->start();
  }
}
void OneStepPanel::layoutCredit() {
  if (!credit_) return;
  const bool zh=LocalizationManager::instance().current_language().startsWith("zh");
  credit_->setText(zh ? QStringLiteral("<p style='line-height:125%'>灵感来源于<br>锤子科技 OneStep</p>")
                      : QStringLiteral("<p style='line-height:125%'>Inspired by<br>Smartisan OneStep</p>"));
  constexpr int side = 8, top = 6, bottom = 9;
  const int width = std::max(1,this->width()-2*side);
  const int text_height = std::max(credit_->fontMetrics().height(),credit_->heightForWidth(width));
  close_button_->setToolTip(zh ? QStringLiteral("收起侧栏") : QStringLiteral("Close sidebar"));
  close_button_->setAccessibleName(close_button_->toolTip());
  const int footer = top + close_button_->height() + 4 + text_height + bottom;
  close_button_->move((this->width()-close_button_->width())/2,height()-footer+top);
  if (viewportMargins().bottom()!=footer) setViewportMargins(0,0,0,footer);
  credit_->setGeometry(side,height()-text_height-bottom,width,text_height);
}
void OneStepPanel::resizeEvent(QResizeEvent* e) {
  QListWidget::resizeEvent(e);
  layoutCredit();
}
void OneStepPanel::changeEvent(QEvent* e) {
  QListWidget::changeEvent(e);
  if(e->type()==QEvent::LanguageChange || e->type()==QEvent::FontChange) layoutCredit();
}
void OneStepPanel::sync() {
  const auto docs = projects();
  QHash<qint64,Project> live;
  for (const auto& doc:docs) {
    live.insert(doc.id,doc);
    if(!order_.contains(doc.id)) order_.append(doc.id);
  }
  order_.removeIf([&](qint64 id) { return !live.contains(id); });
  excluded_.removeIf([&](qint64 id) { return !live.contains(id); });
  QHash<qint64, QList<qint64>> children;
  for (const auto id : order_) {
    if (excluded_.contains(id)) continue;
    auto parent = live[id].parent_id;
    children[live.contains(parent) && !excluded_.contains(parent) ? parent : 0].append(id);
  }
  QList<qint64> visible;
  QHash<qint64,int> depths;
  auto append = [&](auto&& self, qint64 id, int depth) -> void {
    if (depths.contains(id)) return;
    depths.insert(id,depth);
    visible.append(id);
    for (auto child : children.value(id)) self(self,child,depth+1);
  };
  for (auto root : children.value(0)) append(append,root,0);
  int i=0;
  for (const auto id:visible) {
    const auto doc=live.value(id);
    auto* row = item(i);
    if (!row || row->data(Qt::UserRole).toLongLong() != doc.id) {
      row = nullptr;
      for(int j=i+1;j<count();++j) {
        if(item(j)->data(Qt::UserRole).toLongLong()==id) { row=takeItem(j); break; }
      }
      if (!row) row = new QListWidgetItem;
      row->setData(Qt::UserRole, doc.id);
      insertItem(i,row);
    }
    row->setData(Qt::UserRole+2,depths[id]);
    row->setData(Qt::UserRole+3,doc.psb);
    row->setData(Qt::UserRole+4,!children.value(id).isEmpty());
    row->setData(Qt::UserRole+5,i+1==visible.size() || depths[visible[i+1]]==0);
    row->setText(doc.title);
    row->setToolTip(doc.title);
    if (!row->data(Qt::UserRole+1).isValid() || row->data(Qt::UserRole+1).toLongLong() != doc.revision) {
      const auto image = thumbnail(doc.id);
      if (image.isNull()) {
        row->setIcon({});
        row->setData(kPreviewHeightRole, {});
      } else {
        const auto preview_height = image.height() > image.width()
            ? std::clamp(qRound(double(iconSize().width()) * image.height() / image.width()),
                         kLandscapePreviewHeight, kMaximumPreviewHeight)
            : kLandscapePreviewHeight;
        row->setData(kPreviewHeightRole, preview_height);
        const auto scale = devicePixelRatioF();
        auto preview = QPixmap::fromImage(image.scaled(QSize(iconSize().width(), preview_height) * scale,
                                                       Qt::KeepAspectRatio, Qt::SmoothTransformation));
        preview.setDevicePixelRatio(scale);
        row->setIcon(QIcon(preview));
      }
      row->setData(Qt::UserRole+1, doc.revision);
    }
    if (doc.active && !reordering_) setCurrentItem(row);
    ++i;
  }
  while (count()>i) delete takeItem(count()-1);
  if (std::any_of(docs.begin(),docs.end(),[this](const auto& doc) { return doc.active && excluded_.contains(doc.id); }))
    setCurrentRow(-1);
}
void OneStepPanel::paintEvent(QPaintEvent* event) {
  QListWidget::paintEvent(event);
  QPainter painter(viewport());
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setBrush(Qt::NoBrush);
  painter.setPen(QPen(theme().text_secondary,1.5));
  for(int i=0;i<count();++i){
    auto* root=item(i);
    if(root->data(Qt::UserRole+2).toInt()!=0 || !root->data(Qt::UserRole+4).toBool())continue;
    auto* last=root;
    while(i+1<count() && item(i+1)->data(Qt::UserRole+2).toInt()>0)last=item(++i);
    const auto frame=QRectF(visualItemRect(root).united(visualItemRect(last))).adjusted(3,3,-3,-3);
    if(frame.intersects(viewport()->rect()))painter.drawRoundedRect(frame,9,9);
  }
}
void OneStepPanel::set_position(bool animate) {
  const auto* bar=tabs_->tabBar();
  const int top = bar->isHidden() ? 0 : bar->mapTo(tabs_,QPoint(0,0)).y()+std::max(bar->height(),bar->sizeHint().height());
  const int target_width = std::min(property("thumbnailMode").toInt()==2 ? 86 : 158,tabs_->width());
  const int target_height = std::max(1,tabs_->height()-top);
  const QPoint end(open_ ? 0 : -target_width,top);
  slide_->stop();
  width_slide_->stop();
  if (animate && open_ && isVisible() && width() != target_width) {
    move(end);
    if (height() != target_height) resize(width(), target_height);
    width_slide_->setStartValue(QSize(width(), height()));
    width_slide_->setEndValue(QSize(target_width, target_height));
    width_slide_->start();
    slide_->setStartValue(end);
    slide_->setEndValue(end);
    return;
  }
  resize(target_width, target_height);
  if (!animate) { move(end); slide_->setStartValue(end); slide_->setEndValue(end); return; }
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
void OneStepPanel::mousePressEvent(QMouseEvent* e) {
  pressed_.reset();
  reordering_=false;
  if(e->button()==Qt::LeftButton) {
    press_=e->position().toPoint();
    if (auto* card=itemAt(press_)) pressed_=card->data(Qt::UserRole).toLongLong();
  }
  QListWidget::mousePressEvent(e);
}
void OneStepPanel::mouseDoubleClickEvent(QMouseEvent* event) {
  auto* card = itemAt(event->position().toPoint());
  if (event->button() == Qt::LeftButton && card && rename) {
    const QRect bounds = visualItemRect(card);
    const QRect caption = bounds.adjusted(0, bounds.height() - caption_height(fontMetrics()) - 11, 0, 0);
    if (caption.contains(event->position().toPoint())) {
      auto anchor = caption;
      anchor.moveTopLeft(viewport()->mapToGlobal(anchor.topLeft()));
      const auto id = card->data(Qt::UserRole).toLongLong();
      pressed_.reset();
      QTimer::singleShot(0, this, [this, id, anchor] { rename(id, anchor); });
      event->accept();
      return;
    }
  }
  QListWidget::mouseDoubleClickEvent(event);
}
void OneStepPanel::mouseMoveEvent(QMouseEvent* e) {
  const auto pos=e->position().toPoint();
  if(pressed_ && (e->buttons() & Qt::LeftButton) &&
     (reordering_ || (pos-press_).manhattanLength() >= QApplication::startDragDistance())) {
    reordering_=true;
    if (pos.y()<14) scrollToItem(item(std::max(0,indexAt(pos).row()-1)));
    if (pos.y()>viewport()->height()-14) scrollToItem(item(std::min(count()-1,indexAt(pos).row()+1)));
    if (auto* dest=itemAt(pos)) {
      const int a=order_.indexOf(*pressed_), b=order_.indexOf(dest->data(Qt::UserRole).toLongLong());
      if(a>=0 && b>=0 && a!=b) { order_.move(a,b); sync(); }
    }
    e->accept(); return;
  }
  QListWidget::mouseMoveEvent(e);
}
void OneStepPanel::mouseReleaseEvent(QMouseEvent* e) {
  pressed_.reset();
  if (reordering_) { reordering_=false; setState(NoState); sync(); e->accept(); return; }
  QListWidget::mouseReleaseEvent(e);
}
void OneStepPanel::dragEnterEvent(QDragEnterEvent* e) {
  if (layer_drag_source_session_from_mime_data(e->mimeData())) { e->setDropAction(Qt::CopyAction); e->accept(); }
}
void OneStepPanel::dragMoveEvent(QDragMoveEvent* e) { if (!accept_drag(e,false)) e->ignore(); }
void OneStepPanel::dropEvent(QDropEvent* e) { if (!accept_drag(e,true)) e->ignore(); }
bool OneStepPanel::handle_pointer_event(QObject* watched,QEvent* event) {
  if (open_ && ((watched == tabs_ && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest)) ||
                (watched == tabs_->tabBar() && (event->type() == QEvent::Show || event->type() == QEvent::Hide || event->type() == QEvent::Move || event->type() == QEvent::Resize))))
    set_position(false);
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
