#include "ui/app_settings.hpp"
#include <QDockWidget>
#include <QGraphicsOpacityEffect>
#include <QPainter>
#include <QShortcut>
#include <QVariantAnimation>
#include <QStyle>
#include <QStylePainter>
#include <QStyleOptionButton>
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
#include <QResizeEvent>
#include <QToolButton>
#include <QTimer>
#include "ui/ocr_clipboard.hpp"
#include "ui/big_bang_burst.hpp"
#include "ui/section_disclosure.hpp"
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
// Paint over the live controls so copying and dragging still work during the burst.
class WordBurst final : public QGraphicsEffect {
 public:
  explicit WordBurst(QWidget* tiles) : tiles_(tiles) {}
  qreal progress{};

 protected:
  void draw(QPainter* painter) override {
    const QRectF field = tiles_->rect();
    if (field.isEmpty()) return;
    QPoint offset;
    const auto pixels = sourcePixmap(Qt::LogicalCoordinates, &offset, QGraphicsEffect::NoPad);
    if (pixels.isNull()) return;
    const auto* cells = tiles_->layout();
    const QPointF center = field.center();
    const qreal front = big_bang_wavefront(progress);
    for (int i=0; i<cells->count(); ++i) {
      const QRectF cell = cells->itemAt(i)->geometry();
      const QPointF delta = cell.center() - center;
      const qreal radius = std::hypot(delta.x()/field.width(), delta.y()/field.height());
      const qreal t = std::clamp((progress - radius*.66 - (i%5)*.011)/.43, 0., 1.);
      if (t<=0.) continue;
      const qreal settle = std::pow(1.-t,3.);
      painter->save();
      painter->setOpacity(t*t*(3.-2.*t));
      painter->translate(cell.center() + QPointF(-delta.x()*.33*settle,(-delta.y()*.33-11)*settle));
      painter->scale(1.-.23*settle,1.-.23*settle);
      painter->translate(-cell.center());
      painter->setClipRect(cell,Qt::IntersectClip);
      painter->drawPixmap(offset,pixels);
      const qreal flash = std::max(0., 1. - std::abs(front - radius*2.) / .27);
      if (flash > 0. && progress < 1.) {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(QColor(168,238,255,qRound(200*flash)),1.3));  // color-literal-ok: cyan burst artwork
        painter->setBrush(QColor(50,167,230,qRound(48*flash)));  // color-literal-ok: cyan burst artwork
        painter->drawRoundedRect(cell.adjusted(1.,1.,-1.,-1.),3.,3.);
      }
      painter->restore();
    }
    paint_big_bang_burst(*painter,field,progress);
  }

 private:
  QWidget* tiles_;
};
class CopyStatus final : public QLabel {
 public:
  CopyStatus() {
    auto* effect = new QGraphicsOpacityEffect(this);
    effect->setOpacity(1.);
    setGraphicsEffect(effect);
    pulse.setDuration(220);
    pulse.setStartValue(.55);
    pulse.setEndValue(1.);
    connect(&pulse,&QVariantAnimation::valueChanged,effect,[effect](const QVariant& v) {
      effect->setOpacity(v.toReal());
    });
  }
  void copy(const QString& text) {
    if (text.isEmpty()) return;
    QApplication::clipboard()->setText(text);
    setText(QObject::tr("Copied to clipboard"));
    pulse.stop();
    pulse.start();
  }
 private:
  QVariantAnimation pulse;
};
class WordTiles final : public QWidget {
public:
 explicit WordTiles(CopyStatus* status,QWidget* owner) : owner_(owner), status_(status), flow_(new FlowLayout(this, 4, 5)) {}
 bool restore() {
   if (!owner_ || owner_->property("bigBangSplitSource")!=owner_->property("bigBangLines")) return false;
   const auto saved=owner_->property("bigBangSplitTokens").toStringList();
   if (saved.isEmpty() || saved.size()%2) return false;
   for (int n=0;n<saved.size();n+=2) addCell(saved[n],saved[n+1]);
   return true;
 }
 int count() const { return cells_.size(); }
 void reveal() {
   if (!isVisible() || cells_.isEmpty()) return;
   flow_->activate();
   auto* effect = new WordBurst(this);
   setGraphicsEffect(effect);
   auto* anim = new QVariantAnimation(this);
   anim->setDuration(830);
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
     QStringList saved;
     for (auto& cell : cells_) { cell.button->show(); saved << cell.text << cell.separator; }
     if (owner_) {
       owner_->setProperty("bigBangSplitSource",owner_->property("bigBangLines"));
       owner_->setProperty("bigBangSplitTokens",saved);
     }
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
 QPointer<QWidget> owner_;
 QVector<Cell> cells_;
 CopyStatus* status_;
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
     status_->copy(text);
   }
 }
};
class PhraseChip final : public QPushButton {
public:
  PhraseChip(const QString& phrase, QWidget* parent) : QPushButton(phrase, parent) {
    setAccessibleName(phrase);
  }

