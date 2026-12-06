#pragma once

#include <QStringList>
#include <functional>

class QMainWindow;
class QUrl;

namespace patchy::ui {

struct FocusRadioPlayback {
  qint64 seconds = 0;
  qint64 duration = 0;
  int track = -1;
  bool playing = false;
  bool seekable = false;
};

#if defined(Q_OS_MACOS) || defined(PATCHY_WINDOWS_RADIO)
bool show_playlist_embed(QMainWindow& window, const QUrl& page, const QString& title);
bool show_focus_radio(QMainWindow& window, const QUrl& page, const QString& title);
void set_focus_radio_playing(QMainWindow& window, bool playing);
void control_focus_radio(QMainWindow& window, const QString& action);
void read_focus_radio_tracks(QMainWindow& window, std::function<void(QStringList, int)> callback);
void read_focus_radio_playback(QMainWindow& window, std::function<void(FocusRadioPlayback)> callback);
void seek_focus_radio(QMainWindow& window, qint64 seconds, std::function<void(bool)> callback);
void set_focus_radio_volume(QMainWindow& window, int volume);
#endif

}  // namespace patchy::ui
