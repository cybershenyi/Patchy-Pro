#pragma once

#include "ui/app_settings.hpp"
#include "ui/action_icons.hpp"
#include "ui/theme_palette.hpp"
#include <QPainterPath>
#include <array>
#include "ui/localization.hpp"
#include "ui/sound_effects.hpp"
#include "ui/theme_qss.hpp"
#include <QtWidgets>
#include <QVariantAnimation>
#include <QElapsedTimer>
#include <QDesktopServices>
#include <QRegularExpression>
#include <QUrlQuery>
#include <algorithm>
#include <functional>
#include <tuple>

namespace patchy::ui {

#ifdef Q_OS_MACOS
bool show_focus_radio(QMainWindow& window, const QUrl& page, const QString& title);
bool toggle_focus_radio(QMainWindow& window);
void control_focus_radio(QMainWindow& window, const QString& action);
void read_focus_radio_tracks(QMainWindow& window, std::function<void(QStringList, int)> callback);
#endif

class FocusTools final : public QWidget {
 public:
  explicit FocusTools(QStatusBar* parent) : QWidget(parent), status_(parent) {
    setObjectName(QStringLiteral("studioFocusTools"));
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0,0,0,0);
    row->setSpacing(1);
    timerButton_ = new QToolButton(this);
    soundButton_ = new QToolButton(this);
    playbackButton_ = new QToolButton(this);
    timerButton_->setObjectName(QStringLiteral("studioFocusTimer"));
    soundButton_->setObjectName(QStringLiteral("studioFocusSound"));
    soundButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    soundButton_->setIconSize({19,19});
    soundButton_->setIcon(themed_glyph_icon("focus-ambience-wave",20,&ThemePalette::status_text,
        [](QPainter& p,const QColor& ink) {
          p.setRenderHint(QPainter::Antialiasing);
          p.setPen(QPen(ink,1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
          for (const auto [x,amplitude] : {std::pair{3.,1.5},{6.5,3.3},{10.,6.},{13.5,4.2},{17.,2.}}) {
            p.drawLine(QPointF(x,10.-amplitude),QPointF(x,10.+amplitude));
          }
        }));
    row->addWidget(timerButton_);
    row->addSpacing(3);
    row->addWidget(soundButton_);
    row->addWidget(playbackButton_);
    row->addSpacing(6);
    playbackButton_->setObjectName(QStringLiteral("studioFocusPlayback"));
    playbackButton_->setIconSize({16,16});
    for (auto* button : {timerButton_,soundButton_,playbackButton_}) {
      button->setCursor(Qt::PointingHandCursor);
      button->setAutoRaise(true);
    }
    set_themed_style(*this, QStringLiteral(
        "QWidget#studioFocusTools{background:transparent;border:none;}"
        "QWidget#studioFocusTools > QToolButton{border:0;padding:2px 3px;border-radius:5px;color:@status_text;background:transparent;}"
        "QWidget#studioFocusTools > QToolButton:hover{background:@button_hover_bg;}"));
    connect(timerButton_, &QToolButton::clicked, this, [this] { showPopup(false); });
    connect(soundButton_, &QToolButton::clicked, this, [this] { showPopup(true); });
    connect(playbackButton_, &QToolButton::clicked, this, [this] { togglePlayback(); });
    radioButton_ = new QToolButton(this);
    radioButton_->setObjectName("studioRadioPlayback");
    radioButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    radioButton_->setAutoRaise(true);
    radioButton_->setCursor(Qt::PointingHandCursor);
    radioButton_->setPopupMode(QToolButton::InstantPopup);
    radioPlayButton_ = new QToolButton(this);
    radioPlayButton_->setObjectName(QStringLiteral("studioRadioToggle"));
    radioPlayButton_->setFixedWidth(22);
    playbackButton_->setFixedWidth(22);
    radioPlayButton_->setIconSize(playbackButton_->iconSize());
    radioPlayButton_->setAutoRaise(true);
    radioPlayButton_->setCursor(Qt::PointingHandCursor);
    auto* radioMenu = new QMenu(radioButton_);
    radioButton_->setMenu(radioMenu);
    connect(radioMenu, &QMenu::aboutToShow, this, [this,radioMenu] { updateRadioMenu(radioMenu); });
    updateRadioMenu(radioMenu);
    updateRadioButton();
    row->addWidget(radioButton_);
    row->addWidget(radioPlayButton_);
    connect(radioPlayButton_, &QToolButton::clicked, this, [this] {
      if (!radioReady_) radioButton_->showMenu();
      else setRadioPlaying(!radioPlaying_);
    });
    loadMix();
    connect(&ticker_, &QTimer::timeout, this, [this] { updateTimer(); });
    ticker_.start(200);
    fade_.setDuration(420);
    fade_.setEasingCurve(QEasingCurve::InOutSine);
    connect(&fade_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
      gain_ = v.toDouble();
      for (const int index : active_) updateTrackVolume(index);
    });
    connect(&fade_, &QVariantAnimation::finished, this, [this] {
      if (!playing_)
        for (int index : active_) pause_focus_audio(static_cast<FocusSound>(index));
    });
    updateTimer();
  }

