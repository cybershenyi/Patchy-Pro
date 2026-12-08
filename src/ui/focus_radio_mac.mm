#include "ui/focus_radio_script.hpp"
#include <QGuiApplication>
#include <QMainWindow>
#include <QDialog>
#include <QVBoxLayout>
#include <QDesktopServices>
#include <QPushButton>
#include <QStringList>
#include <QTimer>
#include <functional>
#include "ui/app_settings.hpp"
#include "ui/focus_radio.hpp"
#include <algorithm>
#include <cmath>
#include <climits>
#include <QObject>
#include <QUrl>
#include <QUrlQuery>

#import <WebKit/WebKit.h>
#import <QuartzCore/QuartzCore.h>

@interface PatchyRadioNavigation : NSObject <WKNavigationDelegate>
@end

@implementation PatchyRadioNavigation
- (void)webView:(WKWebView*)view decidePolicyForNavigationAction:(WKNavigationAction*)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))decide {
  if (!action.targetFrame || action.targetFrame.isMainFrame) {
    NSURL* url = action.request.URL;
    const BOOL player = [url.scheme isEqualToString:@"https"] &&
        [url.host isEqualToString:@"music.163.com"] &&
        [url.path isEqualToString:@"/outchain/player"];
    decide(player ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
    return;
  }
  decide(WKNavigationActionPolicyAllow);
}
@end

namespace patchy::ui {
namespace {
class RadioPlayer final : public QObject {
public:
  RadioPlayer(QMainWindow& window, const QUrl& page) : QObject(&window) {
    setObjectName(QStringLiteral("focusNativeRadio"));
    auto* config = [WKWebViewConfiguration new];
    config.websiteDataStore = WKWebsiteDataStore.nonPersistentDataStore;
    config.mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeNone;

    [config.userContentController addUserScript:[[WKUserScript alloc]
      initWithSource:radio_page_script(page).toNSString()
        injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:YES]];

    navigation_ = [PatchyRadioNavigation new];
    web_ = [[WKWebView alloc] initWithFrame:NSMakeRect(0, 0, 440, 430) configuration:config];
    web_.navigationDelegate = navigation_;
    // The system player needs a view in the window hierarchy for its media session.
    // Its web UI is fully covered by the existing content view's clipping bounds.
    auto* host = (__bridge NSView*)reinterpret_cast<void*>(window.winId());
    clip_ = [[NSView alloc] initWithFrame:NSMakeRect(-441, 0, 440, 430)];
    clip_.wantsLayer = YES;
    clip_.layer.masksToBounds = YES;
    [clip_ addSubview:web_];
    [host addSubview:clip_ positioned:NSWindowBelow relativeTo:nil];
  }

  ~RadioPlayer() override {
    [web_ stopLoading];
    [clip_ removeFromSuperview];
  }

  void load(const QUrl& share) {
    desired_ = false;
    ++sequence_;
    const QUrl source(share.fragment());
    const auto id = QUrlQuery(source).queryItemValue(QStringLiteral("id"));
    const int type = source.path() == QStringLiteral("/djradio") ? 4 : 0;
    const auto embed = QStringLiteral("https://music.163.com/outchain/player?type=%1&id=%2&auto=0&height=430")
        .arg(type).arg(id);
    [web_ loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:embed.toNSString()]]];
  }

  void setPlaying(bool playing) {
    desired_ = playing;
    const auto request = ++sequence_;
    if (!desired_) {
      [web_ evaluateJavaScript:@"if(window.patchyResume) window.patchyResume.playing=false; window.patchyCancelTrackWait?.(); window.patchyFade?.(0,true)" completionHandler:nil];
      QTimer::singleShot(450,this,[this,request] {
        if (sequence_ != request || desired_) return;
        [web_ evaluateJavaScript:@"document.querySelector('#player [data-action=pause]')?.click()" completionHandler:nil];
        [web_ setAllMediaPlaybackSuspended:YES completionHandler:nil];
      });
    } else {
      __weak WKWebView* view = web_;
      [web_ setAllMediaPlaybackSuspended:NO completionHandler:^{
        [view evaluateJavaScript:@"if (!window.patchyStartUnplayed?.()) document.querySelector('#player [data-action=play]')?.click(); window.patchyFade?.(window.patchyGain ?? 1)" completionHandler:nil];
      }];
    }
  }

  void control(const QString& action) {
    QString script;
    const bool startsPlayback = action == "prev" || action == "next" || action.startsWith("track:");
    if (action == "prev" || action == "next")
      script = QStringLiteral("if (!window.patchyRadioStep?.(%1)) document.querySelector('#player [data-action=%2]')?.click()")
                   .arg(action == "prev" ? -1 : 1).arg(action);
    else if (action.startsWith("track:")) {
      bool ok = false;
      const auto index = action.mid(6).toInt(&ok);
      if (ok && index >= 0) script = QStringLiteral("window.patchyRadioTrack?.(%1)").arg(index);
    } else if (action.startsWith("mode:")) {
      const auto mode = action.mid(5);
      if (QStringList{"sequence","repeat","one","shuffle"}.contains(mode))
        script = QStringLiteral("window.patchyMode='%1'").arg(mode);
    }
    if (script.isEmpty()) return;
    if (startsPlayback) {
      desired_ = true;
      ++sequence_;
      __weak WKWebView* view = web_;
      NSString* command = script.toNSString();
      [web_ setAllMediaPlaybackSuspended:NO completionHandler:^{
        [view evaluateJavaScript:command completionHandler:nil];
      }];
    } else {
      [web_ evaluateJavaScript:script.toNSString() completionHandler:nil];
    }
  }

  void tracks(std::function<void(QStringList,int)> callback) {
    [web_ evaluateJavaScript:@"window.patchyRadioTracks?.()" completionHandler:^(id value, NSError*) {
      QStringList titles;
      int index = -1;
      if ([value isKindOfClass:NSDictionary.class]) {
        NSDictionary* map = value;
        NSArray* names = map[@"names"];
        if ([names isKindOfClass:NSArray.class])
          for (id item in names) if ([item isKindOfClass:NSString.class])
            titles.append(QString::fromNSString(item));
        if ([map[@"current"] isKindOfClass:NSNumber.class]) index = [map[@"current"] intValue];
      }
      callback(titles, index);
    }];
  }

  void playback(std::function<void(FocusRadioPlayback)> callback) {
    [web_ evaluateJavaScript:@"window.patchyRadioState?.()" completionHandler:^(id value, NSError*) {
      FocusRadioPlayback state;
      if ([value isKindOfClass:NSDictionary.class]) {
        NSDictionary* map = value;
        const auto number = [map](NSString* key) -> NSNumber* {
          id field = map[key];
          return [field isKindOfClass:NSNumber.class] ? field : nil;
        };
        const auto seconds = [number(@"seconds") doubleValue];
        const auto duration = [number(@"duration") doubleValue];
        if (std::isfinite(seconds) && seconds >= 0 && seconds < INT_MAX) state.seconds = qint64(seconds);
        if (std::isfinite(duration) && duration > 0 && duration < INT_MAX) state.duration = qint64(duration);
        if (NSNumber* index = number(@"track")) state.track = index.intValue;
        state.playing = [number(@"playing") boolValue];
        state.seekable = state.duration > 0 && [number(@"seekable") boolValue];
      }
      callback(state);
    }];
  }

  void seek(qint64 seconds, std::function<void(bool)> callback) {
    const auto command = QStringLiteral("window.patchyRadioSeek?.(%1)").arg(std::max<qint64>(0, seconds));
    [web_ evaluateJavaScript:command.toNSString() completionHandler:^(id value, NSError* error) {
      callback(!error && [value isKindOfClass:NSNumber.class] && [value boolValue]);
    }];
  }

  void setVolume(int volume) {
    const auto command = QStringLiteral("window.patchyRadioVolume?.(%1/100)").arg(std::clamp(volume, 0, 100));
    [web_ evaluateJavaScript:command.toNSString() completionHandler:nil];
  }

private:
  PatchyRadioNavigation* navigation_ = nil;
  WKWebView* web_ = nil;
  NSView* clip_ = nil;
  bool desired_ = false;
  unsigned sequence_ = 0;
};

RadioPlayer* player(QMainWindow& window) {
  return static_cast<RadioPlayer*>(window.findChild<QObject*>(QStringLiteral("focusNativeRadio"),
      Qt::FindDirectChildrenOnly));
}
}

