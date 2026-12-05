#include <QMainWindow>
#include <QStringList>
#include <QTimer>
#include <functional>
#include "ui/app_settings.hpp"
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
  explicit RadioPlayer(QMainWindow& window) : QObject(&window) {
    setObjectName(QStringLiteral("focusNativeRadio"));
    auto* config = [WKWebViewConfiguration new];
    config.websiteDataStore = WKWebsiteDataStore.nonPersistentDataStore;
    config.mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeNone;
    const auto mode = app_settings().value("focus/radioMode", "sequence").toString();
    const auto settings = QStringLiteral("window.patchyMode=%1;").arg(
        mode=="one" ? QStringLiteral("'one'") : mode=="repeat" ? QStringLiteral("'repeat'")
        : mode=="shuffle" ? QStringLiteral("'shuffle'") : QStringLiteral("'sequence'"));
    NSString* behavior = @R"JS(
      (() => {
        const player = () => document.querySelector('audio,video');
        const tracks = () => [...document.querySelectorAll('#song-list [data-action=playByIndex], #list-box [data-action=playByIndex]')];
        const current = rows => rows.findIndex(row => row.matches('.z-sel,.active,.selected') ||
                                                      row.closest('.z-sel,.active,.selected'));
        window.patchyFade = (volume, pause = false, duration = 420) => {
          const media = player();
          if (!media) return;
          window.clearInterval(window.patchyVolumeTimer);
          const from = media.volume, start = performance.now();
          window.patchyVolumeTimer = window.setInterval(() => {
            const t = Math.min(1, (performance.now()-start)/duration);
            media.volume = from + (volume-from)*(.5-.5*Math.cos(Math.PI*t));
            if (t === 1) { window.clearInterval(window.patchyVolumeTimer); if (pause) media.pause(); }
          }, 16);
        };
        const finishing = new WeakSet();
        document.addEventListener('play', event => {
          if (!(event.target instanceof HTMLMediaElement)) return;
          finishing.delete(event.target);
          event.target.volume = 0;
          window.patchyFade(1);
        }, true);
        document.addEventListener('timeupdate', event => {
          const media = event.target;
          if (!(media instanceof HTMLMediaElement) || media.paused) return;
          const remaining = (media.duration - media.currentTime) / media.playbackRate;
          if (remaining > 0 && remaining <= .65 && !finishing.has(media) && media.volume > 0) {
            finishing.add(media);
            window.patchyFade(0, false, Math.max(16, remaining * 1000));
          }
        }, true);
        document.addEventListener('seeked', event => {
          const media = event.target;
          if (media instanceof HTMLMediaElement && finishing.has(media) && media.duration - media.currentTime > 1) {
            finishing.delete(media);
            if (!media.paused) window.patchyFade(1);
          }
        }, true);
        const playbackTimeout = 12000;
        let waiting = 0;
        let failed = 0;
        const cancelWait = () => {
          window.clearTimeout(waiting);
          waiting = 0;
        };
        const selectTrack = (index, manual = false) => {
          cancelWait();
          if (manual) failed = 0;
          const rows = tracks();
          if (!rows[index]) return false;
          rows[index].click();
          waiting = window.setTimeout(() => {
            waiting = 0;
            const media = player();
            if (current(tracks()) === index && media && !media.paused && media.currentTime > 0.1) {
              failed = 0;
              return;
            }
            const available = tracks().length;
            if (++failed >= available) return;
            const next = index + 1;
            if (next < available) selectTrack(next);
            else if (window.patchyMode === 'repeat' || window.patchyMode === 'shuffle') selectTrack(0);
          }, playbackTimeout);
          return true;
        };
        window.patchyCancelTrackWait = cancelWait;
        document.addEventListener('playing', event => {
          if (!(event.target instanceof HTMLMediaElement)) return;
          cancelWait();
          failed = 0;
        }, true);
        document.addEventListener('ended', event => {
          if (!(event.target instanceof HTMLMediaElement)) return;
          const rows = tracks(), now = current(rows), mode = window.patchyMode;
          if (now < 0 || !rows.length) return;
          event.stopImmediatePropagation();
          if (mode === 'one') {
            event.target.currentTime = 0;
            event.target.play().catch(() => selectTrack(now + 1));
          } else if (mode === 'shuffle' && rows.length > 1) {
            selectTrack((now + 1 + Math.floor(Math.random() * (rows.length - 1))) % rows.length);
          } else if (now + 1 < rows.length) {
            selectTrack(now + 1);
          } else if (mode === 'repeat') {
            selectTrack(0);
          }
        }, true);
        window.patchyRadioTracks = () => {
          const rows = tracks();
          return {names:rows.map(r => (r.querySelector('.song-name,.name,[title]')?.textContent || r.textContent).trim().replace(/\s+/g,' ')),
                  current:current(rows)};
        };
        window.patchyRadioTrack = index => selectTrack(index, true);
        window.patchyStartUnplayed = () => {
          if (player()?.currentTime > 0.1) return false;
          return selectTrack(Math.max(0, current(tracks())), true);
        };
        window.patchyRadioStep = step => {
          const rows = tracks();
          const now = current(rows);
          if (!rows.length) return false;
          return selectTrack(now < 0 ? 0 : (now + step + rows.length) % rows.length, true);
        };
      })();
    )JS";
    [config.userContentController addUserScript:[[WKUserScript alloc]
      initWithSource:[settings.toNSString() stringByAppendingString:behavior]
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

  bool toggle() {
    desired_ = !desired_;
    const auto request = ++sequence_;
    if (!desired_) {
      [web_ evaluateJavaScript:@"window.patchyCancelTrackWait?.(); window.patchyFade?.(0,true)" completionHandler:nil];
      QTimer::singleShot(450,this,[this,request] {
        if (sequence_ != request || desired_) return;
        [web_ evaluateJavaScript:@"document.querySelector('#player [data-action=pause]')?.click()" completionHandler:nil];
        [web_ setAllMediaPlaybackSuspended:YES completionHandler:nil];
      });
    } else {
      __weak WKWebView* view = web_;
      [web_ setAllMediaPlaybackSuspended:NO completionHandler:^{
        [view evaluateJavaScript:@"if (!window.patchyStartUnplayed?.()) document.querySelector('#player [data-action=play]')?.click(); window.patchyFade?.(1)" completionHandler:nil];
      }];
    }
    return desired_;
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

bool show_focus_radio(QMainWindow& window, const QUrl& page, const QString&) {
  delete player(window);
  auto* radio = new RadioPlayer(window);
  radio->load(page);
  return true;
}

bool toggle_focus_radio(QMainWindow& window) {
  if (auto* radio = player(window)) return radio->toggle();
  return false;
}
void control_focus_radio(QMainWindow& window, const QString& action) {
  if (auto* radio = player(window)) radio->control(action);
}

void read_focus_radio_tracks(QMainWindow& window, std::function<void(QStringList,int)> callback) {
  if (auto* radio = player(window)) radio->tracks(std::move(callback));
  else callback({}, -1);
}
}  // namespace patchy::ui