  ~FocusTools() override { stopTracks(); }

  void retranslate() {
    updateRadioButton();
    updateRadioMenu(radioButton_->menu());
    updateLabels();
  }

  bool recentRestReminder() const { return lastRest_.isValid() && lastRest_.elapsed() < 15000; }

 private:
  enum class Phase { Idle, Focus, ReadyForBreak, Break };

  static QString label(const char* zh, const char* en) {
    return QString::fromUtf8(LocalizationManager::instance().current_language().startsWith("zh") ? zh : en);
  }

  struct Scene { FocusSound sound; const char* zh; const char* en; };
  static constexpr std::array scenes{
      Scene{FocusSound::Rain,"细雨","Rain"}, Scene{FocusSound::WindowRain,"雨窗","Window rain"},
      Scene{FocusSound::Thunder,"雷雨","Thunder"}, Scene{FocusSound::Wind,"林间风","Forest wind"},
      Scene{FocusSound::Stream,"山涧","Stream"}, Scene{FocusSound::Waterfall,"瀑布","Waterfall"},
      Scene{FocusSound::Surf,"海浪","Surf"}, Scene{FocusSound::DeepSea,"深海","Deep sea"},
      Scene{FocusSound::Night,"夏夜","Summer night"}, Scene{FocusSound::Fireplace,"炉火","Fireplace"},
      Scene{FocusSound::Chimes,"风铃","Chimes"}, Scene{FocusSound::Clock,"老式时钟","Old clock"},
  };
  static constexpr qsizetype maxTracks = 3;

  static QString soundName(int index) {
    for (auto item : scenes)
      if (int(item.sound) == index) return label(item.zh, item.en);
    return {};
  }

  void loadMix() {
    const auto settings = app_settings();
    const int legacy = settings.value("focus/sound", int(FocusSound::Rain)).toInt();
    if (settings.contains("focus/mix")) {
      for (const QVariant& item : settings.value("focus/mix").toList()) {
        bool ok = false;
        const int index = item.toInt(&ok);
        if (ok && !soundName(index).isEmpty() && !mix_.contains(index)) mix_.append(index);
        if (mix_.size() == maxTracks) break;
      }
    } else {
      mix_.append(soundName(legacy).isEmpty() ? int(FocusSound::Rain) : legacy);
    }
    const int initialVolume = std::clamp(settings.value("focus/volume",90).toInt(),0,100);
    for (auto item : scenes) {
      const int index = int(item.sound);
      volumes_[index] = std::clamp(settings.value(QStringLiteral("focus/trackVolumes/%1").arg(index),
          index == legacy ? initialVolume : 90).toInt(),0,100);
    }
  }

  static QIcon playbackIcon(bool pause, bool statusBar = false) {
    return themed_glyph_icon(pause ? (statusBar ? "focus-status-pause" : "focus-audio-pause")
              : (statusBar ? "focus-status-play" : "focus-audio-play"), 20,
        statusBar ? &ThemePalette::status_text : &ThemePalette::text_on_accent, [pause](QPainter& p, const QColor& ink) {
          p.setRenderHint(QPainter::Antialiasing);
          p.setPen(Qt::NoPen);
          p.setBrush(ink);
          if (pause) {
            p.drawRoundedRect(QRectF(5.5,4,3.2,12),1,1);
            p.drawRoundedRect(QRectF(11.3,4,3.2,12),1,1);
          } else {
            QPainterPath play;
            play.moveTo(6,4);
            play.lineTo(15.5,10);
            play.lineTo(6,16);
            play.closeSubpath();
            p.drawPath(play);
          }
        });
  }
  bool linked() const { return app_settings().value("focus/linkSound",false).toBool(); }

  void changeGain(double target) {
    fade_.stop();
    fade_.setStartValue(gain_);
    fade_.setEndValue(target);
    fade_.start();
  }

