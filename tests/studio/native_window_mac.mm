// Run against WindowServer: QWidget::grab() does not include AppKit views above Qt.
#import <AppKit/AppKit.h>

#include "ui/main_window.hpp"
#include "ui/theme_manager.hpp"
#include <QAction>
#include <QEventLoop>
#include <QImage>
#include <QProcess>
#include <QTimer>
#include <cstdio>
#include <stdexcept>

namespace patchy::ui {
namespace {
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
  QImage fixture(640, 420, QImage::Format_RGB32);
  fixture.fill(QColor(20, 190, 200));
  const auto path = temp + "/canvas.png";
  if (!fixture.save(path)) throw std::runtime_error("Could not write canvas fixture");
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
