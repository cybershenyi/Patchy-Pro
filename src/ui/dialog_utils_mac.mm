#include "ui/studio_controls.hpp"
#include "ui/app_settings.hpp"
#include "ui/action_icons.hpp"
// macOS half of keep_dialog_above_parent_window (see dialog_utils.hpp).
//
// macOS has no Win32-style "owned window" z-order: a non-modal QDialog is an
// ordinary sibling window, so clicking the main window raises it OVER the open
// dialog. With the main window edit-locked while a preview dialog runs, the app
// then looks frozen. AppKit's native answer is the child-window relationship:
// [parent addChildWindow:child ordered:NSWindowAbove] makes the window server
// keep the child above its parent no matter which window is clicked, at every
// level of a dialog chain (main window -> Layer Style -> its color picker).

#include "ui/dialog_utils.hpp"

#include <QAction>
#include <QApplication>
#include <QPointer>
#include <QCursor>
#include <QDialog>
#include <QEvent>
#include <QGuiApplication>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <cmath>
#include "ui/export_card_motion.hpp"
#include "ui/localization.hpp"
#include "ui/theme_manager.hpp"
#include "ui/theme_palette.hpp"

// A separate, click-through view lets Core Animation move a single uploaded image
// while Qt is encoding the final export. It never replaces the editor's backing layer.
@interface PatchyLiftView : NSView
@end
@implementation PatchyLiftView
- (NSView*)hitTest:(NSPoint)point { return nil; }
@end

bool patchy::ui::animate_export_photo(QWidget* owner, const QPixmap& picture, QRectF from,
                                      QRectF to, QRectF source, int duration, ExportCardEffect effect) {
  const bool archive = effect == ExportCardEffect::Archive;
  const bool paired = archive || effect == ExportCardEffect::ArchiveReceipt;
  if (QGuiApplication::platformName()!=QStringLiteral("cocoa") || picture.isNull()) return false;
  NSView* parent = reinterpret_cast<NSView*>(owner->window()->winId());
  if (!parent.window || NSIsEmptyRect(parent.bounds)) return false;
  CGImageRef bitmap = picture.toImage().toCGImage();
  if (!bitmap) return false;
  auto* overlay = [[PatchyLiftView alloc] initWithFrame:parent.bounds];
  overlay.wantsLayer = YES;
  [parent addSubview:overlay positioned:NSWindowAbove relativeTo:nil];
  auto* root = overlay.layer;
  auto* photo = [CALayer layer];
  photo.name = archive ? @"patchy.export.archive" : @"patchy.export.lift";
  photo.contents = (id)bitmap;
  CGImageRelease(bitmap);
  photo.contentsGravity = kCAGravityResize;
  photo.shadowOpacity = .42;
  photo.shadowRadius = 10;
  photo.shadowOffset = CGSizeMake(0,-5);
  auto* positions = [NSMutableArray array];
  auto* sizes = [NSMutableArray array];
  auto* crops = [NSMutableArray array];
  auto* shadows = [NSMutableArray array];
  // Qt coordinates include the user's interface scale; AppKit points do not.
  const qreal pointsPerQtUnit = owner->window()->devicePixelRatioF() / parent.window.backingScaleFactor;
  auto* opacities = [NSMutableArray array];
  const QRectF normalized(source.x()/picture.width(),source.y()/picture.height(),
                          source.width()/picture.width(),source.height()/picture.height());
  const auto mix=[](QRectF a,QRectF b,double t){return QRectF(a.topLeft()*(1-t)+b.topLeft()*t,a.size()*(1-t)+b.size()*t);};
  const int sampleCount = paired ? 72 : 48;
  for (int i=0;i<=sampleCount;++i) {
    const double t=double(i)/sampleCount;
    const auto [rect, travel, elevation] = export_photo_frame(from,to,t,effect);
    const QPointF center = rect.center()*pointsPerQtUnit;
    const auto bounds=CGRectMake(0,0,rect.width()*pointsPerQtUnit,rect.height()*pointsPerQtUnit);
    const CGFloat y = overlay.isFlipped ? NSMinY(overlay.bounds)+center.y() : NSMaxY(overlay.bounds)-center.y();
    [positions addObject:[NSValue valueWithPoint:NSMakePoint(NSMinX(overlay.bounds)+center.x(),y)]];
    [opacities addObject:@(.42*elevation)];
    [sizes addObject:[NSValue valueWithRect:bounds]];
    const auto crop=mix(normalized,QRectF(0,0,1,1),travel);
    [crops addObject:[NSValue valueWithRect:NSMakeRect(crop.x(),crop.y(),crop.width(),crop.height())]];
    CGPathRef path=CGPathCreateWithRect(bounds,nullptr);
    [shadows addObject:(id)path];
    CGPathRelease(path);
  }
  [CATransaction begin];
  [CATransaction setDisableActions:YES];
  photo.position=[[positions lastObject] pointValue];
  photo.bounds=[[sizes lastObject] rectValue];
  photo.shadowPath=(CGPathRef)[shadows lastObject];
  if (archive) photo.shadowOpacity = 0.f;
  [root addSublayer:photo];
  for (NSString* key in @[@"position",@"bounds",@"contentsRect",@"shadowPath",@"shadowOpacity"]) {
    CAKeyframeAnimation* animation=[CAKeyframeAnimation animationWithKeyPath:key];
    animation.values=([key isEqual:@"position"] ? positions : [key isEqual:@"bounds"] ? sizes :
                      [key isEqual:@"contentsRect"] ? crops : [key isEqual:@"shadowOpacity"] ? opacities : shadows);
    animation.duration=duration/1000.;
    [photo addAnimation:animation forKey:key];
  }
  [CATransaction commit];
  if (!paired) [CATransaction flush];
  QObject::connect(owner,&QObject::destroyed,[overlay]{[overlay removeFromSuperview];[overlay release];});
  return true;
}

