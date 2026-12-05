#include "ui/studio_controls.hpp"
#include "ui/app_settings.hpp"
// Run against WindowServer: QWidget::grab() does not include AppKit views above Qt.
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

#include "ui/main_window.hpp"
#include "ui/openai_images_dialog.hpp"
#include <QPushButton>
#include <QButtonGroup>
#include <QCheckBox>
#include <QListWidget>
#include <QMenu>
#include "ui/theme_manager.hpp"
#include "ui/theme_palette.hpp"
#include <QLabel>
#include <QFrame>
#include <QAction>
#include <QDialog>
#include <QSpinBox>
#include <QLineEdit>
#include <QApplication>
#include <QEventLoop>
#include <QDockWidget>
#include <QImage>
#include <QFontInfo>
#include <QProcess>
#include <QTimer>
#include <QWindow>
#include <QAbstractButton>
#include <cstdio>
#include <stdexcept>

namespace patchy::ui {
void send_native_cmd_q(QWidget* focus) {
  NSWindow* window = reinterpret_cast<NSView*>(focus->window()->winId()).window;
  [NSApp activateIgnoringOtherApps:YES];
  [window makeKeyAndOrderFront:nil];
  focus->setFocus();
  QApplication::processEvents();
  NSEvent* key = [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint
                             modifierFlags:NSEventModifierFlagCommand timestamp:NSProcessInfo.processInfo.systemUptime
                              windowNumber:window.windowNumber context:nil characters:@"q" charactersIgnoringModifiers:@"q"
                                 isARepeat:NO keyCode:12];
  [NSApp postEvent:key atStart:YES];
  QApplication::processEvents();
}
void check_native_dealer(const QString& temp) {
  MainWindow window;
  window.show();
  Document document(240,160,PixelFormat::rgba8());
  document.add_pixel_layer("Base",PixelBuffer(240,160,PixelFormat::rgba8()));
  window.add_document_session(std::move(document),temp+"/dealer");
  OpenAiImagesDialog panel(&window,&window,true);
  panel.show_operation(OpenAiImagesDialog::EditTab);
  panel.show();
  auto* parent_expand=panel.findChild<QButtonGroup*>("aiSelectionExpansion");
  auto* parent_scope=panel.findChild<QWidget*>("removeReferenceScope")->findChild<QButtonGroup*>();
  parent_expand->button(2)->click();
  parent_scope->button(2)->click();
  panel.findChild<QPushButton*>("imageDispatchModels")->click();
  auto* board = panel.findChild<QDialog*>("studioDealer");
  if (!board) throw std::runtime_error("missing dealer");
  QEventLoop loop;
  QTimer::singleShot(250,&loop,&QEventLoop::quit);
  loop.exec();
  auto* expansion=board->findChild<QButtonGroup*>("dealerSelectionExpansion");
  const auto scopes=board->findChildren<QButtonGroup*>("dealerReferenceScope");
  if (!expansion || expansion->checkedId()!=2 || scopes.size()<2)
    throw std::runtime_error("dealer inherits expansion");
  for (auto* scope : scopes) if (scope->checkedId()!=3) throw std::runtime_error("dealer inherits whole-image reference");
  scopes.front()->button(0)->click();
  if (scopes.back()->checkedId()!=3 || parent_scope->checkedId()!=2)
    throw std::runtime_error("dealer per-model overrides are independent");
  auto* frame=board->findChild<QFrame*>("dealerReferenceFrame");
  auto* add=board->findChild<QPushButton*>("dealerAddReference");
  auto* paste=board->findChild<QPushButton*>("dealerPasteReference");
  if (!frame || !frame->isVisible() || !frame->isAncestorOf(add) || !frame->isAncestorOf(paste) ||
      add->x()>frame->width()/2 || paste->x()-add->geometry().right()>20)
    throw std::runtime_error("empty reference frame groups both actions beside its title");
  QList<QFrame*> visible_cards;
  for (auto* card:board->findChildren<QFrame*>("dealerModel")) if (card->isVisible()) visible_cards.append(card);
  if (visible_cards.size()<2) throw std::runtime_error("missing model cards");
  auto* first=visible_cards.front();
  auto* last=visible_cards.back();
  auto* addModel=board->findChild<QPushButton*>("dealerAddModel");
  if (!addModel || !addModel->isVisible() || addModel->size() != first->size() || first->width()>=first->height())
    throw std::runtime_error("dealer starts with portrait cards and a matching add card");
  board->resize(board->maximumWidth()+100,board->height());
  QTimer::singleShot(80,&loop,&QEventLoop::quit);
  loop.exec();
  if (board->width()!=board->maximumWidth() || first->width()>first->height() ||
      addModel->size()!=first->size())
    throw std::runtime_error("dealer width and added model cards stop at the square limit");
  board->resize(board->minimumWidth(),board->height());
  QTimer::singleShot(80,&loop,&QEventLoop::quit);
  loop.exec();
  if (qEnvironmentVariableIsSet("PATCHY_TEST_CAPTURE_DIR"))
    board->grab().save(qEnvironmentVariable("PATCHY_TEST_CAPTURE_DIR")+"/dealer-layout.png");
  auto* results=first->findChild<QListWidget*>();
  for(int i=0;i<4;++i) results->addItem(QString(45,'X'));
  for (int width : {850,1060,1250}) {
    board->resize(width,board->height());
    QApplication::processEvents();
    QApplication::processEvents();
    if (std::abs(first->width()-last->width())>1) throw std::runtime_error("model cards must be equal across window sizes");
  }
  int titles = 0;
  for (auto* label : board->findChildren<QLabel*>())
    if (label->text() == board->windowTitle() && QFontInfo(label->font()).pixelSize() >= 22) ++titles;
  if (titles != 1 || reinterpret_cast<NSView*>(board->winId()).window.titleVisibility != NSWindowTitleHidden)
    throw std::runtime_error("dealer must have one large visible title");
  auto* thumbnail = board->findChild<QLabel*>("dealerRangePreview");
  if (!thumbnail) throw std::runtime_error("missing selection preview");
  const auto initialPreview = thumbnail->pixmap().cacheKey();
  SelectionSnapshot selection;
  selection.selection = QRegion(QRect(30,15,68,32));
  window.recall_openai_selection(window.openai_target_session_id(),selection);
  QTimer::singleShot(250,&loop,&QEventLoop::quit);
  loop.exec();
  if (thumbnail->pixmap().cacheKey() == initialPreview || !board->isVisible())
    throw std::runtime_error("live selection preview did not refresh");
  QImage reference(80,40,QImage::Format_RGB32);
  reference.fill(Qt::gray);
  panel.add_reference_for_testing(reference, "border-check");
  auto* tray = board->findChild<QFrame*>("dealerReferenceFrame");
  if (!tray || !tray->isVisible()) throw std::runtime_error("missing reference frame");
  for (auto mode : {ColorSchemePreference::Light, ColorSchemePreference::Dark}) {
    ThemeManager::instance().set_preference(mode, true);
    QApplication::processEvents();
    const QImage pixels = tray->grab().toImage();
    const int x = pixels.width()/2, y = pixels.height()/2;
    if (qEnvironmentVariableIsSet("PATCHY_TEST_CAPTURE_DIR")) pixels.save(qEnvironmentVariable("PATCHY_TEST_CAPTURE_DIR") + (mode == ColorSchemePreference::Dark ? "/tray-dark.png" : "/tray-light.png"));
    const auto edge = theme().field_border;
    const auto distance = [edge](QColor c) {
      return std::abs(c.red()-edge.red()) + std::abs(c.green()-edge.green()) + std::abs(c.blue()-edge.blue());
    };
    const int tolerance = std::max(3, distance(theme().field_bg_large)/3);
    // At fractional scale the outer stroke covers adjacent physical pixels.
    for (const QPoint at : {QPoint(x,0), QPoint(0,y), QPoint(x,pixels.height()-1), QPoint(pixels.width()-1,y)}) {
      const QPoint inward((at.x()==0)-(at.x()==pixels.width()-1), (at.y()==0)-(at.y()==pixels.height()-1));
      if (std::min(distance(pixels.pixelColor(at)), distance(pixels.pixelColor(at+inward))) > tolerance)
        throw std::runtime_error("incomplete themed reference border");
    }
  }
  auto* modelMenu = board->findChild<QPushButton*>("dealerAddModel")->findChild<QMenu*>();
  for (auto* action : modelMenu->actions()) {
    if (!action->text().startsWith("gpt-image")) continue;
    action->trigger();
    break;
  }
  QApplication::processEvents();
  QList<QFrame*> openAiCards;
  for (auto* card : board->findChildren<QFrame*>("dealerModel")) {
    auto* choice = card->findChild<QCheckBox*>();
    if (card->isVisible() && choice && choice->text().startsWith("gpt-image")) openAiCards.append(card);
  }
  if (openAiCards.size() != 2 ||
      openAiCards.front()->property("dealerBrandAccent") != openAiCards.back()->property("dealerBrandAccent"))
    throw std::runtime_error("both OpenAI variants must share a dealer accent");
  const auto portrait = [](QFrame* card) { return card->findChild<QLabel*>("dealerModelPortrait")->pixmap().toImage(); };
  if (portrait(openAiCards.front()).isNull() || portrait(openAiCards.front()) != portrait(openAiCards.back()))
    throw std::runtime_error("both OpenAI variants must share an avatar");

  NSWindow* floating = reinterpret_cast<NSView*>(board->winId()).window;
  NSButton* close = [floating standardWindowButton:NSWindowCloseButton];
  if (!floating || !floating.movable || floating.sheetParent || !close || close.hidden || !close.enabled ||
      board->isModal() || !window.isEnabled()) throw std::runtime_error("native dealer chrome");
  const auto original = floating.frame.origin;
  [floating setFrameOrigin:NSMakePoint(original.x+16,original.y+8)];
  if (std::abs(floating.frame.origin.x-original.x)<8) throw std::runtime_error("floating dealer movement");
  [close performClick:nil];
  QApplication::processEvents();
  if (board->isVisible()) throw std::runtime_error("native dealer close");
  std::puts("PASS native movable non-modal dealer and system close");
}
void check_export_lift_path(QWidget* window, QRect canvas, QRect landing) {
  NSView* host = reinterpret_cast<NSView*>(window->winId());
  for (NSView* view in [host.subviews reverseObjectEnumerator]) {
    for (CALayer* layer in view.layer.sublayers) {
      if (![layer.name isEqual:@"patchy.export.lift"]) continue;
      NSArray* positions = ((CAKeyframeAnimation*)[layer animationForKey:@"position"]).values;
      NSArray* sizes = ((CAKeyframeAnimation*)[layer animationForKey:@"bounds"]).values;
      auto frame = [&](NSUInteger i) {
        const auto center = [positions[i] pointValue];
        const auto size = [sizes[i] rectValue].size;
        NSRect local = NSMakeRect(center.x-size.width/2, center.y-size.height/2, size.width, size.height);
        NSRect inHost = [view convertRect:local toView:host];
        const double scale = window->devicePixelRatioF() / host.window.backingScaleFactor;
        double top = host.isFlipped ? NSMinY(inHost)-NSMinY(host.bounds) : NSMaxY(host.bounds)-NSMaxY(inHost);
        return QRectF((NSMinX(inHost)-NSMinX(host.bounds))/scale, top/scale,
                      NSWidth(inHost)/scale, NSHeight(inHost)/scale);
      };
      auto aligned = [](QRectF a,QRectF b) {
        return QLineF(a.topLeft(),b.topLeft()).length()<3 && QLineF(a.bottomRight(),b.bottomRight()).length()<3;
      };
      if (!aligned(frame(0),canvas)) throw std::runtime_error("native lift did not start on visible canvas pixels");
      bool lifted = false;
      for (NSUInteger i=1; i<positions.count/2; ++i) {
        const auto box = frame(i);
        if (box.width() >= canvas.width()*1.048 &&
            std::abs(box.center().x()-QRectF(canvas).center().x())<2) lifted = true;
      }
      if (!lifted) throw std::runtime_error("missing in-place five percent lift");
      if (!aligned(frame(positions.count-1),landing)) throw std::runtime_error("native landing missed actual window card");
      return;
    }
  }
  throw std::runtime_error("missing native export trajectory");
}
double export_lift_position(QWidget* window) {
  NSView* host = reinterpret_cast<NSView*>(window->winId());
  for (NSView* view in host.subviews)
    for (CALayer* layer in view.layer.sublayers)
      if ([layer.name isEqual:@"patchy.export.lift"] && layer.presentationLayer)
        return ((CALayer*)layer.presentationLayer).position.x;
  return -1.;
}
namespace {
void check_transparent_dock_hit_area(MainWindow& window) {
  auto* dock = window.findChild<QDockWidget*>("studio.propertiesDock");
  auto* hit = window.findChild<QWidget*>("qt_qmainwindow_extended_splitter", Qt::FindDirectChildrenOnly);
  if (!dock || !hit) throw std::runtime_error("Dock separator fixture missing");
  const auto bounds = hit->geometry();
  const auto mask = hit->mask();
  const bool hidden = hit->isHidden();
  // Nested dock moves can place the masked resize target over the title and
  // its controls. Their visible pixels must survive the hit area above them.
  const QRect sample(dock->x() + 90, dock->y() + 2, 6, 75);
  const auto before = window.grab(sample).toImage();
  hit->setGeometry(sample);
  hit->setMask(QRegion(2, 0, 2, sample.height()));
  hit->show();
  hit->raise();
  const auto after = window.grab(sample).toImage();
  hit->setGeometry(bounds);
  hit->setMask(mask);
  hit->setVisible(!hidden);
  if (before != after) throw std::runtime_error("Dock resize target painted over panel");
}

void check_display(MainWindow& window, const QString& capture, bool editor) {
  // Cocoa commits view layout and handles maximise/restore asynchronously.
  for (int attempt = 0; attempt < 6; ++attempt) {
    QEventLoop events;
    QTimer::singleShot(150, &events, &QEventLoop::quit);
    events.exec();
    NSWindow* native = [reinterpret_cast<NSView*>(window.winId()) window];
    if (!native || !native.isVisible) continue;
    if (QProcess::execute("/usr/sbin/screencapture",
                          {"-x", "-o", "-l", QString::number(native.windowNumber), capture}) != 0)
      throw std::runtime_error("Could not capture the test window");
    const QImage shot = QImage(capture).convertToFormat(QImage::Format_RGB32);
    int logo = 0, canvas = 0, samples = 0;
    for (int y = 50; y < shot.height() - 10; y += 4) {
      const auto* row = reinterpret_cast<const QRgb*>(shot.constScanLine(y));
      for (int x = 10; x < shot.width() - 10; x += 4) {
        const QRgb pixel = row[x];
        if (qRed(pixel) > 205 && qGreen(pixel) > 135 && qGreen(pixel) < 220 && qBlue(pixel) < 60) ++logo;
        if (qRed(pixel) < 95 && qGreen(pixel) > 150 && qBlue(pixel) > 150) ++canvas;
        ++samples;
      }
    }
    if (attempt == 5) {
      std::fprintf(stderr, "Window %d × %d, %d logo and %d canvas samples of %d\n",
                   shot.width(), shot.height(), logo, canvas, samples);
      if (const auto output = qEnvironmentVariable("PATCHY_STUDIO_RENDER_DIR"); !output.isEmpty())
        shot.save(output + "/native-display-failure.png");
    }
    // After the last tab closes, the recent-files thumbnail can also contain
    // the fixture colour. Check the live Home button and the displayed logo.
    const auto* open = window.findChild<QWidget*>("startPanelOpenButton");
    if (open && open->isVisible() == !editor && samples &&
        (editor ? canvas > samples / 100 : logo > samples / 1000))
      return;
  }
  throw std::runtime_error(editor ? "Canvas pixels missing from native window" : "Home screen missing from native window");
}
} // namespace

void verify_native_studio_window(const QString& temp) {
  ThemeManager::instance().set_preference(ColorSchemePreference::Dark, false);
  MainWindow window;
  window.resize(1100, 760);
  window.show();
  const auto shot = temp + "/window.png";
  check_display(window, shot, false);
  auto* native = [reinterpret_cast<NSView*>(window.winId()) window];
  NSButton* theme = nil;
  NSButton* locale = nil;
  for (NSTitlebarAccessoryViewController* accessory in native.titlebarAccessoryViewControllers) {
    for (NSView* control in accessory.view.subviews) {
      if (![control isKindOfClass:[NSButton class]]) continue;
      NSButton* button = (NSButton*)control;
      if ([button.identifier isEqualToString:@"patchy.title.theme"]) theme = button;
      if (button.action == NSSelectorFromString(@"toggleLocale:")) locale = button;
    }
  }
  if (!theme || !theme.image || !locale || NSMaxX(theme.frame) > NSMinX(locale.frame))
    throw std::runtime_error("Theme button missing or not to the left of language");
  const auto oldScale=stored_gui_scale_percent();
  auto* homeScale=window.findChild<QSpinBox*>("homeInterfaceScale");
  if (!homeScale || homeScale->value()!=oldScale) throw std::runtime_error("Home scale field missing");
  bool nativePreferences=false;
  QTimer::singleShot(300,[&] {
    auto* dialog=window.findChild<QDialog*>("patchyPreferencesDialog");
    if(!dialog)return;
    NSWindow* prefs=[reinterpret_cast<NSView*>(dialog->winId()) window];
    NSButton* close=[prefs standardWindowButton:NSWindowCloseButton];
    auto* scale=dialog->findChild<QSpinBox*>("preferencesGuiScaleSpin");
    auto* edit=scale?scale->findChild<QLineEdit*>():nullptr;
    nativePreferences=prefs && close && !close.hidden && NSMinX(close.frame)<50 &&
        [prefs.title isEqualToString:dialog->windowTitle().toNSString()] &&
        edit && edit->width() > edit->fontMetrics().horizontalAdvance(scale->text())+3;
    if(const auto out=qEnvironmentVariable("PATCHY_STUDIO_RENDER_DIR"); !out.isEmpty()) {
      QProcess::execute("/usr/sbin/screencapture",{"-x","-o","-l",QString::number(prefs.windowNumber),out+"/preferences.png"});
    }
    dialog->reject();
  });
  auto* preferences=window.findChild<QAction*>("studioInterfaceSettings");
  if(!preferences)throw std::runtime_error("Preferences shortcut missing");
  preferences->trigger();
  if(!nativePreferences)throw std::runtime_error("Native preferences geometry or percentage text clipped");
  const auto targetScale=oldScale==150?125:150;
  auto* scaleButton=(NSPopUpButton*)nil;
  for(NSTitlebarAccessoryViewController* accessory in native.titlebarAccessoryViewControllers)
    for(NSView* view in accessory.view.subviews)
      if([view isKindOfClass:[NSPopUpButton class]]) scaleButton=(NSPopUpButton*)view;
  if(!scaleButton)throw std::runtime_error("Missing title bar scale control");
  StudioControls::instance().set_scale(targetScale);QApplication::processEvents();
  const auto expectedRatio = native.backingScaleFactor * targetScale / 100.;
  if (std::abs(window.windowHandle()->devicePixelRatio() - expectedRatio) > .02)
    throw std::runtime_error("Open window did not adopt the new UI pixel scale");
  if(![scaleButton.itemArray.firstObject.title isEqualToString:[NSString stringWithFormat:@"%d%%",targetScale]])
    throw std::runtime_error("Native scale percentage did not update");
  StudioControls::instance().set_scale(oldScale);QApplication::processEvents();
  [theme performClick:nil];
  if (ThemeManager::instance().preference() != ColorSchemePreference::Light)
    throw std::runtime_error("Title button did not select light theme");
  [theme performClick:nil];
  if (ThemeManager::instance().preference() != ColorSchemePreference::Dark)
    throw std::runtime_error("Title button did not select dark theme");
  QImage fixture(640, 420, QImage::Format_RGB32);
  fixture.fill(QColor(20, 190, 200));
  const auto path = temp + "/canvas.png";
  if (!fixture.save(path)) throw std::runtime_error("Could not write canvas fixture");
  window.open_command_line_files({path});
  check_display(window, shot, true);
  check_transparent_dock_hit_area(window);
  auto* home = window.findChild<QAbstractButton*>("studioHomeButton");
  auto* resume = window.findChild<QAbstractButton*>("startPanelReturnButton");
  if (!home || !resume) throw std::runtime_error("Home navigation buttons missing");
  const QPoint homeCenter = home->mapTo(&window, home->rect().center());
  home->click();
  check_display(window, shot, false);
  if (!resume->isVisible() || (resume->mapTo(&window, resume->rect().center()) - homeCenter).manhattanLength() > 2)
    throw std::runtime_error("Back control did not replace Home at its on-screen position");
  resume->click();
  check_display(window, shot, true);
  home->click();
  window.open_command_line_files({path});
  check_display(window, shot, true);
  window.showMaximized();
  check_display(window, shot, true);
  window.showNormal();
  window.resize(1010, 680);
  check_display(window, shot, true);
  auto* close = window.findChild<QAction*>("fileCloseAction");
  if (!close) throw std::runtime_error("Close action missing");
  close->trigger();
  check_display(window, shot, false);
  std::puts("PASS native welcome, canvas, maximise, restore and return to welcome");
}
} // namespace patchy::ui