  QSize sizeHint() const override {
    const int available = std::max(36, parentWidget()->width() - 8);
    const auto natural = QPushButton::sizeHint();
    if (natural.width() <= available && !text().contains(u'\n')) return natural;
    const auto bounds = fontMetrics().boundingRect(QRect(0, 0, available - 20, 0), wrap_flags, text());
    return {available, std::max(natural.height(), bounds.height() + 10)};
  }

  QSize minimumSizeHint() const override { return {36, fontMetrics().height() + 10}; }

protected:
  void paintEvent(QPaintEvent*) override {
    QStylePainter painter(this);
    QStyleOptionButton option;
    initStyleOption(&option);
    option.text.clear();
    painter.drawControl(QStyle::CE_PushButton, option);
    painter.drawItemText(rect().adjusted(10, 4, -10, -4), wrap_flags,
                         palette(), isEnabled(), text(), QPalette::ButtonText);
  }

private:
  static constexpr int wrap_flags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWrapAnywhere;
};

class PhraseShelf final : public QWidget {
public:
  explicit PhraseShelf(bool global, CopyStatus* status, QWidget* parent) : QWidget(parent), global_(global), status_(status) {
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
  void resizeEvent(QResizeEvent* event) override {
    QWidget::resizeEvent(event);
    if (event->size().width() == event->oldSize().width()) return;
    QTimer::singleShot(0, this, [this] {
      for (int i = 0; i < flow_->count(); ++i) flow_->itemAt(i)->widget()->updateGeometry();
      flow_->invalidate();
      tiles_.updateGeometry();
    });
  }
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
      auto* chip = new PhraseChip(text, &tiles_);
      chip->setToolTip(text);
      chip->setFocusPolicy(Qt::NoFocus);
      flow_->addWidget(chip);
      chip->show();
      connect(chip, &QPushButton::clicked, this, [this,text] { status_->copy(text); });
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
  CopyStatus* status_;
  QPointer<QWidget> owner_;
  QWidget tiles_;
  QLineEdit* entry_{};
  QPushButton* add_{};
  FlowLayout* flow_;
};

class BigBangDock final : public QDockWidget {
public:
  void setVisible(bool visible) override {
    if (visible && property("floatOnFirstOpen").toBool()) return;
    QDockWidget::setVisible(visible);
  }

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
    status = new CopyStatus;
    status->setObjectName("bigBangStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    setFocusPolicy(Qt::StrongFocus);
    auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape),this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape,&QShortcut::activated,this,&QWidget::hide);
    auto section = [&](const char* title, QWidget* body, const char* key) {
      auto* header = new SectionDisclosure;
      header->setText(QObject::tr(title));
      header->setProperty("sourceTitle", title);
      header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
      header->setAutoRaise(true);
      header->setCheckable(true);
      const QString setting = QStringLiteral("studio/bigBangSections/") + QLatin1String(key);
      auto display = [body](bool on) {
        body->setVisible(on);
      };
      const bool is_result = QByteArray(key)=="words";
      if (is_result) {result_header=header;header->setObjectName("bigBangResultHeader");}
      header->setChecked(is_result || app_settings().value(setting, true).toBool());
      display(header->isChecked());
      connect(header, &QToolButton::toggled, body, [display, setting, is_result](bool expanded) {
        display(expanded);
        if (!is_result) app_settings().setValue(setting, expanded);
      });
      if (is_result) {
        auto* row = new QHBoxLayout;
        row->addWidget(header);
        row->addStretch();
        retry = new QPushButton(panel);
        retry->setObjectName("bigBangRetry");
        row->addWidget(retry);
        layout->addLayout(row);
        connect(retry, &QPushButton::clicked, this, [this, parent] {
          if (current && !current->property("bigBangRecognizing").toBool())
            show_ocr_clipboard(parent, current->property("bigBangRetryImage").value<QImage>(), document_title, current);
        });
      } else {
        layout->addWidget(header);
      }
      layout->addWidget(body);
    };
    auto* result = new QWidget;
    result_layout = new QVBoxLayout(result);
    result_layout->setContentsMargins(0, 0, 0, 4);
    all = new QPushButton(QObject::tr("Copy all"));
    result_layout->addWidget(all, 0, Qt::AlignRight);
    connect(all, &QPushButton::clicked, this, [this] {
      if (current) {
        status->copy(current->property("bigBangLines").toStringList().join('\n'));
      }
    });
    section(QT_TRANSLATE_NOOP("QObject", "Recognized words"), result, "words");
    for (bool global : {false,true}) {
      auto* line = new QFrame;
      line->setFrameShape(QFrame::HLine);
      layout->addSpacing(4);
      layout->addWidget(line);
      auto* shelf = new PhraseShelf(global, status, panel);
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
    words = new WordTiles(status,current);
    result_layout->insertWidget(0, words);
    const QStringList lines = current ? current->property("bigBangLines").toStringList() : QStringList{};
    if (!lines.isEmpty() && !words->restore()) for (const auto& line : lines) words->appendLine(line);
    const auto message = current ? current->property("bigBangStatus").toString() : QString();
    const bool zh = LocalizationManager::instance().current_language().startsWith("zh");
    QString label = message;
    if (!lines.isEmpty()) label = (zh ? QStringLiteral("识别完成 · %1 个词块") : QStringLiteral("Ready · %1 words")).arg(words->count());
    else if (label.isEmpty()) label = zh ? QStringLiteral("等待识别") : QStringLiteral("Ready to scan");
    status->setText(label);
    const bool recognizing = current && current->property("bigBangRecognizing").toBool();
    retry->setEnabled(current && !recognizing && !current->property("bigBangRetryImage").value<QImage>().isNull());
    retry->setText(recognizing ? (zh ? QStringLiteral("识别中…") : QStringLiteral("Recognizing…"))
                              : (zh ? QStringLiteral("重新识别") : QStringLiteral("Recognize again")));
    schedule_fit();
    if (animate && !lines.isEmpty())
      QTimer::singleShot(0,words,[tiles=words] { tiles->reveal(); });
    all->setEnabled(!lines.isEmpty());
  }
  void keyPressEvent(QKeyEvent* event) override {
    if(event->key()==Qt::Key_Escape){hide();event->accept();return;}
    QDockWidget::keyPressEvent(event);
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
      if (!isVisible() || !isFloating() || !widget()->isVisible() ||
          (current && current->property("bigBangRecognizing").toBool())) return;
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
      scroll->setVerticalScrollBarPolicy(h>available ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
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
  CopyStatus* status{};
  WordTiles* words{};
  QVBoxLayout* result_layout{};
  QPushButton* all{};
  QPushButton* retry{};
  QToolButton* result_header{};
  PhraseShelf* local{};
};
}  // namespace

QDockWidget* create_big_bang_dock(QMainWindow* window) {
  auto* dock = new BigBangDock(window);
  window->addDockWidget(Qt::RightDockWidgetArea, dock);
  dock->setProperty("floatOnFirstOpen",true);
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
  if (!image.isNull()) {
    owner->setProperty("bigBangRetryImage", image);
    owner->setProperty("bigBangRecognizing",true);
    owner->setProperty("bigBangStatus", QObject::tr("Recognizing text…"));
    owner->setProperty("bigBangLines", QStringList{});
  }
  dock->result_header->setChecked(true);
  dock->bind(owner, title);
  if(dock->property("floatOnFirstOpen").toBool()){dock->setProperty("floatOnFirstOpen",false);dock->setFloating(true);}
  dock->show();
  dock->raise();
  if (dock->isFloating()) dock->activateWindow();
  dock->setFocus(Qt::OtherFocusReason);
  if (image.isNull()) return;
  const auto request = owner->property("bigBangRequest").toULongLong() + 1;
  owner->setProperty("bigBangRequest", request);
  struct Output {
    QString error;
    QStringList lines;
  };
  auto out = std::make_shared<Output>();
#ifndef Q_OS_MACOS
  const auto choice = resolve_ocr_choice({}, {}, &out->error);
  if (!choice.engine) {
    owner->setProperty("bigBangRecognizing",false);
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
    owner->setProperty("bigBangRecognizing",false);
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
