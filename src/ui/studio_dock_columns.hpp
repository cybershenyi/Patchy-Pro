#pragma once

#include "ui/app_settings.hpp"
#include <QDockWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>
#include <QToolButton>
#include <algorithm>

namespace patchy::ui {

// Follow the current Qt layout, including tab groups. A panel moved by the
// user belongs to the column it actually occupies, regardless of its tool.
class StudioDockColumns final : public QObject {
public:
  StudioDockColumns(QMainWindow *window, QDockWidget *character,
                    QDockWidget *paragraph)
      : QObject(window), window_(window), character_(character),
        paragraph_(paragraph) {
    refresh_.setSingleShot(true);
    connect(&refresh_, &QTimer::timeout, this, [this] { refreshHeaders(); });
    for (auto *d : window_->findChildren<QDockWidget *>(
             QString(), Qt::FindDirectChildrenOnly)) {
      if (!d->objectName().startsWith("studio.") && d != character &&
          d != paragraph && d->objectName() != "customActionsDock")
        continue;
      panels_.append(d);
      auto *title = new QWidget(d);
      auto *row = new QHBoxLayout(title);
      row->setContentsMargins(3, 0, 3, 0);
      row->setSpacing(2);
      auto *name = new QLabel(d->windowTitle(), title);
      name->setAttribute(Qt::WA_TransparentForMouseEvents);
      connect(d, &QWidget::windowTitleChanged, name, &QLabel::setText);
      row->addWidget(name, 1);
      auto button = [&](QString text) {
        auto *b = new QToolButton(title);
        b->setText(text);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(20, 20);
        row->addWidget(b);
        return b;
      };
      auto *detach = button(QStringLiteral("▣"));
      auto *close = button(QStringLiteral("×"));
      auto *fold = button(QStringLiteral("»"));
      detach->setAccessibleName(QStringLiteral("浮动或停靠"));
      close->setAccessibleName(QStringLiteral("关闭"));
      fold->setAccessibleName(QStringLiteral("收起或展开这一列"));
      fold->setObjectName("studioColumnFold");
      connect(detach, &QToolButton::clicked, d,
              [d] { d->setFloating(!d->isFloating()); });
      connect(close, &QToolButton::clicked, d, &QWidget::close);
      connect(fold, &QToolButton::clicked, this, [this, d] { toggle(d); });
      d->setTitleBarWidget(title);
      d->setMinimumWidth(minWidth);
      if (d == character || d == paragraph)
        capHeight(d);
      connect(d, &QDockWidget::dockLocationChanged, this,
              [this, d, previous = window_->dockWidgetArea(d)](
                  Qt::DockWidgetArea area) mutable {
                if (previous == area)
                  return;
                previous = area;
                if (area == Qt::LeftDockWidgetArea ||
                    area == Qt::RightDockWidgetArea)
                  QTimer::singleShot(0, d, [this, d] {
                    if (!d->isHidden() && !d->isFloating() && !collapsed(d))
                      window_->resizeDocks({d}, {preferredWidth},
                                           Qt::Horizontal);
                  });
              });
      connect(d, &QDockWidget::topLevelChanged, this, [d](bool floating) {
        if (floating && !collapsed(d))
          d->resize(std::max(preferredWidth, d->minimumSizeHint().width()),
                    std::min({d->height(), d->maximumHeight(), 500}));
      });
      d->installEventFilter(this);
    }
    refresh_.start(0);
  }
  void restoreCollapsed() {
    for (auto *d : panels_) {
      auto saved = app_settings().value(key(d)).toStringList();
      if (!d->isHidden() && !saved.isEmpty())
        setCollapsed(d, saved);
    }
  }

protected:
  bool eventFilter(QObject *, QEvent *e) override {
    switch (e->type()) {
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::Show:
    case QEvent::Hide:
    case QEvent::LayoutRequest:
      if (!refresh_.isActive())
        refresh_.start(0);
      break;
    default:
      break;
    }
    return false;
  }

private:
  static constexpr int minWidth = 280, preferredWidth = 280;
  static QString key(QDockWidget *d) {
    return "studio/fold5/" + d->objectName();
  }
  static bool collapsed(QDockWidget *d) {
    return !d->property("foldMembers").toStringList().isEmpty();
  }
  static void capHeight(QDockWidget *d) {
    if (d->widget())
      d->setMaximumHeight(d->widget()->sizeHint().height() + 28);
  }
  bool onScreen(QDockWidget *d) const {
    return d->isVisible() && !d->isFloating() &&
           d->geometry().intersects(window_->rect());
  }
  bool sameColumn(QDockWidget *a, QDockWidget *b) const {
    return window_->dockWidgetArea(a) == window_->dockWidgetArea(b) &&
           std::abs(a->x() - b->x()) < 5 &&
           std::abs(a->width() - b->width()) < 5;
  }
  void refreshHeaders() {
    for (auto *d : panels_) {
      if (!d->isVisible())
        continue;
      if ((d == character_ || d == paragraph_) && !collapsed(d))
        capHeight(d);
      auto *fold =
          d->titleBarWidget()->findChild<QToolButton *>("studioColumnFold");
      bool top = onScreen(d);
      for (auto *other : panels_)
        if (onScreen(other) && sameColumn(d, other) && other->y() < d->y() - 3)
          top = false;
      fold->setVisible(top || collapsed(d));
    }
  }
  void setCollapsed(QDockWidget *d, const QStringList &members) {
    d->setProperty("foldMembers", members);
    for (auto *p : panels_)
      if (p != d && members.contains(p->objectName()))
        p->hide();
    auto *bar = d->titleBarWidget();
    for (auto *w :
         bar->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
      w->setVisible(w->objectName() == "studioColumnFold");
    bar->findChild<QToolButton *>("studioColumnFold")
        ->setText(QStringLiteral("«"));
    d->widget()->hide();
    d->setFixedWidth(30);
    window_->resizeDocks({d}, {30}, Qt::Horizontal);
  }
  void toggle(QDockWidget *d) {
    auto members = d->property("foldMembers").toStringList();
    if (members.isEmpty()) {
      QStringList active;
      for (auto *p : panels_) {
        if (!onScreen(p) || !sameColumn(d, p))
          continue;
        active.append(p->objectName());
        members.append(p->objectName());
        for (auto *tab : window_->tabifiedDockWidgets(p))
          if (!tab->isHidden())
            members.append(tab->objectName());
      }
      members.removeDuplicates();
      if (members.isEmpty())
        return;
      d->setProperty("expandedWidth", d->width());
      app_settings().setValue(key(d), members);
      app_settings().setValue(key(d) + "/active", active);
      setCollapsed(d, members);
    } else {
      const auto active =
          app_settings().value(key(d) + "/active").toStringList();
      app_settings().remove(key(d));
      d->setProperty("foldMembers", QStringList{});
      d->setMaximumWidth(QWIDGETSIZE_MAX);
      d->setMinimumWidth(minWidth);
      for (auto *w : d->titleBarWidget()->findChildren<QWidget *>(
               QString(), Qt::FindDirectChildrenOnly))
        w->show();
      d->titleBarWidget()
          ->findChild<QToolButton *>("studioColumnFold")
          ->setText(QStringLiteral("»"));
      d->widget()->show();
      for (auto *p : panels_)
        if (members.contains(p->objectName()))
          p->show();
      for (auto *p : panels_)
        if (active.contains(p->objectName()))
          p->raise();
      d->raise();
      window_->resizeDocks(
          {d}, {std::max(preferredWidth, d->property("expandedWidth").toInt())},
          Qt::Horizontal);
    }
    refreshHeaders();
  }
  QMainWindow *window_;
  QDockWidget *character_, *paragraph_;
  QList<QDockWidget *> panels_;
  QTimer refresh_;
};
} // namespace patchy::ui