  double trackVolume(int index) const {
    const double headroom = 1. + .35 * std::max<qsizetype>(0, mix_.size() - 1);
    return gain_ * trackGains_.value(index, 1.) * volumes_.value(index) / (100. * headroom);
  }

  void updateTrackVolume(int index) {
    set_focus_audio_volume(static_cast<FocusSound>(index), trackVolume(index));
  }

  bool startTrack(int index) {
    if (!sounds_.contains(index)) sounds_[index] = build_focus_wav(static_cast<FocusSound>(index));
    if (!start_focus_audio(static_cast<FocusSound>(index), sounds_[index], trackVolume(index))) return false;
    active_.insert(index);
    return true;
  }

  void fadeTrack(int index, double target) {
    auto*& animation = trackFades_[index];
    if (!animation) {
      animation = new QVariantAnimation(this);
      animation->setDuration(fade_.duration());
      animation->setEasingCurve(fade_.easingCurve());
      connect(animation, &QVariantAnimation::valueChanged, this, [this, index](const QVariant& value) {
        trackGains_[index] = value.toDouble();
        if (active_.contains(index)) updateTrackVolume(index);
      });
      connect(animation, &QVariantAnimation::finished, this, [this, index] {
        if (!mix_.contains(index) && active_.remove(index)) {
          stop_focus_audio(static_cast<FocusSound>(index));
          trackGains_.remove(index);
        }
      });
    }
    animation->stop();
    animation->setStartValue(trackGains_.value(index, 1.));
    animation->setEndValue(target);
    animation->start();
  }

  void stopTracks() {
    for (int index : active_) stop_focus_audio(static_cast<FocusSound>(index));
    active_.clear();
  }

  void sound(bool on) {
    if (on && !mix_.isEmpty()) {
      if (radioPlaying_) setRadioPlaying(false);
      fade_.stop();
      for (int index : mix_) {
        if (!active_.contains(index)) {
          if (startTrack(index)) fadeTrack(index, 1.);
        } else if (!resume_focus_audio(static_cast<FocusSound>(index))) {
          active_.remove(index);
          if (startTrack(index)) fadeTrack(index, 1.);
        } else if (trackFades_.contains(index)) {
          fadeTrack(index, 1.);
        }
      }
      playing_ = std::any_of(mix_.cbegin(), mix_.cend(), [this](int index) { return active_.contains(index); });
      if (playing_) changeGain(1);
      if (active_.size() != mix_.size())
        status_->showMessage(label("部分环境声无法播放", "Could not play all selected sounds"),4000);
    } else if (playing_) {
      playing_ = false;
      changeGain(0);
    }
    updateLabels();
  }

  void togglePlayback() {
    linkedPlayback_ = false;
    sound(!playing_);
  }

  void selectTrack(int index, bool selected) {
    if (selected && mix_.size() >= maxTracks) {
      updateMixRows();
      return;
    }
    if (selected) {
      mix_.append(index);
      if (!playing_) {
        linkedPlayback_ = false;
        sound(true);
      } else {
        if (!active_.contains(index)) trackGains_[index] = 0.;
        if (active_.contains(index) || startTrack(index)) fadeTrack(index, 1.);
        else status_->showMessage(label("无法播放此环境声", "Could not play this sound"), 4000);
      }
    } else {
      mix_.removeOne(index);
      if (active_.contains(index)) fadeTrack(index, 0.);
      if (mix_.isEmpty()) sound(false);
    }
    QVariantList saved;
    for (int track : mix_) saved.append(track);
    for (int track : active_) updateTrackVolume(track);
    app_settings().setValue("focus/mix", saved);
    updateMixRows();
    updateLabels();
  }

  void updateMixRows() {
    for (auto it = sceneButtons_.cbegin(); it != sceneButtons_.cend(); ++it) {
      if (!it.value()) continue;
      const bool selected = mix_.contains(it.key());
      it.value()->setChecked(selected);
      it.value()->setEnabled(selected || mix_.size() < maxTracks);
    }
    for (qsizetype i = 0; i < maxTracks; ++i) {
      if (!trackRows_[i]) continue;
      const bool used = i < mix_.size();
      trackRows_[i]->setVisible(used);
      if (!used) continue;
      const int index = mix_[i];
      trackLabels_[i]->setText(soundName(index));
      trackSliders_[i]->setAccessibleName(soundName(index) + QStringLiteral(" · ") + label("音量","Volume"));
      const QSignalBlocker blocker(trackSliders_[i]);
      trackSliders_[i]->setValue(volumes_.value(index));
      volumeLabels_[i]->setText(QString::number(volumes_.value(index)) + '%');
    }
    if (mixCaption_) mixCaption_->setText(label("混音","Mix") + QStringLiteral("  %1 / %2").arg(mix_.size()).arg(maxTracks));
  }

