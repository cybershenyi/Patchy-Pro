#include "ui/assistant_voice.hpp"
#include "ui/photo_critique.hpp"
#import <AVFoundation/AVFoundation.h>
#include <QObject>
#include <cmath>
#include <QPointer>
namespace patchy::ui {
class MacVoice final : public QObject, public AssistantVoice {
public:
  AVAudioRecorder* recorder=nil;
  double level() override { [recorder updateMeters]; return recorder ? std::pow(10.,[recorder peakPowerForChannel:0]/20.) : 0.; }
  void stop() override { [recorder stop]; }
  ~MacVoice() override {stop();}
};
std::unique_ptr<AssistantVoice> start_assistant_voice(const QString& path,std::function<void(QString)> ready) {
  auto result=std::make_unique<MacVoice>();QPointer<MacVoice> owner=result.get();
  NSString* destination=[path.toNSString() copy];
  [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted){
    dispatch_async(dispatch_get_main_queue(),^{
      if(!owner)return;
      if(!granted){ready(assistant_text("请在系统设置中允许 Patchy 使用麦克风", "Allow Patchy to use the microphone in System Settings."));return;}
      NSError* error=nil;
      NSDictionary* settings=@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@16000,
        AVNumberOfChannelsKey:@1,AVLinearPCMBitDepthKey:@16,AVLinearPCMIsFloatKey:@NO};
      owner->recorder=[[AVAudioRecorder alloc] initWithURL:[NSURL fileURLWithPath:destination] settings:settings error:&error];
      [owner->recorder setMeteringEnabled:YES];
      ready([owner->recorder record] ? QString{} : assistant_text("麦克风无法录音", "The microphone could not record."));
    });
  }];
  return result;
}
}