API_AVAILABLE(macos(14.0))
@interface PatchyExportFrames : NSObject {
@public
  std::function<bool(double)> frame;
}
- (void)tick:(CADisplayLink*)link;
@end

@implementation PatchyExportFrames
- (void)tick:(CADisplayLink*)link {
  if (!frame(link.targetTimestamp)) [link invalidate];
}
@end

bool patchy::ui::follow_export_display(QWidget* owner,std::function<bool(double)> frame) {
  if (@available(macOS 14.0, *)) {
    if (QGuiApplication::platformName()!=QStringLiteral("cocoa")) return false;
    auto* view=reinterpret_cast<NSView*>(owner->window()->winId());
    if (!view.window.screen) return false;
    auto* target=[[[PatchyExportFrames alloc] init] autorelease];
    target->frame=[guard=QPointer<QWidget>(owner),frame=std::move(frame)](double t) {
      return guard && frame(t);
    };
    auto* link=[view displayLinkWithTarget:target selector:@selector(tick:)];
    const float hz=MAX(1,view.window.screen.maximumFramesPerSecond);
    link.preferredFrameRateRange=CAFrameRateRangeMake(MIN(60.f,hz),hz,hz);
    [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    // Keep the link valid for disconnect even when its final frame invalidated it earlier.
    [link retain];
    QObject::connect(owner,&QObject::destroyed,[link]{[link invalidate]; [link release];});
    return true;
  }
  return false;
}

// The traffic lights can live in a frame view as large as the entire window.
// Give the tint its own title-height frame and clip every fill to the chrome.
@interface PatchyTitleBackground : NSView
@end
@implementation PatchyTitleBackground
- (NSView*)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirty {
  const NSRect frame = [self convertRect:self.bounds toView:nil];
  const CGFloat contentTop = NSMaxY(self.window.contentLayoutRect);
  const CGFloat bottom = MAX(NSMinY(frame), contentTop);
  if (NSMaxY(frame) <= bottom) return;
  const NSRect band = NSMakeRect(NSMinX(frame), bottom, NSWidth(frame), NSMaxY(frame) - bottom);
  const NSRect paint = NSIntersectionRect(dirty, [self convertRect:band fromView:nil]);
  const auto& color = patchy::ui::theme().toolbar_bg;
  [[NSColor colorWithSRGBRed:color.redF() green:color.greenF() blue:color.blueF() alpha:1] setFill];
  NSRectFill(NSIntersectionRect(self.bounds, paint));
}
@end

@interface PatchyLocaleButton : NSButton
- (void)refreshLanguage;
@end
@implementation PatchyLocaleButton
- (void)refreshLanguage {
  bool chinese = patchy::ui::LocalizationManager::instance().current_language() == "zh_CN";
  self.title = chinese ? @"🇨🇳 简中" : @"🇺🇸 EN";
  [self setAccessibilityLabel:chinese ? @"简体中文" : @"English"];
  self.toolTip = chinese ? @"切换到 English" : @"Switch to 简体中文";
}
- (void)toggleLocale:(id)sender {
  auto& locale = patchy::ui::LocalizationManager::instance();
  locale.set_language(locale.current_language() == "zh_CN" ? "en" : "zh_CN");
  [self refreshLanguage];
}
@end

// Keeping the buttons in one accessory gives them a stable order across fullscreen changes.
@interface PatchyTitleControls : NSView {
@public
  QPointer<QWidget> owner;
}
- (void)refresh;
@end
@implementation PatchyTitleControls
- (instancetype)initWithFrame:(NSRect)frame {
  self = [super initWithFrame:frame];
  if (self) {
    auto* zoom=[[[NSPopUpButton alloc] initWithFrame:NSMakeRect(0,0,75,24) pullsDown:YES] autorelease];
    [zoom addItemWithTitle:@""]; zoom.identifier=@"patchy.title.zoom";
    for(int percent : {75,85,100,110,125,135,150,175,200,250,300}) {
      if(percent<patchy::ui::kMinGuiScalePercent || percent>patchy::ui::kMaxGuiScalePercent) continue;
      [zoom addItemWithTitle:[NSString stringWithFormat:@"%d%%",percent]];
      zoom.lastItem.tag=percent;
    }
    zoom.bezelStyle = NSBezelStyleRounded;
    zoom.showsBorderOnlyWhileMouseInside = YES;
    zoom.font = [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium];
    zoom.target=self; zoom.action=@selector(changeScale:); [self addSubview:zoom];
    auto* settings = [[[NSButton alloc] initWithFrame:NSMakeRect(77, 0, 34, 24)] autorelease];
    settings.identifier = @"patchy.title.settings";
    settings.bezelStyle = NSBezelStyleRounded;
    settings.showsBorderOnlyWhileMouseInside=YES;
    settings.imagePosition = NSImageOnly;
    settings.image = [NSImage imageWithSystemSymbolName:@"slider.horizontal.3" accessibilityDescription:nil];
    settings.target = self;
    settings.action = @selector(interfaceSettings:);
    [self addSubview:settings];
    auto* themeButton = [[[NSButton alloc] initWithFrame:NSMakeRect(114, 0, 34, 24)] autorelease];
    themeButton.identifier = @"patchy.title.theme";
    themeButton.bezelStyle = NSBezelStyleRounded;
    themeButton.showsBorderOnlyWhileMouseInside=YES;
    themeButton.imagePosition = NSImageOnly;
    themeButton.image = [NSImage imageWithSystemSymbolName:@"circle.lefthalf.filled" accessibilityDescription:nil];
    themeButton.target = self;
    themeButton.action = @selector(toggleTheme:);
    [self addSubview:themeButton];

    auto* locale = [[[PatchyLocaleButton alloc] initWithFrame:NSMakeRect(151, 0, 88, 24)] autorelease];
    locale.target = locale;
    locale.action = @selector(toggleLocale:);
    locale.bezelStyle = NSBezelStyleRounded;
    locale.showsBorderOnlyWhileMouseInside = YES;
    locale.imagePosition = NSNoImage;
    locale.font = [NSFont systemFontOfSize:12 weight:NSFontWeightMedium];
    [self addSubview:locale];
    [self refresh];
  }
  return self;
}
- (void)refresh {
  for (NSButton* button in self.subviews) {
    if ([button isKindOfClass:[NSPopUpButton class]]) {
      NSPopUpButton* zoom=(NSPopUpButton*)button;
      zoom.itemArray.firstObject.title=[NSString stringWithFormat:@"%d%%",patchy::ui::stored_gui_scale_percent()];
      [zoom synchronizeTitleAndSelectedItem];
    } else if ([button isKindOfClass:[PatchyLocaleButton class]]) {
      [(PatchyLocaleButton*)button refreshLanguage];
    } else if ([button.identifier isEqualToString:@"patchy.title.settings"]) {
      button.toolTip = patchy::ui::LocalizationManager::instance().current_language().startsWith("zh")
                          ? @"界面设置 · 缩放和工具外观" : @"Interface settings";
      [button setAccessibilityLabel:button.toolTip];
    } else {
      const bool dark = patchy::ui::active_color_scheme() == patchy::ui::ColorScheme::Dark;
      const bool chinese = patchy::ui::LocalizationManager::instance().current_language().startsWith("zh");
      button.toolTip = chinese ? (dark ? @"切换到浅色主题" : @"切换到深色主题")
                               : (dark ? @"Switch to light theme" : @"Switch to dark theme");
      [button setAccessibilityLabel:button.toolTip];
    }
  }
}
- (void)changeScale:(NSPopUpButton*)sender {
  if(sender.selectedTag>0) patchy::ui::StudioControls::instance().set_scale((int)sender.selectedTag);
  [self refresh];
}
- (void)interfaceSettings:(id)sender {
  if (owner) {
    if (auto* action = owner->findChild<QAction*>("studioInterfaceSettings"))
      QTimer::singleShot(0, action, &QAction::trigger);
  }
}
- (void)toggleTheme:(id)sender {
  using namespace patchy::ui;
  auto& themes = ThemeManager::instance();
  themes.set_preference(active_color_scheme() == ColorScheme::Dark ? ColorSchemePreference::Light
                                                                  : ColorSchemePreference::Dark, true);
}
@end

namespace patchy::ui {

namespace {

constexpr auto kDialogAnchorInstalledProperty = "patchy.macDialogAnchorInstalled";

// winId() is an NSView* only on the cocoa platform; under the offscreen test
// platform it is an opaque token that must never be dereferenced.
bool platform_is_cocoa() {
  static const bool is_cocoa =
      QGuiApplication::platformName().compare(QStringLiteral("cocoa"), Qt::CaseInsensitive) == 0;
  return is_cocoa;
}

NSWindow* ns_window_for_widget(QWidget* widget) {
  if (widget == nullptr) {
    return nil;
  }
  QWindow* handle = widget->windowHandle();
  if (handle == nullptr || handle->handle() == nullptr) {
    return nil;  // no native window (never created, or already torn down)
  }
  auto* view = reinterpret_cast<NSView*>(handle->winId());
  return view != nil ? view.window : nil;
}

// Attaches on Show and detaches on Hide/Close. The detach must happen before the
// window goes away: AppKit keeps ordering attached children with their parent even
// when hidden, which would flash closed dialogs back on screen.
class MacDialogChildWindowAnchor final : public QObject {
public:
  explicit MacDialogChildWindowAnchor(QDialog& dialog) : QObject(&dialog), dialog_(dialog) {}

protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    Q_UNUSED(watched);
    switch (event->type()) {
      case QEvent::Show:
        // The NSWindow exists but is not ordered on screen yet; attaching now would
        // order it in prematurely. Defer to the next event-loop turn (both exec_dialog
        // and run_non_modal_dialog enter an event loop right after show()).
        QTimer::singleShot(0, &dialog_, [this] { attach(); });
        break;
      case QEvent::Hide:
      case QEvent::Close:
        detach();
        break;
      default:
        break;
    }
    return QObject::eventFilter(watched, event);
  }

private:
  void attach() {
    if (!dialog_.isVisible()) {
      return;
    }
    NSWindow* child = ns_window_for_widget(&dialog_);
    if (child == nil || child.parentWindow != nil) {
      return;
    }
    QWidget* parent_widget = dialog_.parentWidget();
    if (const auto* handle = dialog_.windowHandle(); handle && handle->transientParent()) {
      for (auto* candidate : QApplication::topLevelWidgets()) {
        if (candidate->windowHandle() == handle->transientParent()) {
          parent_widget = candidate;
          break;
        }
      }
    }
    NSWindow* parent = ns_window_for_widget(parent_widget != nullptr ? parent_widget->window() : nullptr);
    if (parent == nil || parent == child) {
      return;
    }
    [parent addChildWindow:child ordered:NSWindowAbove];
  }

  void detach() {
    NSWindow* child = ns_window_for_widget(&dialog_);
    if (child != nil && child.parentWindow != nil) {
      [child.parentWindow removeChildWindow:child];
    }
  }

  QDialog& dialog_;
};

}  // namespace

void install_title_language_button(QWidget* owner) {
  if (!platform_is_cocoa() || owner->property("studioNativeTitleStyled").toBool()) return;
  owner->setProperty("studioNativeTitleStyled",true);
  static id shortcutMonitor=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* event) {
    const auto modifiers=event.modifierFlags & (NSEventModifierFlagCommand|NSEventModifierFlagControl|NSEventModifierFlagOption|NSEventModifierFlagShift);
    if(modifiers==NSEventModifierFlagCommand && [event.charactersIgnoringModifiers.lowercaseString isEqualToString:@"h"]) {
      auto* active=QApplication::activeWindow();
      auto* action=active ? active->findChild<QAction*>("viewExtrasAction") : nullptr;
      if(action && action->isEnabled() && action->shortcuts().contains(QKeySequence(Qt::CTRL|Qt::Key_H))) {
        if (!event.isARepeat) action->trigger();
        return nil;
      }
    }
    return event;
  }];
  (void)shortcutMonitor;
  // Cocoa may replace Qt's NSWindow as the welcome screen becomes a document.
  // Reattach to the current window after it is mapped and after fullscreen transitions.
  class TitleStyle final : public QObject {
  public:
    explicit TitleStyle(QWidget* owner) : QObject(owner), owner_(owner) {
      owner->installEventFilter(this);
      connect(&StudioControls::instance(),&StudioControls::scale_changed,this,[this]{apply();});
      connect(&ThemeManager::instance(), &ThemeManager::color_scheme_changed, this, [this] { apply(); });
    }
    void apply() {
      const bool assistantDock = owner_->objectName() == "assistantPhotoDock";
      if (assistantDock && !owner_->isWindow()) return;
      auto* window = ns_window_for_widget(owner_);
      if (!window) return;
      window.appearance = [NSAppearance appearanceNamed:active_color_scheme() == ColorScheme::Dark
                                                        ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
      const auto color = theme().toolbar_bg;
      window.backgroundColor = [NSColor colorWithSRGBRed:color.redF() green:color.greenF() blue:color.blueF() alpha:1];
      window.titlebarAppearsTransparent = YES;
      NSButton* close = [window standardWindowButton:NSWindowCloseButton];
      NSView* host = close.superview;
      if (host) {
        PatchyTitleBackground* background = nil;
        for (NSView* view in host.subviews)
          if ([view isKindOfClass:[PatchyTitleBackground class]]) background = (PatchyTitleBackground*)view;
        if (!background) {
          background = [[[PatchyTitleBackground alloc] initWithFrame:NSZeroRect] autorelease];
          background.translatesAutoresizingMaskIntoConstraints = NO;
          [host addSubview:background positioned:NSWindowBelow relativeTo:nil];
          [NSLayoutConstraint activateConstraints:@[
            [background.leadingAnchor constraintEqualToAnchor:host.leadingAnchor],
            [background.trailingAnchor constraintEqualToAnchor:host.trailingAnchor],
            [background.centerYAnchor constraintEqualToAnchor:close.centerYAnchor],
            [background.heightAnchor constraintEqualToAnchor:close.heightAnchor multiplier:2]
          ]];
        }
        [background setNeedsDisplay:YES];
      }
      if (assistantDock || qobject_cast<QDialog*>(owner_)) {
        if (owner_->objectName() == "studioDealer") window.titleVisibility = NSWindowTitleHidden;
        if (host && owner_->objectName() != "studioDealer" && owner_->objectName() != "patchyPreferencesDialog") {
          window.titleVisibility = NSWindowTitleHidden;
          NSTextField* label=nil;
          for(NSView* child in host.subviews)
            if([child.identifier isEqualToString:@"patchy.dialog.title"]) label=(NSTextField*)child;
          if (!label) {
            label=[NSTextField labelWithString:@""];
            label.identifier=@"patchy.dialog.title";
            label.font=[NSFont boldSystemFontOfSize:15];
            label.translatesAutoresizingMaskIntoConstraints=NO;
            [host addSubview:label];
            [label.centerXAnchor constraintEqualToAnchor:host.centerXAnchor].active=YES;
            [label.centerYAnchor constraintEqualToAnchor:close.centerYAnchor].active=YES;
          }
          label.stringValue=owner_->windowTitle().toNSString();
        }
        if (host && owner_->objectName() == "patchyPreferencesDialog") {
          window.titleVisibility = NSWindowTitleHidden;
          NSStackView* group = nil;
          for (NSView* view in host.subviews)
            if ([view.identifier isEqualToString:@"patchy.preferences.title"]) group = (NSStackView*)view;
          if (!group) {
            CGImageRef bitmap = patchy_app_icon().pixmap(32,32).toImage().toCGImage();
            NSImage* image = bitmap ? [[[NSImage alloc] initWithCGImage:bitmap size:NSMakeSize(16,16)] autorelease]
                                    : NSApp.applicationIconImage;
            if (bitmap) CGImageRelease(bitmap);
            auto* icon = [NSImageView imageViewWithImage:image];
            [icon.widthAnchor constraintEqualToConstant:16].active = YES;
            [icon.heightAnchor constraintEqualToConstant:16].active = YES;
            auto* label = [NSTextField labelWithString:owner_->windowTitle().toNSString()];
            label.font = [NSFont boldSystemFontOfSize:[NSFont systemFontSize]];
            group = [NSStackView stackViewWithViews:@[icon, label]];
            group.identifier = @"patchy.preferences.title";
            group.spacing = 5;
            group.translatesAutoresizingMaskIntoConstraints = NO;
            [host addSubview:group];
            [group.centerXAnchor constraintEqualToAnchor:host.centerXAnchor].active = YES;
            [group.centerYAnchor constraintEqualToAnchor:close.centerYAnchor].active = YES;
          }
        }
        return;
      }
      for (NSTitlebarAccessoryViewController* accessory in window.titlebarAccessoryViewControllers) {
        if ([accessory.view isKindOfClass:[PatchyTitleControls class]]) {
          [(PatchyTitleControls*)accessory.view refresh];
          return;
        }
      }
      auto* accessory = [[[NSTitlebarAccessoryViewController alloc] init] autorelease];
      auto* controls = [[[PatchyTitleControls alloc] initWithFrame:NSMakeRect(0, 0, 239, 24)] autorelease];
      controls->owner = owner_;
      accessory.view = controls;
      accessory.layoutAttribute = NSLayoutAttributeRight;
      [window addTitlebarAccessoryViewController:accessory];
    }
  protected:
    bool eventFilter(QObject*, QEvent* e) override {
      if (e->type() == QEvent::Show || e->type() == QEvent::WinIdChange || e->type() == QEvent::LanguageChange ||
          e->type() == QEvent::WindowTitleChange || e->type() == QEvent::WindowStateChange || e->type() == QEvent::WindowActivate)
        QTimer::singleShot(0, this, [this] { apply(); });
      return false;
    }
  private:
    QWidget* owner_;
  };
  (new TitleStyle(owner))->apply();
}

void studio_dialog_title(QWidget* dialog) { install_title_language_button(dialog); }

void keep_dialog_above_parent_window(QDialog& dialog) {
  if (!platform_is_cocoa() || dialog.property(kDialogAnchorInstalledProperty).toBool()) {
    return;
  }
  dialog.installEventFilter(new MacDialogChildWindowAnchor(dialog));
  dialog.setProperty(kDialogAnchorInstalledProperty, true);
}

void move_pointer_to_global_position(QPoint global_position) {
  if (!platform_is_cocoa()) {
    QCursor::setPos(global_position);
    return;
  }
  // Qt's cocoa QCursor::setPos posts a CGEvent, which raises the Accessibility
  // ("control this computer") prompt. A warp needs no permission. Qt global
  // coordinates and Quartz display coordinates share the top-left origin.
  CGWarpMouseCursorPosition(CGPointMake(global_position.x(), global_position.y()));
  // A warp suppresses pointer movement for a moment unless re-associated.
  CGAssociateMouseAndMouseCursorPosition(true);
}

}  // namespace patchy::ui