  void start(Phase phase) {
    phase_ = phase;
    paused_ = false;
    const bool focus = phase == Phase::Focus;
    const auto settings = app_settings();
    const auto minutes = std::clamp(settings.value(focus?"focus/minutes":"focus/breakMinutes",focus?25:5).toInt(),1,120);
    phaseDuration_ = minutes * 60000;
    remaining_ = phaseDuration_;
    timer_.start();
    if (focus && linked()) {
      linkedPlayback_ = !playing_;
      if (linkedPlayback_) sound(true);
    }
    updateTimer();
  }

  void pauseOrResume() {
    if (paused_) timer_.start();
    else remaining_ = milliseconds();
    paused_ = !paused_;
    updateTimer();
  }

  qint64 milliseconds() const {
    return std::max<qint64>(0,remaining_ - (paused_ || !timer_.isValid() ? 0 : timer_.elapsed()));
  }

  void stopLinked() {
    if (linkedPlayback_) sound(false);
    linkedPlayback_ = false;
  }

  void updateTimer() {
    if ((phase_ == Phase::Focus || phase_ == Phase::Break) && milliseconds() == 0) {
      const bool focusDone = phase_ == Phase::Focus;
      phase_ = focusDone ? Phase::ReadyForBreak : Phase::Idle;
      stopLinked();
      if (focusDone) lastRest_.start();
      status_->showMessage(focusDone ? label("专注结束，起来喝口水吧", "Focus complete. Time for a water break.")
                                     : label("休息结束", "Break complete"),6000);
    }
    updateLabels();
  }

  void updateLabels() {
    const bool running = phase_ == Phase::Focus || phase_ == Phase::Break;
    const auto sec = (milliseconds()+999)/1000;
    const auto time = QStringLiteral("%1:%2").arg(sec/60,2,10,QChar('0')).arg(sec%60,2,10,QChar('0'));
    const auto title = phase_ == Phase::Break ? label("休息","Break") : label("专注","Focus");
    timerButton_->setText(running ? title + " " + time : label("番茄钟","Focus timer"));
    timerButton_->setToolTip(timerButton_->text());
    const auto ambience = label("白噪音","White noise");
    soundButton_->setText(ambience);
    soundButton_->setToolTip(playing_ ? label("白噪音播放中","White noise playing") : ambience);
    soundButton_->setAccessibleName(ambience);
    if (timerReadout_) {
      const auto minutes = std::clamp(app_settings().value(
          phase_ == Phase::ReadyForBreak ? "focus/breakMinutes" : "focus/minutes",
          phase_ == Phase::ReadyForBreak ? 5 : 25).toInt(),1,120);
      timerReadout_->setText(running ? time : QStringLiteral("%1:00").arg(minutes,2,10,QChar('0')));
    }
    if (phaseCaption_) phaseCaption_->setText(phase_ == Phase::ReadyForBreak ? label("准备休息","Ready for a break")
        : paused_ && running ? label("已暂停","Paused") : title);
    if (progress_) progress_->setValue(running && phaseDuration_ ? int(1000 * (phaseDuration_ - milliseconds()) / phaseDuration_) : 0);
    if (primary_) primary_->setText(running ? (paused_ ? label("继续","Resume") : label("暂停","Pause"))
                              : phase_ == Phase::ReadyForBreak ? label("开始休息","Start break") : label("开始专注","Start focus"));
    if (stop_) stop_->setVisible(running);
    const auto action = playing_ ? label("暂停环境声","Pause ambience") : label("播放环境声","Play ambience");
    playbackButton_->setEnabled(!mix_.isEmpty());
    if (playbackButton_->accessibleName() != action) {
      playbackButton_->setAccessibleName(action);
      playbackButton_->setToolTip(action);
      playbackButton_->setIcon(playbackIcon(playing_, true));
    }
    if (soundToggle_) {
      soundToggle_->setEnabled(!mix_.isEmpty());
      if (soundToggle_->accessibleName() != action) {
        soundToggle_->setAccessibleName(action);
        soundToggle_->setToolTip(action);
        soundToggle_->setIcon(playbackIcon(playing_));
      }
    }
    if (playingState_) playingState_->setText(playing_ ? label("正在播放","Playing")
        : active_.isEmpty() ? label("选择最多三种环境声","Choose up to three sounds") : label("已暂停","Paused"));
  }

