#include "ui/ocr_clipboard.hpp"
#include "ui/ocr_recognition.hpp"
#include "ui/options_flow_layout.hpp"
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QLabel>
#include <QMenu>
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
} // namespace
void show_ocr_clipboard(QWidget *parent, QImage image, const QString &title) {
  auto *dialog = new QDialog(parent, Qt::Tool);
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
  auto *list = new QWidget;
  auto *rows = new QVBoxLayout(list);
  rows->setContentsMargins(0, 0, 0, 0);
  rows->setAlignment(Qt::AlignTop);
  scroll->setWidget(list);
  layout->addWidget(scroll);
  auto *all = new QPushButton(QObject::tr("Copy all"));
  all->setEnabled(false);
  layout->addWidget(all, 0, Qt::AlignRight);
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
    status->setText(
        QObject::tr("Click a line to copy it. Right-click to select words."));
    for (const auto &text : out->lines) {
      auto *b = new QPushButton(list);
      // A wrapping label keeps long lines readable while the button stays
      // keyboard accessible.
      auto *box = new QVBoxLayout(b);
      box->setContentsMargins(10, 6, 10, 6);
      auto *label = new QLabel(text, b);
      label->setTextFormat(Qt::PlainText);
      label->setWordWrap(true);
      label->setAttribute(Qt::WA_TransparentForMouseEvents);
      box->addWidget(label);
      b->setAccessibleName(text);
      b->setContextMenuPolicy(Qt::CustomContextMenu);
      rows->addWidget(b);
      QObject::connect(b, &QPushButton::clicked, dialog, [=] {
        QApplication::clipboard()->setText(text);
        status->setText(QObject::tr("Copied"));
      });
      QObject::connect(
          b, &QWidget::customContextMenuRequested, dialog, [=](QPoint pos) {
            QMenu menu(b);
            auto *action = menu.addAction(QObject::tr("Split and copy"));
            if (menu.exec(b->mapToGlobal(pos)) == action)
              explode(dialog, text);
          });
    }
    all->setEnabled(true);
    QObject::connect(all, &QPushButton::clicked, dialog, [=] {
      QApplication::clipboard()->setText(out->lines.join('\n'));
      status->setText(QObject::tr("Copied"));
    });
  });
  QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
  worker->start();
}
} // namespace patchy::ui