bool show_playlist_embed(QMainWindow& window, const QUrl& page, const QString& title) {
  if (QGuiApplication::platformName() != QStringLiteral("cocoa")) return false;
  QUrl embed = page.adjusted(QUrl::RemoveQuery | QUrl::RemoveFragment);
  if (embed.host() == "open.spotify.com") {
    auto segments = embed.path().split('/', Qt::SkipEmptyParts);
    if (!segments.isEmpty() && segments.first().startsWith("intl-")) segments.removeFirst();
    if (segments.size() != 2) return false;
    embed.setPath("/embed/" + segments.join('/'));
  } else if (embed.host() == "music.apple.com") {
    embed.setHost("embed.music.apple.com");
  } else return false;
  if (auto* previous = window.findChild<QDialog*>("officialPlaylistPlayer")) previous->close();
  auto* dialog = new QDialog(&window);
  dialog->setObjectName("officialPlaylistPlayer");
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(title);
  auto* layout = new QVBoxLayout(dialog);
  auto* container = new QWidget(dialog);
  layout->addWidget(container, 1);
  auto* open = new QPushButton(page.host() + QStringLiteral(" ↗"), dialog);
  layout->addWidget(open);
  QObject::connect(open, &QPushButton::clicked, dialog, [page] { QDesktopServices::openUrl(page); });
  dialog->resize(440, 490);
  dialog->show();
  NSView* host = (__bridge NSView*)reinterpret_cast<void*>(container->winId());
  auto* web = [[WKWebView alloc] initWithFrame:host.bounds];
  web.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  [host addSubview:web];
  [web loadRequest:[NSURLRequest requestWithURL:embed.toNSURL()]];
  return true;
}