  static QUrl neteasePage(const QString& text) {
    auto input = QUrl(text.trimmed());
    if (!input.isValid() || input.scheme() != QStringLiteral("https") ||
        input.host() != QStringLiteral("music.163.com")) return {};
    if (input.fragment().startsWith('/')) input = input.resolved(QUrl(input.fragment()));
    static const QRegularExpression idPattern(QStringLiteral("^[0-9]+$"));
    const auto id = QUrlQuery(input).queryItemValue(QStringLiteral("id"));
    const auto path = input.path();
    if ((path != QStringLiteral("/playlist") && path != QStringLiteral("/djradio")) ||
        !idPattern.match(id).hasMatch()) return {};
    return QUrl(QStringLiteral("https://music.163.com/#%1?id=%2").arg(path,id));
  }

  void updateRadioButton() {
    radioButton_->setText(label("在线音乐","Online music"));
    radioPlayButton_->setIcon(playbackIcon(radioPlaying_,true));
    const auto action = !radioReady_ ? label("选择在线音乐","Choose online music")
        : radioPlaying_ ? label("暂停在线音乐","Pause online music") : label("播放在线音乐","Play online music");
    radioPlayButton_->setAccessibleName(action);
    radioPlayButton_->setToolTip(radioTitle_.isEmpty() ? action : action + " · " + radioTitle_);
  }

  void pauseAmbienceForRadio() {
    linkedPlayback_ = false;
    if (playing_) sound(false);
    updateLabels();
  }

  void setRadioPlaying(bool play) {
#ifdef Q_OS_MACOS
    auto* window = qobject_cast<QMainWindow*>(status_->window());
    if (!window || !radioReady_ || radioPlaying_ == play) return;
    if (play) pauseAmbienceForRadio();
    radioPlaying_ = toggle_focus_radio(*window);
    updateRadioButton();
#else
    Q_UNUSED(play);
#endif
  }

  void openRadio(const QUrl& page, const QString& title) {
    if (popup_) popup_->close();
#ifdef Q_OS_MACOS
    auto* window = qobject_cast<QMainWindow*>(status_->window());
    if (!window) return;
    pauseAmbienceForRadio();
    if (!show_focus_radio(*window,page,title)) {
      status_->showMessage(label("无法打开内嵌播放器","Could not open the embedded player"),4000);
      return;
    }
    radioReady_ = true;
    radioPlaying_ = false;
    radioTitle_ = title;
    control_focus_radio(*window, QStringLiteral("mode:") + app_settings().value("focus/radioMode", "sequence").toString());
    updateRadioButton();
#else
    Q_UNUSED(title);
    if (!QDesktopServices::openUrl(page))
      status_->showMessage(label("无法打开网易云音乐","Could not open NetEase Cloud Music"),4000);
#endif
  }

  void addNeteaseLink() {
    bool accepted = false;
    auto* parent = status_->window();
    const QString link = QInputDialog::getText(parent,label("添加网易云链接","Add NetEase link"),
        label("粘贴可免费播放的网易云歌单或播客链接（仅限非 VIP 内容）",
              "Paste a NetEase playlist or podcast link with free-to-play tracks (no VIP content)."),
        QLineEdit::Normal,{},&accepted);
    if (!accepted) return;
    const auto page = neteasePage(link);
    if (page.isEmpty()) {
      status_->showMessage(label("请输入 music.163.com 的歌单或电台链接",
                                "Enter a playlist or radio URL from music.163.com"),5000);
      return;
    }
    const auto name = QInputDialog::getText(parent,label("收藏名称","Bookmark name"),
        label("给这个入口起个名字","Name this shortcut"),QLineEdit::Normal,{},&accepted).trimmed();
    if (!accepted) return;
    auto settings = app_settings();
    auto bookmarks = settings.value("focus/radioBookmarks").toMap();
    bookmarks.insert(page.toString(),name.isEmpty() ? label("我的网易云收藏","My NetEase collection") : name.left(70));
    settings.setValue("focus/radioBookmarks",bookmarks);
    status_->showMessage(label("链接已保存到「在线音乐」","Link saved in Online music"),4500);
  }

