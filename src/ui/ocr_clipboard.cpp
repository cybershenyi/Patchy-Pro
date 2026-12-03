#include "ui/studio_controls.hpp"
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
void explode(QWidget *parent, const QString &text) {
  auto *dlg = new QDialog(parent, Qt::Tool);
  studio_dialog_title(dlg);
  dlg->setAttribute(Qt::WA_DeleteOnClose);
  dlg->setWindowTitle(QObject::tr("Split and copy"));
  auto *layout = new QVBoxLayout(dlg);
  auto *original = new QLabel(text);
  original->setTextFormat(Qt::PlainText);
  original->setWordWrap(true);
  layout->addWidget(original);
  auto *scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  layout->addWidget(scroll, 1);
  auto *bar = new QHBoxLayout;
  layout->addLayout(bar);
  auto *chars = new QPushButton(QObject::tr("By character"));
  chars->setCheckable(true);
  auto *copy = new QPushButton(QObject::tr("Copy selected"));
  bar->addWidget(chars);
  bar->addStretch();
  bar->addWidget(copy);
  const auto rebuild = [=] {
    auto *host = new QWidget;
    auto *flow = new FlowLayout(host, 5, 5);
    const auto tokens = split_tokens(text, chars->isChecked());
    for (qsizetype i = 0; i < tokens.size(); ++i) {
      if (tokens[i].trimmed().isEmpty())
        continue;
      auto *b = new QPushButton(
          QString(tokens[i]).replace(QString("&"), QString("&&")), host);
      b->setCheckable(true);
      b->setProperty("index", i);
      flow->addWidget(b);
      QObject::connect(b, &QPushButton::toggled, host, [=] {
        bool selected = false;
        for (auto *item : host->findChildren<QPushButton *>())
          selected |= item->isChecked();
        copy->setEnabled(selected);
      });
    }
    host->setProperty("tokens", tokens);
    scroll->setWidget(host);
    copy->setEnabled(false);
  };
  QObject::connect(chars, &QPushButton::toggled, dlg, rebuild);
  QObject::connect(copy, &QPushButton::clicked, dlg, [=] {
    const auto tokens = scroll->widget()->property("tokens").toStringList();
    QString output;
    int previous = -1;
    for (auto *item : scroll->widget()->findChildren<QPushButton *>())
      if (item->isChecked()) {
        const int i = item->property("index").toInt();
        if (previous >= 0 && i > previous + 1) {
          const auto gap = tokens.mid(previous + 1, i - previous - 1).join("");
          if (gap.trimmed().isEmpty())
            output += gap;
        }
        output += tokens[i];
        previous = i;
      }
    if (!output.isEmpty())
      QApplication::clipboard()->setText(output);
    dlg->close();
  });
  rebuild();
  dlg->resize(380, 250);
  dlg->show();
}
class WordTiles final : public QWidget {
public:
 explicit WordTiles(QLabel* status) : status_(status), flow_(new FlowLayout(this, 4, 5)) {}
 void appendLine(const QString& line) {
   if (!cells_.isEmpty()) pending_ += QLatin1Char('\n');
   for (const auto& token : split_tokens(line, false)) {
     if (token.trimmed().isEmpty()) {
       pending_ += token;
       continue;
     }
     const int index = cells_.size();
     auto* button = new QPushButton(QString(token).replace("&", "&&"), this);
     button->setCheckable(true);
     button->setProperty("ocrIndex", index);
     cells_.push_back({button, token, pending_});
     pending_.clear();
     flow_->addWidget(button);
     button->installEventFilter(this);
     connect(button, &QPushButton::clicked, this, [this, index] {
       begin(index);
       copy();
     });
     button->setContextMenuPolicy(Qt::CustomContextMenu);
     connect(button, &QWidget::customContextMenuRequested, this, [=, this](QPoint pos) {
       QMenu menu(button);
       auto* split = menu.addAction(QObject::tr("Split and copy"));
       if (menu.exec(button->mapToGlobal(pos)) == split) explode(window(), line);
     });
   }
 }

protected:
 bool eventFilter(QObject* target, QEvent* event) override {
   auto* button = qobject_cast<QPushButton*>(target);
   if (!button) return false;
   if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
     auto* mouse = static_cast<QMouseEvent*>(event);
     if (mouse->button() != Qt::LeftButton) return false;
     begin(button->property("ocrIndex").toInt());
     last_point_ = mapFromGlobal(mouse->globalPosition().toPoint());
     drag_ = true;
     button->grabMouse();
     return true;
   }
   if (drag_ && (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease)) {
     auto* mouse = static_cast<QMouseEvent*>(event);
     const auto point = mapFromGlobal(mouse->globalPosition().toPoint());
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
 void copy() {
   QString text;
   for (const auto& cell : cells_)
     if (cell.button->isChecked()) {
       if (!text.isEmpty()) text += cell.separator;
       text += cell.text;
     }
   if (!text.isEmpty()) {
     QApplication::clipboard()->setText(text);
     status_->setText(QObject::tr("Copied to clipboard"));
   }
 }
};
}  // namespace
void show_ocr_clipboard(QWidget* parent, QImage image, const QString& title) {
  auto *dialog = new QDialog(parent, Qt::Tool);
  studio_dialog_title(dialog);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(QObject::tr("Recognized text") + " · " + title);
  auto *layout = new QVBoxLayout(dialog);
  layout->setSpacing(8);
  auto *status = new QLabel(QObject::tr("Recognizing text…"));
  status->setWordWrap(true);
  status->setTextFormat(Qt::PlainText);
  layout->addWidget(status);
  auto *scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  auto *list = new WordTiles(status);
  scroll->setWidget(list);
  layout->addWidget(scroll);
  auto *all = new QPushButton(QObject::tr("Copy all"));
  all->setEnabled(false);
  auto* footer=new QHBoxLayout;
  auto* credit=new QLabel(QObject::tr("Inspired by Smartisan BigBang"));
  auto small=credit->font();small.setPointSizeF(std::max(8.,small.pointSizeF()-2));credit->setFont(small);
  footer->addWidget(credit);footer->addStretch();footer->addWidget(all);layout->addLayout(footer);
  dialog->resize(370, 420);
  dialog->show();
  struct Output {
    QString error;
    QStringList lines;
  };
  auto out = std::make_shared<Output>();
#ifndef Q_OS_MACOS
  const auto choice = resolve_ocr_choice({}, {}, &out->error);
  if (!choice.engine) {
    status->setText(out->error);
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
  QObject::connect(worker, &QThread::finished, dialog, [=] {
    if (!out->error.isEmpty() || out->lines.isEmpty()) {
      status->setText(out->error.isEmpty() ? QObject::tr("No text found.")
                                           : out->error);
      return;
    }
    status->setText(QObject::tr("Click to copy. Drag across words to copy them together."));
    for (const auto& line:out->lines) list->appendLine(line);
    all->setEnabled(true);
    QObject::connect(all, &QPushButton::clicked, dialog, [=] {
      QApplication::clipboard()->setText(out->lines.join('\n'));
      status->setText(QObject::tr("Copied to clipboard"));
    });
  });
  QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
  worker->start();
}
} // namespace patchy::ui
