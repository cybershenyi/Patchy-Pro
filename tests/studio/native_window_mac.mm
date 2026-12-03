#include "ui/studio_controls.hpp"
#include "ui/app_settings.hpp"
// Run against WindowServer: QWidget::grab() does not include AppKit views above Qt.
#import <AppKit/AppKit.h>

#include "ui/main_window.hpp"
#include "ui/theme_manager.hpp"
#include <QAction>
#include <QApplication>
#include <QEventLoop>
#include <QDockWidget>
#include <QImage>
#include <QProcess>
#include <QTimer>
#include <QWindow>
#include <QAbstractButton>
#include <cstdio>
#include <stdexcept>

namespace patchy::ui {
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