  void updateRadioMenu(QMenu* menu) {
    menu->clear();
    const auto playlist = label("冒险岛 AI 翻奏音乐 BGM","MapleStory AI Covers BGM");
    const QUrl radio(QStringLiteral("https://music.163.com/#/djradio?id=1502968985"));
    menu->addAction(playlist,this,[this,radio,playlist] { openRadio(radio,playlist); });
    const auto podcast = label("老罗的十字路口", "Luo Yonghao’s Crossroads");
    const auto crossroads = neteasePage(QStringLiteral("https://music.163.com/djradio?id=1228129846"));
    menu->addAction(podcast, this, [this, crossroads, podcast] { openRadio(crossroads, podcast); });
    const auto bookmarks = app_settings().value("focus/radioBookmarks").toMap();
    for (auto it = bookmarks.cbegin(); it != bookmarks.cend(); ++it) {
      const auto url = neteasePage(it.key());
      if (url.isEmpty() || url == radio || url == crossroads) continue;
      const auto name = it.value().toString();
      menu->addAction(name,this,[this,url,name] { openRadio(url,name); });
    }
    menu->addSeparator();
#ifdef Q_OS_MACOS
    if (auto* window = qobject_cast<QMainWindow*>(status_->window()); window && radioReady_) {
      const auto command = [this, window](QString action) {
        if (action == "prev" || action == "next" || action.startsWith("track:")) {
          pauseAmbienceForRadio();
          radioPlaying_ = true;
          updateRadioButton();
        }
        control_focus_radio(*window, action);
      };
      menu->addAction(label("上一首","Previous track"),menu,[command] { command(QStringLiteral("prev")); });
      menu->addAction(label("下一首","Next track"),menu,[command] { command(QStringLiteral("next")); });
      auto* modes = menu->addMenu(label("播放方式","Playback mode"));
      auto* mode_group = new QActionGroup(modes);
      for (const auto& [id,zh,en] : {std::tuple{"sequence","顺序播放","Play in order"},
                                    {"repeat","列表循环","Repeat playlist"},
                                    {"one","单曲循环","Repeat track"},
                                    {"shuffle","随机播放","Shuffle"}}) {
        auto* item = modes->addAction(label(zh,en));
        item->setCheckable(true);
        item->setChecked(app_settings().value("focus/radioMode","sequence").toString() == QLatin1String(id));
        mode_group->addAction(item);
        connect(item,&QAction::triggered,modes,[id,command] {
          app_settings().setValue("focus/radioMode",QLatin1String(id));
          command(QStringLiteral("mode:") + QLatin1String(id));
        });
      }
      auto* tracks = menu->addMenu(label("当前歌单曲目","Tracks"));
      auto* waiting = tracks->addAction(label("正在读取曲目…","Loading tracks…"));
      waiting->setEnabled(false);
      read_focus_radio_tracks(*window, [target=QPointer<QMenu>(tracks),command](QStringList titles,int current) {
        if (!target) return;
        target->clear();
        if (titles.isEmpty()) {
          target->addAction(label("此来源未提供曲目列表","The source did not expose its tracks"))->setEnabled(false);
          return;
        }
        for (int i=0; i<titles.size(); ++i)
          target->addAction((i==current ? QStringLiteral("▶  ") : QString()) + titles[i],target,[command,i] {
            command(QStringLiteral("track:%1").arg(i));
          });
      });
    }
#endif
    menu->addAction(label("添加网易云链接…","Add NetEase link…"),this,[this] {
      if (popup_) popup_->close();
      QTimer::singleShot(0,this,[this] { addNeteaseLink(); });
    });
  }

