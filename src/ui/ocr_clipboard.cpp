#include "ui/app_settings.hpp"
#include <QDockWidget>
#include <QGraphicsEffect>
#include <QPainter>
#include <QShortcut>
#include <QVariantAnimation>
#include <QStyle>
#include <cmath>
#include "ui/localization.hpp"
#include <QDrag>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMainWindow>
#include <QMimeData>
#include <QPointer>
#include <QScreen>
#include <QToolButton>
#include <QTimer>
#include "ui/ocr_clipboard.hpp"
#include "ui/ocr_recognition.hpp"
#include "ui/options_flow_layout.hpp"
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QLabel>
#include <QLineF>
#include <algorithm>
#include <QMenu>
#include <QMouseEvent>
#include <QSet>
#include <QScrollBar>
#include <QPushButton>
#include <QScrollArea>
#include <QTextBoundaryFinder>
#include <QThread>
#include <QVBoxLayout>
#include <memory>

namespace patchy::ui {
namespace {
QStringList split_tokens(const QString &text, bool characters) {
#ifdef Q_OS_MACOS
  if (!characters)
    return mac_word_tokens(text);
#endif
  QTextBoundaryFinder boundary(characters ? QTextBoundaryFinder::Grapheme
                                          : QTextBoundaryFinder::Word,
                               text);
  QStringList result;
  qsizetype start = 0;
  for (auto end = boundary.toNextBoundary(); end >= 0;
       end = boundary.toNextBoundary()) {
    result << text.mid(start, end - start);
    start = end;
  }
  return result;
}
// One cached paint source for every word, with a short reveal from top to bottom.
class WordBurst final : public QGraphicsEffect {
 public:
  qreal progress{};
 protected:
  void draw(QPainter* painter) override {
    QPoint origin;
    const auto source = sourcePixmap(Qt::LogicalCoordinates, &origin, NoPad);
    if (source.isNull()) return;
    const auto extent = source.deviceIndependentSize();
    const int bands = std::clamp(int(extent.height()/30), 1, 12);
    for (int i=0; i<bands; ++i) {
      const qreal phase = std::clamp((progress - .28*i/bands)/.64, 0., 1.);
      painter->save();
      painter->setOpacity(phase);
      painter->setClipRect(QRectF(origin.x(), origin.y()+extent.height()*i/bands,
                                  extent.width(), extent.height()/bands+0.5), Qt::IntersectClip);
      painter->drawPixmap(QPointF(origin)+QPointF(0,4*(1-phase)),source);
      painter->restore();
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(origin + QPoint(std::min(36,int(extent.width()/2)),std::min(17,int(extent.height()/2))));
    painter->setOpacity(std::sin(progress*3.14159)*.85);
    for (int i=0;i<9;++i) {
      painter->rotate(40);
      const auto r=(8+18*progress)*(i%2 ? .78 : 1.);
      painter->setPen(QPen(i%2 ? QColor("#b6eaff") : QColor("#66bcff"),1.8,Qt::SolidLine,Qt::RoundCap));
      painter->drawLine(QPointF(r,0),QPointF(r+5*(1-progress),0));
    }
    painter->restore();
  }
};
class WordTiles final : public QWidget {
public:
 explicit WordTiles(QLabel* status) : status_(status), flow_(new FlowLayout(this, 4, 5)) {}
 int count() const { return cells_.size(); }
 void reveal() {
   if (!isVisible() || style()->styleHint(QStyle::SH_Widget_Animation_Duration,nullptr,this) <= 0) return;
   auto* effect = new WordBurst;
   setGraphicsEffect(effect);
   auto* anim = new QVariantAnimation(this);
   anim->setDuration(820);
   anim->setStartValue(0.);
   anim->setEndValue(1.);
   connect(anim,&QVariantAnimation::valueChanged,effect,[effect](const QVariant& value) {
     effect->progress=value.toReal();
     effect->update();
   });
   connect(anim,&QVariantAnimation::finished,this,[this] { setGraphicsEffect(nullptr); });
   anim->start(QAbstractAnimation::DeleteWhenStopped);
 }
 void appendLine(const QString& line) {
   if (!cells_.isEmpty()) pending_ += QLatin1Char('\n');
   for (const auto& token : split_tokens(line, false)) {
     if (token.trimmed().isEmpty()) {
       pending_ += token;
       continue;
     }
     addCell(token, pending_);
     pending_.clear();
   }
 }
private:
 void addCell(const QString& token, const QString& separator) {
   const int index = cells_.size();
   auto* button = new QPushButton(QString(token).replace("&", "&&"), this);
   button->setCheckable(true);
   button->setProperty("ocrIndex", index);
   cells_.push_back({button, token, separator});
   flow_->addWidget(button);
   button->installEventFilter(this);
   connect(button, &QPushButton::clicked, this, [this,button] {
     begin(button->property("ocrIndex").toInt());
     copy();
   });
   button->setContextMenuPolicy(Qt::CustomContextMenu);
   connect(button, &QWidget::customContextMenuRequested, this, [this,button](QPoint pos) {
     const auto index = button->property("ocrIndex").toInt();
     const QString word = cells_[index].text;
     if (split_tokens(word, true).size() < 2) return;
     QMenu menu(button);
     auto* split = menu.addAction(QObject::tr("Split and copy"));
     if (menu.exec(button->mapToGlobal(pos)) != split) return;
     auto pieces = split_tokens(word, false);
     if (word == QStringLiteral("有限公司")) pieces = {QStringLiteral("有限"), QStringLiteral("公司")};
     if (pieces.size() <= 1) pieces = split_tokens(word, true);
     const auto previous = cells_;
     while (auto* item = flow_->takeAt(0)) {
       item->widget()->hide();
       item->widget()->deleteLater();
       delete item;
     }
     cells_.clear();
     for (int i=0; i<previous.size(); ++i) {
       if (i != index) addCell(previous[i].text, previous[i].separator);
       else for (int j=0; j<pieces.size(); ++j) addCell(pieces[j], j ? QString() : previous[i].separator);
     }
     for (auto& cell : cells_) cell.button->show();
   });
 }

protected:
 bool eventFilter(QObject* target, QEvent* event) override {
   auto* button = qobject_cast<QPushButton*>(target);
   if (!button) return false;
   if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
     auto* mouse = static_cast<QMouseEvent*>(event);
     if (mouse->button() != Qt::LeftButton) return false;
     retained_selection_ = button->isChecked() ? selected_text() : QString();
     begin(button->property("ocrIndex").toInt());
     hold_.start();
     swept_ = false;
     press_global_ = mouse->globalPosition().toPoint();
     last_point_ = mapFromGlobal(mouse->globalPosition().toPoint());
     drag_ = true;
     button->grabMouse();
     return true;
   }
   if (drag_ && (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease)) {
     auto* mouse = static_cast<QMouseEvent*>(event);
     const auto point = mapFromGlobal(mouse->globalPosition().toPoint());
     if (event->type() == QEvent::MouseMove && !swept_ &&
         (mouse->globalPosition().toPoint() - press_global_).manhattanLength() >= QApplication::startDragDistance()) {
       swept_ = true;
       if (hold_.elapsed() >= 350) {
         drag_ = false;
         button->releaseMouse();
         auto* mime = new QMimeData;
         mime->setText(retained_selection_.isEmpty() ? selected_text() : retained_selection_);
         auto* transfer = new QDrag(qApp);
         transfer->setMimeData(mime);
         transfer->exec(Qt::CopyAction);
         transfer->deleteLater();
         return true;
       }
     }
     const QLineF stroke(last_point_, point);
     const int steps = std::max(1, qCeil(stroke.length() / 4.0));
     for (int i = 1; i <= steps; ++i)
       if (auto* hit = qobject_cast<QPushButton*>(childAt(stroke.pointAt(double(i) / steps).toPoint())))
         hit->setChecked(true);
     last_point_ = point;
     if (event->type() == QEvent::MouseButtonRelease && mouse->button() == Qt::LeftButton) {
       drag_ = false;
       button->releaseMouse();
       copy();
     }
     return true;
   }
   return false;
 }

private:
 struct Cell {
   QPushButton* button;
   QString text, separator;
 };
 QVector<Cell> cells_;
 QLabel* status_;
 FlowLayout* flow_;
 QString pending_;
 bool drag_{false};
 QPoint last_point_;
 void begin(int index) {
   for (int i = 0; i < cells_.size(); ++i) cells_[i].button->setChecked(i == index);
 }
 QElapsedTimer hold_;
 QPoint press_global_;
 bool swept_{};
 QString retained_selection_;
 QString selected_text() const {
   QString text;
   for (const auto& cell : cells_)
     if (cell.button->isChecked()) {
       if (!text.isEmpty()) text += cell.separator;
       text += cell.text;
     }
   return text;
 }
 void copy() {
   const auto text = selected_text();
   if (!text.isEmpty()) {
     QApplication::clipboard()->setText(text);
     status_->setText(QObject::tr("Copied to clipboard"));
   }
 }
};
class PhraseShelf final : public QWidget {
public:
  explicit PhraseShelf(bool global, QWidget* parent) : QWidget(parent), global_(global) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    entry_ = new QLineEdit;
    entry_->setPlaceholderText(QObject::tr("Add a phrase or drop words here"));
    auto* row = new QHBoxLayout;
    add_ = new QPushButton(QObject::tr("Add"));
    row->addWidget(entry_, 1);
    row->addWidget(add_);
    layout->addLayout(row);
    layout->addWidget(&tiles_);
    flow_ = new FlowLayout(&tiles_, 4, 5);
    connect(add_, &QPushButton::clicked, this, [this] { if (append(entry_->text())) entry_->clear(); });
    connect(entry_, &QLineEdit::returnPressed, add_, &QPushButton::click);
    entry_->setAcceptDrops(false);
    setAcceptDrops(true);
    refresh();
  }
  void bind(QWidget* owner) {
    if (global_) return;
    owner_ = owner;
    entry_->clear();
    setEnabled(owner);
    refresh();
  }
protected:
  void changeEvent(QEvent* event) override {
    QWidget::changeEvent(event);
    if (event->type()==QEvent::LanguageChange && add_) {
      add_->setText(QObject::tr("Add"));
      entry_->setPlaceholderText(QObject::tr("Add a phrase or drop words here"));
    }
  }
  void dragEnterEvent(QDragEnterEvent* e) override {
    if ((global_ || owner_) && e->mimeData()->hasText()) {
      e->setDropAction(Qt::CopyAction);
      e->accept();
    }
  }
  void dropEvent(QDropEvent* e) override {
    if (append(e->mimeData()->text())) {
      e->setDropAction(Qt::CopyAction);
      e->accept();
    }
  }
private:
  QStringList phrases() const {
    if (global_) return app_settings().value("studio/bigBangPhrases").toStringList();
    return owner_ ? owner_->property("bigBangPhrases").toStringList() : QStringList{};
  }
  void save(const QStringList& values) {
    if (global_) app_settings().setValue("studio/bigBangPhrases", values);
    else if (owner_) owner_->setProperty("bigBangPhrases", values);
    refresh();
  }
  bool append(const QString& text) {
    if (text.trimmed().isEmpty() || !(global_ || owner_)) return false;
    auto values = phrases();
    if (!values.contains(text)) { values.append(text); save(values); }
    return true;
  }
  void refresh() {
    while (auto* item = flow_->takeAt(0)) {
      item->widget()->hide();
      item->widget()->deleteLater();
      delete item;
    }
    for (const auto& text : phrases()) {
      auto* chip = new QPushButton(fontMetrics().elidedText(text.simplified(), Qt::ElideRight, 190).replace("&", "&&"), &tiles_);
      chip->setToolTip(text);
      chip->setFocusPolicy(Qt::NoFocus);
      flow_->addWidget(chip);
      chip->show();
      connect(chip, &QPushButton::clicked, this, [text] { QApplication::clipboard()->setText(text); });
      chip->setContextMenuPolicy(Qt::CustomContextMenu);
      connect(chip, &QWidget::customContextMenuRequested, this, [this, chip, text](QPoint pos) {
        QMenu menu(chip);
        auto* remove = menu.addAction(QObject::tr("Remove"));
        if (menu.exec(chip->mapToGlobal(pos)) == remove) {
          auto values = phrases();
          values.removeAll(text);
          save(values);
        }
      });
    }
    tiles_.updateGeometry();
  }
  bool global_;
  QPointer<QWidget> owner_;
  QWidget tiles_;
  QLineEdit* entry_{};
  QPushButton* add_{};
  FlowLayout* flow_;
};

class BigBangDock final : public QDockWidget {
public:
  explicit BigBangDock(QMainWindow* parent) : QDockWidget(QObject::tr("Big Bang"), parent) {
    setObjectName("studio.bigBangDock");
    scroll = new QScrollArea;
    scroll->setObjectName("bigBangContentScroll");
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->setSpacing(6);
    status = new QLabel;
    status->setObjectName("bigBangStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    setFocusPolicy(Qt::StrongFocus);
    auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape),this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape,&QShortcut::activated,this,&QWidget::hide);
    auto section = [&](const char* title, QWidget* body, const char* key) {
      auto* header = new QToolButton;
      header->setText(QObject::tr(title));
      header->setProperty("sourceTitle", title);
      header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
      header->setAutoRaise(true);
      header->setCheckable(true);
      const QString setting = QStringLiteral("studio/bigBangSections/") + QLatin1String(key);
      auto display = [body, header](bool on) {
        header->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
        body->setVisible(on);
      };
      header->setChecked(app_settings().value(setting, true).toBool());
      display(header->isChecked());
      connect(header, &QToolButton::toggled, body, [display, setting](bool expanded) {
        display(expanded);
        app_settings().setValue(setting, expanded);
      });
      layout->addWidget(header);
      layout->addWidget(body);
    };
    auto* result = new QWidget;
    result_layout = new QVBoxLayout(result);
    result_layout->setContentsMargins(0, 0, 0, 4);
    all = new QPushButton(QObject::tr("Copy all"));
    result_layout->addWidget(all, 0, Qt::AlignRight);
    connect(all, &QPushButton::clicked, this, [this] {
      if (current) {
        QApplication::clipboard()->setText(current->property("bigBangLines").toStringList().join('\n'));
        status->setText(QObject::tr("Copied to clipboard"));
      }
    });
    section(QT_TRANSLATE_NOOP("QObject", "Recognized words"), result, "words");
    for (bool global : {false,true}) {
      auto* line = new QFrame;
      line->setFrameShape(QFrame::HLine);
      layout->addSpacing(4);
      layout->addWidget(line);
      auto* shelf = new PhraseShelf(global, panel);
      shelf->setObjectName(global ? "globalPhraseShelf" : "documentPhraseShelf");
      if (!global) local = shelf;
      section(global ? QT_TRANSLATE_NOOP("QObject", "Global phrases") : QT_TRANSLATE_NOOP("QObject", "Document phrases"), shelf, global ? "global" : "document");
    }
    layout->addStretch();
    credit = new QLabel(QObject::tr("Inspired by Smartisan BigBang"));
    layout->addWidget(credit);
    scroll->setWidget(panel);
    setWidget(scroll);
    panel->installEventFilter(this);
    connect(this,&QDockWidget::topLevelChanged,this,[this] { schedule_fit(); });
    connect(this,&QDockWidget::visibilityChanged,this,[this] { schedule_fit(); });
    bind(nullptr, {});
  }
  void bind(QWidget* owner, const QString& title) {
    current = owner;
    document_title = title;
    local->bind(owner);
    show_result();
  }
  void show_result(bool animate=false) {
    if (words) delete words;
    words = new WordTiles(status);
    result_layout->insertWidget(0, words);
    const QStringList lines = current ? current->property("bigBangLines").toStringList() : QStringList{};
    for (const auto& line : lines) words->appendLine(line);
    const auto message = current ? current->property("bigBangStatus").toString() : QString();
    const bool zh = LocalizationManager::instance().current_language().startsWith("zh");
    QString label = message;
    if (!lines.isEmpty()) label = (zh ? QStringLiteral("识别完成 · %1 个词块") : QStringLiteral("Ready · %1 words")).arg(words->count());
    else if (label.isEmpty()) label = zh ? QStringLiteral("等待识别") : QStringLiteral("Ready to scan");
    status->setText(label);
    if (animate && !lines.isEmpty()) QTimer::singleShot(0, words, &WordTiles::reveal);
    schedule_fit();
    all->setEnabled(!lines.isEmpty());
  }
  void changeEvent(QEvent* event) override {
    QDockWidget::changeEvent(event);
    if (event->type() != QEvent::LanguageChange || !credit) return;
    show_result();
    setWindowTitle(QObject::tr("Big Bang"));
    toggleViewAction()->setToolTip(windowTitle());
    credit->setText(QObject::tr("Inspired by Smartisan BigBang"));
    all->setText(QObject::tr("Copy all"));
    for (auto* header : findChildren<QToolButton*>()) {
      const auto source = header->property("sourceTitle").toByteArray();
      if (!source.isEmpty()) header->setText(QObject::tr(source.constData()));
    }
  }
  bool eventFilter(QObject* obj,QEvent* e) override {
    if (obj == panel && e->type()==QEvent::LayoutRequest) schedule_fit();
    return QDockWidget::eventFilter(obj,e);
  }
  void schedule_fit() {
    if (fit_pending || !isVisible() || !isFloating()) return;
    fit_pending=true;
    QTimer::singleShot(0,this,[this] {
      fit_pending=false;
      if (!isVisible() || !isFloating() || !widget()->isVisible()) return;
      const auto area=screen()->availableGeometry().adjusted(4,4,-4,-4);
      const int chrome=std::max(0,height()-scroll->height())+2*scroll->frameWidth();
      const int available=std::max(1,area.height()-std::max(0,frameGeometry().height()-height()));
      const auto measure=[&](int w) {
        return std::max(panel->layout()->totalHeightForWidth(w),panel->layout()->totalMinimumSize().height())+chrome+8;
      };
      int w=std::min(area.width(),std::max(width(),360));
      int h=measure(w);
      while (h>available && w<area.width()) {
        w=std::min(w+64,area.width());
        h=measure(w);
      }
      resize(w,std::min(available,h));
      const auto frame=frameGeometry();
      move(std::clamp(frame.left(),area.left(),std::max(area.left(),area.right()-frame.width()+1)),
           std::clamp(frame.top(),area.top(),std::max(area.top(),area.bottom()-frame.height()+1)));
    });
  }
  QWidget* panel{};
  QScrollArea* scroll{};
  bool fit_pending{};
  QLabel* credit{};
  QPointer<QWidget> current;
  QString document_title;
  QLabel* status{};
  WordTiles* words{};
  QVBoxLayout* result_layout{};
  QPushButton* all{};
  PhraseShelf* local{};
};
}  // namespace

