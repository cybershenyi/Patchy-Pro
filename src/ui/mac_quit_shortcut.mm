#import <AppKit/AppKit.h>

#include "ui/hotkey_registry.hpp"
#include "ui/canvas_widget.hpp"
#include <QAction>
#include <QApplication>
#include <QWidget>

namespace patchy::ui {
// AppKit checks the application-menu Quit equivalent before Qt shortcut dispatch.
void install_canvas_quit_dispatch(QWidget* owner, HotkeyRegistry& registry) {
  id monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* event) {
    const auto mods = event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl |
                                              NSEventModifierFlagOption | NSEventModifierFlagShift);
    if (mods != NSEventModifierFlagCommand || ![event.charactersIgnoringModifiers.lowercaseString isEqualToString:@"q"] ||
        QApplication::activePopupWidget() || QApplication::activeModalWidget() ||
        QApplication::activeWindow() != owner) return event;
    auto* focus = QApplication::focusWidget();
    if (!qobject_cast<CanvasWidget*>(focus)) return event;
    const QKeySequence key(Qt::CTRL | Qt::Key_Q);
    for (const auto& command : registry.commands()) {
      auto* action = command.action.data();
      if (!action || !action->shortcuts().contains(key)) continue;
      if (command.id == QStringLiteral("file.quit")) return event;
      if (!event.isARepeat && action->isEnabled()) action->trigger();
      return nil;
    }
    return nil; // Explicitly unbound.
  }];
  QObject::connect(owner, &QObject::destroyed, [monitor] { [NSEvent removeMonitor:monitor]; });
}
} // namespace patchy::ui
