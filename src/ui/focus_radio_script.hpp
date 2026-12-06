#pragma once

#include "ui/app_settings.hpp"
#include <QFile>
#include <QUrl>
#include <algorithm>

namespace patchy::ui {
inline QString radio_page_script(const QUrl& page) {
    const auto mode = app_settings().value("focus/radioMode", "sequence").toString();
    const int volume = std::clamp(app_settings().value("focus/radioVolume", 100).toInt(), 0, 100);
    auto settings = QStringLiteral("window.patchyMode=%1; window.patchyGain=%2/100;").arg(
        mode=="one" ? QStringLiteral("'one'") : mode=="repeat" ? QStringLiteral("'repeat'")
        : mode=="shuffle" ? QStringLiteral("'shuffle'") : QStringLiteral("'sequence'")).arg(volume);
    const auto saved = app_settings().value("focus/radioSession").toMap();
    if (saved.value("page").toString() == page.toString()) {
      settings += QStringLiteral("window.patchyResume={track:%1,seconds:%2,playing:%3};")
          .arg(std::max(0,saved.value("track").toInt())).arg(std::max(0,saved.value("seconds").toInt()))
          .arg(saved.value("playing").toBool() ? "true" : "false");
    }
    QFile script(QStringLiteral(":/patchy/studio/focus-radio.js"));
    if (script.open(QIODevice::ReadOnly)) settings += QString::fromUtf8(script.readAll());
    return settings;
}
}  // namespace patchy::ui