bool show_focus_radio(QMainWindow& window, const QUrl& page, const QString&) {
  // On Qt's offscreen backend winId() is not an NSView.
  if (QGuiApplication::platformName() != QStringLiteral("cocoa")) return false;
  delete player(window);
  auto* radio = new RadioPlayer(window, page);
  radio->load(page);
  return true;
}

void set_focus_radio_playing(QMainWindow& window, bool playing) {
  if (auto* radio = player(window)) radio->setPlaying(playing);
}
void control_focus_radio(QMainWindow& window, const QString& action) {
  if (auto* radio = player(window)) radio->control(action);
}

void read_focus_radio_tracks(QMainWindow& window, std::function<void(QStringList,int)> callback) {
  if (auto* radio = player(window)) radio->tracks(std::move(callback));
  else callback({}, -1);
}
void read_focus_radio_playback(QMainWindow& window, std::function<void(FocusRadioPlayback)> callback) {
  if (auto* radio = player(window)) radio->playback(std::move(callback));
  else callback({});
}

void seek_focus_radio(QMainWindow& window, qint64 seconds, std::function<void(bool)> callback) {
  if (auto* radio = player(window)) radio->seek(seconds, std::move(callback));
  else callback(false);
}

void set_focus_radio_volume(QMainWindow& window, int volume) {
  if (auto* radio = player(window)) radio->setVolume(volume);
}
}  // namespace patchy::ui
