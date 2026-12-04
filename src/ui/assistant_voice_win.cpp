#include "ui/assistant_voice.hpp"
#include <windows.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <QTimer>
#include <QUuid>
namespace patchy::ui {
class WinVoice final : public AssistantVoice {
public:
  QString name="patchy"+QUuid::createUuid().toString(QUuid::Id128), path;
  bool opened{};
  IAudioMeterInformation* meter{};
  WinVoice() {
    IMMDeviceEnumerator* enumerator{};
    IMMDevice* device{};
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&enumerator)))) {
      if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eCapture,eConsole,&device))) {
        device->Activate(__uuidof(IAudioMeterInformation),CLSCTX_INPROC_SERVER,nullptr,reinterpret_cast<void**>(&meter));
        device->Release();
      }
      enumerator->Release();
    }
  }
  double level() override { float peak=0; if(meter) meter->GetPeakValue(&peak); return peak; }
  MCIERROR command(QString text){return mciSendStringW(text.toStdWString().c_str(),nullptr,0,nullptr);}
  void stop() override {
    if(!opened)return;
    command("stop "+name);command("save "+name+" \""+path+"\"");command("close "+name);opened=false;
  }
  ~WinVoice() override {stop(); if(meter) meter->Release();}
};
std::unique_ptr<AssistantVoice> start_assistant_voice(const QString& path,std::function<void(QString)> ready){
  auto r=std::make_unique<WinVoice>();r->path=path;
  r->opened=!r->command("open new type waveaudio alias "+r->name);
  bool ok=r->opened&&!r->command("set "+r->name+" time format milliseconds bitspersample 16 channels 1 samplespersec 16000")&&!r->command("record "+r->name);
  QTimer::singleShot(0,[ok,ready]{ready(ok?QString{}:QStringLiteral("无法打开麦克风，请检查录音权限"));});return r;
}
}
