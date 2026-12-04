#include "ui/welcome_release_notes.hpp"
#include "ui/localization.hpp"
#include "ui/theme_qss.hpp"
#include "ui/ui_text_size.hpp"
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QRegularExpression>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVersionNumber>
#include <algorithm>

namespace patchy::ui {
namespace {
const QString notes_root = QStringLiteral(":/patchy/release-notes/");
QToolButton* disclosure(QWidget* parent, const QString& name) {
  auto* button = new QToolButton(parent);
  button->setObjectName(name);
  button->setAutoRaise(true);
  button->setCheckable(true);
  button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  button->setArrowType(Qt::RightArrow);
  QObject::connect(button, &QToolButton::toggled, button, [button](bool open) {
    button->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
  });
  return button;
}
QString release_text(const QString& version) {
  QFile file(notes_root + version + ".md");
  if (!file.open(QIODevice::ReadOnly)) return {};
  auto markdown = QString::fromUtf8(file.readAll());
  // Illustrations are available in the online releases.
  markdown.remove(QRegularExpression(QStringLiteral(R"(!\[[^\]]*\]\([^)]*\))")));
  return markdown.trimmed();
}
QString highlights(const QString& markdown) {
  QStringList sections;
  for (const auto& line : markdown.split('\n')) {
    if (line.startsWith("## ")) sections.append(line.mid(3));
    if (sections.size() == 2) break;
  }
  return sections.join(QStringLiteral(" · "));
}
void add_reader(QVBoxLayout* layout, QToolButton* toggle, const QString& markdown) {
  auto* view = new QTextBrowser(toggle->parentWidget());
  view->setOpenLinks(false);
  QObject::connect(view, &QTextBrowser::anchorClicked, view, [](const QUrl& url) {
    if (url.scheme() == "https") QDesktopServices::openUrl(url);
  });
  view->setFixedHeight(ui_text_length(170));
  view->hide();
  layout->addWidget(view);
  QObject::connect(toggle, &QToolButton::toggled, view, [view, markdown](bool open) {
    if (open && view->document()->isEmpty()) view->setMarkdown(markdown);
    view->setVisible(open);
  });
}
}  // namespace

WelcomeReleaseNotes::WelcomeReleaseNotes(QWidget* parent) : QFrame(parent) {
  setObjectName("welcomeReleaseNotes");
  setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
  setMaximumWidth(ui_text_length(420));
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(8,6,8,6);
  layout->setSpacing(4);
  QStringList versions = QDir(notes_root).entryList({"*.md"}, QDir::Files);
  for (auto& file : versions) file.chop(3);
  std::sort(versions.begin(), versions.end(), [](const QString& a, const QString& b) {
    return QVersionNumber::fromString(a) > QVersionNumber::fromString(b);
  });
  if (versions.isEmpty()) return;
  const auto current = versions.takeFirst();
  const auto markdown = release_text(current);
  auto* title = new QLabel(this);
  title->setObjectName("welcomeReleaseTitle");
  auto font = title->font();
  font.setBold(true);
  title->setFont(font);
  auto* summary = new QLabel(this);
  summary->setObjectName("welcomeReleaseSummary");
  summary->setWordWrap(true);
  layout->addWidget(title);
  layout->addWidget(summary);
  auto* details = disclosure(this, "welcomeReleaseDetails");
  layout->addWidget(details, 0, Qt::AlignLeft);
  add_reader(layout, details, markdown);
  auto* history = disclosure(this, "welcomeReleaseHistory");
  layout->addWidget(history, 0, Qt::AlignLeft);
  auto* previous = new QWidget(this);
  previous->setObjectName("welcomeReleaseHistoryList");
  auto* list = new QVBoxLayout(previous);
  list->setContentsMargins(12,2,0,2);
  const auto recent = versions.mid(0,5);
  for (const auto& version : recent) {
    const auto note = release_text(version);
    auto* link = disclosure(previous, "welcomePastRelease");
    link->setText(version);
    list->addWidget(link, 0, Qt::AlignLeft);
    auto* excerpt = new QLabel(highlights(note), previous);
    excerpt->setWordWrap(true);
    list->addWidget(excerpt);
    add_reader(list, link, note);
  }
  previous->hide();
  layout->addWidget(previous);
  connect(history, &QToolButton::toggled, previous, &QWidget::setVisible);
  auto* github = new QLabel(this);
  github->setObjectName("welcomeReleaseGitHub");
  github->setOpenExternalLinks(true);
  github->setTextInteractionFlags(Qt::TextBrowserInteraction);
  layout->addWidget(github);
  QStringList abstracts;
  for (const auto& line : markdown.split('\n'))
    if (line.startsWith("> ")) abstracts.append(line.mid(2));
  const auto fallback = highlights(markdown);
  update_text_ = [=] {
    const bool zh = LocalizationManager::instance().current_language().startsWith("zh");
    title->setText((zh ? QStringLiteral("本次更新") : QStringLiteral("What’s new")) + "   " + current);
    summary->setText(abstracts.value(zh ? 0 : 1, fallback));
    details->setText(zh ? QStringLiteral("本版详情") : QStringLiteral("Release details"));
    history->setText((zh ? QStringLiteral("近期版本（%1）") : QStringLiteral("Recent releases (%1)")).arg(recent.size()));
    set_themed_label_text(*github, QStringLiteral("<a style='color:@link_text' href=\"https://github.com/ikun2027/Patchy-Pro/releases\">%1</a>")
      .arg(zh ? QStringLiteral("在 GitHub 查看更多更新") : QStringLiteral("More releases on GitHub")));
  };
  retranslate();
}
void WelcomeReleaseNotes::retranslate() {
  if (update_text_) update_text_();
}
}  // namespace patchy::ui