QDockWidget* create_big_bang_dock(QMainWindow* window) {
  auto* dock = new BigBangDock(window);
  window->addDockWidget(Qt::RightDockWidgetArea, dock);
  dock->setFloating(true);
  const int available = window->screen()->availableGeometry().height();
  dock->resize(400, std::min(730, available-70));
  dock->hide();
  return dock;
}
void bind_big_bang_document(QMainWindow* window, QWidget* owner, const QString& title) {
  if (auto* native = window->findChild<QDockWidget*>("studio.bigBangDock")) {
    auto* dock = static_cast<BigBangDock*>(native);
    if (dock->current != owner || dock->document_title != title) dock->bind(owner, title);
  }
}
void show_ocr_clipboard(QMainWindow* parent, QImage image, const QString& title, QWidget* document_owner) {
  auto* native = parent->findChild<QDockWidget*>("studio.bigBangDock");
  QPointer<BigBangDock> dock = static_cast<BigBangDock*>(native ? native : create_big_bang_dock(parent));
  QWidget* owner = document_owner ? document_owner : parent;
  dock->bind(owner, title);
  dock->show();
  dock->raise();
  if (dock->isFloating()) dock->activateWindow();
  dock->setFocus(Qt::OtherFocusReason);
  if (image.isNull()) return;
  const auto request = owner->property("bigBangRequest").toULongLong() + 1;
  owner->setProperty("bigBangRequest", request);
  owner->setProperty("bigBangStatus", QObject::tr("Recognizing text…"));
  owner->setProperty("bigBangLines", QStringList{});
  dock->show_result();
  struct Output {
    QString error;
    QStringList lines;
  };
  auto out = std::make_shared<Output>();
#ifndef Q_OS_MACOS
  const auto choice = resolve_ocr_choice({}, {}, &out->error);
  if (!choice.engine) {
    owner->setProperty("bigBangStatus", out->error);
    dock->show_result();
    return;
  }
#endif
  auto *worker = QThread::create([=] {
    try {
#ifdef Q_OS_MACOS
      out->lines = mac_ocr_lines(image, &out->error);
#else
      ocr::Cancel cancel;
      auto result = recognize_on_worker(choice.engine, choice.language, image,
                                        cancel, [] {});
      for (const auto &line : result.lines)
        out->lines << QString::fromStdString(line.text);
#endif
    } catch (const std::exception &ex) {
      out->error = QString::fromUtf8(ex.what());
    }
  });
  QObject::connect(worker, &QThread::finished, owner, [=] {
    if (owner->property("bigBangRequest").toULongLong() != request) return;
    if (!out->error.isEmpty() || out->lines.isEmpty()) {
      owner->setProperty("bigBangStatus", out->error.isEmpty() ? QObject::tr("No text found.") : out->error);
    } else {
      owner->setProperty("bigBangStatus", QObject::tr("Click to copy. Drag across words to copy them together."));
    }
    owner->setProperty("bigBangLines", out->lines);
    if (dock && dock->current == owner) dock->show_result(true);

  });
  QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
  worker->start();
}
} // namespace patchy::ui