  void showPopup(bool audio) {
    if (popup_) { popup_->close(); return; }
    auto* panel = new QFrame(this,Qt::Popup);
    popup_ = panel;
    panel->setAttribute(Qt::WA_DeleteOnClose);
    panel->setObjectName(QStringLiteral("studioFocusPopup"));
    set_themed_style(*panel, QStringLiteral(
        "QFrame#studioFocusPopup{background:@panel_inset_bg;border:1px solid @field_border;border-radius:10px;}"
        "QLabel{color:@text_primary;} QPushButton{padding:4px 8px;border-radius:5px;}"
        "QPushButton:hover{background:@button_hover_bg;}"
        "QPushButton#focusAudioPlay,QPushButton#studioFocusPrimary{background:@accent;color:@text_on_accent;border:1px solid @accent;}"
        "QPushButton#focusAudioPlay{border-radius:19px;padding:0;}"
        "QPushButton#focusAudioPlay:hover,QPushButton#studioFocusPrimary:hover{border-color:@text_on_accent;}"
        "QPushButton[focusScene=\"true\"]{border:1px solid @field_border;background:@field_bg;}"
        "QPushButton[focusScene=\"true\"]:hover{background:@button_hover_bg;}"
        "QPushButton[focusScene=\"true\"]:checked{border-color:@accent;background:@tab_selected_bg;color:@text_primary;}"
        "QPushButton[focusScene=\"true\"]:disabled,QPushButton#focusAudioPlay:disabled{background:@field_bg;color:@text_secondary;border-color:@field_border;}"
        "QSlider::groove:horizontal{height:4px;border-radius:2px;background:@field_border;}"
        "QSlider::sub-page:horizontal{border-radius:2px;background:@accent;}"
        "QSlider::handle:horizontal{width:10px;margin:-4px 0;border-radius:6px;"
        "background:@text_primary;border:1px solid @field_border;}"
        "QSlider::handle:horizontal:hover{border-color:@accent;}"
        "QLabel#focusTimerReadout{font-size:31px;font-weight:600;}"
        "QLabel[focusSecondary=\"true\"]{color:@text_secondary;}"
        "QProgressBar#focusProgress{background:@field_bg;border:1px solid @field_border;border-radius:3px;}"
        "QProgressBar#focusProgress::chunk{background:@accent;border-radius:2px;}"));
    auto* page = new QVBoxLayout(panel);
    page->setContentsMargins(10,9,10,9);
    page->setSpacing(7);
    if (audio) {
      panel->setMinimumWidth(348);
      auto* controls = new QHBoxLayout;
      controls->setSpacing(8);
      soundToggle_ = new QPushButton(panel);
      soundToggle_->setObjectName("focusAudioPlay");
      soundToggle_->setFixedSize(38,38);
      soundToggle_->setIconSize({20,20});
      controls->addWidget(soundToggle_);
      auto* current = new QVBoxLayout;
      current->setSpacing(0);
      mixCaption_ = new QLabel(panel);
      auto titleFont = mixCaption_->font();
      titleFont.setBold(true);
      mixCaption_->setFont(titleFont);
      playingState_ = new QLabel(panel);
      playingState_->setProperty("focusSecondary", true);
      current->addWidget(mixCaption_);
      current->addWidget(playingState_);
      controls->addLayout(current,1);
      connect(soundToggle_, &QPushButton::clicked, panel, [this] { togglePlayback(); });
      page->addLayout(controls);

      auto* grid = new QGridLayout;
      grid->setSpacing(4);
      for (int i = 0; i < int(scenes.size()); ++i) {
        const auto scene = scenes[static_cast<std::size_t>(i)];
        const int index = int(scene.sound);
        auto* button = new QPushButton(label(scene.zh,scene.en),panel);
        button->setObjectName(QStringLiteral("focusScene%1").arg(index));
        button->setProperty("focusScene",true);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        sceneButtons_[index] = button;
        grid->addWidget(button,i/3,i%3);
        connect(button, &QPushButton::clicked, panel, [this,index](bool selected) {
          selectTrack(index, selected);
        });
      }
      page->addLayout(grid);

      // Keep the popup anchored above the status bar as mix rows are selected.
      auto* mixer = new QWidget(panel);
      auto* tracks = new QVBoxLayout(mixer);
      tracks->setContentsMargins(0,0,0,0);
      tracks->setSpacing(3);
      mixer->setFixedHeight(3 * 26 + 2 * tracks->spacing());
      for (qsizetype i = 0; i < maxTracks; ++i) {
        auto* track = new QWidget(mixer);
        trackRows_[i] = track;
        track->setFixedHeight(26);
        auto* row = new QHBoxLayout(track);
        row->setContentsMargins(0,0,0,0);
        trackLabels_[i] = new QLabel(track);
        trackLabels_[i]->setMinimumWidth(86);
        row->addWidget(trackLabels_[i]);
        auto* slider = new QSlider(Qt::Horizontal,track);
        slider->setObjectName(QStringLiteral("focusTrackVolume%1").arg(i));
        trackSliders_[i] = slider;
        slider->setRange(0,100);
        row->addWidget(slider,1);
        volumeLabels_[i] = new QLabel(track);
        volumeLabels_[i]->setMinimumWidth(38);
        volumeLabels_[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(volumeLabels_[i]);
        tracks->addWidget(track);
        connect(slider, &QSlider::valueChanged, panel, [this,i](int value) {
          if (i >= mix_.size()) return;
          const int index = mix_[i];
          volumes_[index] = value;
          app_settings().setValue(QStringLiteral("focus/trackVolumes/%1").arg(index),value);
          if (active_.contains(index)) updateTrackVolume(index);
          volumeLabels_[i]->setText(QString::number(value) + '%');
        });
      }
      tracks->addStretch();
      page->addWidget(mixer);
      updateMixRows();
    } else {
      panel->setMinimumWidth(260);
      phaseCaption_ = new QLabel(panel);
      phaseCaption_->setAlignment(Qt::AlignCenter);
      phaseCaption_->setProperty("focusSecondary",true);
      page->addWidget(phaseCaption_);
      timerReadout_ = new QLabel(panel);
      timerReadout_->setObjectName("focusTimerReadout");
      timerReadout_->setAlignment(Qt::AlignCenter);
      auto face = QFontDatabase::systemFont(QFontDatabase::FixedFont);
      face.setPointSize(30);
      face.setWeight(QFont::DemiBold);
      timerReadout_->setFont(face);
      page->addWidget(timerReadout_);
      progress_ = new QProgressBar(panel);
      progress_->setObjectName("focusProgress");
      progress_->setAccessibleName(label("本轮进度","Session progress"));
      progress_->setRange(0,1000);
      progress_->setTextVisible(false);
      progress_->setFixedHeight(6);
      page->addWidget(progress_);
      auto* durations = new QFormLayout;
      const auto spin = [panel,durations](QString caption, const char* key, int initial) {
        auto* field = new QSpinBox(panel);
        field->setRange(1,120);
        field->setValue(app_settings().value(key,initial).toInt());
        QObject::connect(field,&QSpinBox::valueChanged,panel,[key](int value){app_settings().setValue(key,value);});
        durations->addRow(caption,field);
      };
      spin(label("专注分钟","Focus minutes"),"focus/minutes",25);
      spin(label("休息分钟","Break minutes"),"focus/breakMinutes",5);
      page->addLayout(durations);
      auto* link = new QCheckBox(label("专注时播放环境声","Play background audio during focus"),panel);
      link->setChecked(linked());
      connect(link,&QCheckBox::toggled,panel,[](bool on){app_settings().setValue("focus/linkSound",on);});
      page->addWidget(link);
      auto* controls = new QHBoxLayout;
      primary_ = new QPushButton(panel);
      primary_->setObjectName("studioFocusPrimary");
      stop_ = new QPushButton(label("结束","End"),panel);
      stop_->setObjectName("studioFocusEnd");
      controls->addWidget(stop_);
      controls->addWidget(primary_);
      connect(primary_,&QPushButton::clicked,panel,[this] {
        if (phase_ == Phase::Idle) start(Phase::Focus);
        else if (phase_ == Phase::ReadyForBreak) start(Phase::Break);
        else pauseOrResume();
      });
      connect(stop_,&QPushButton::clicked,panel,[this] {
        phase_ = Phase::Idle; stopLinked(); updateLabels();
      });
      page->addLayout(controls);
    }
    updateLabels();
    panel->adjustSize();
    auto* anchor = audio ? soundButton_ : timerButton_;
    const auto p = anchor->mapToGlobal(QPoint(0,0));
    const auto bounds = anchor->screen()->availableGeometry();
    panel->move(std::clamp(p.x(),bounds.left(),std::max(bounds.left(),bounds.right()-panel->width())),
                std::max(bounds.top(),p.y()-panel->height()-5));
    panel->show();
  }

  QStatusBar* status_;
  QToolButton *timerButton_, *soundButton_, *playbackButton_;
  QToolButton* radioButton_ = nullptr;
  QToolButton* radioPlayButton_ = nullptr;
  QPointer<QFrame> popup_;
  QPointer<QLabel> timerReadout_, phaseCaption_, mixCaption_, playingState_;
  QPointer<QProgressBar> progress_;
  QPointer<QPushButton> primary_, stop_, soundToggle_;
  QElapsedTimer timer_, lastRest_;
  QTimer ticker_;
  QVariantAnimation fade_;
  QHash<int,QByteArray> sounds_;
  QHash<int,int> volumes_;
  QHash<int,double> trackGains_;
  QHash<int,QVariantAnimation*> trackFades_;
  QList<int> mix_;
  QSet<int> active_;
  QHash<int,QPointer<QPushButton>> sceneButtons_;
  std::array<QPointer<QWidget>,maxTracks> trackRows_;
  std::array<QPointer<QSlider>,maxTracks> trackSliders_;
  std::array<QPointer<QLabel>,maxTracks> trackLabels_, volumeLabels_;
  Phase phase_{Phase::Idle};
  qint64 remaining_{}, phaseDuration_{};
  double gain_{};
  bool paused_{}, playing_{}, linkedPlayback_{};
  bool radioReady_{}, radioPlaying_{};
  QString radioTitle_;
};
}
