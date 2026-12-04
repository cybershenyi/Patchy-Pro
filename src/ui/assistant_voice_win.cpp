#include "ui/assistant_voice.hpp"
#include <windows.h>
#include <mmsystem.h>
#include <QTimer>
#include <QUuid>
namespace patchy::ui {
class WinVoice final : public AssistantVoice {
public:
  QString name="patchy"+QUuid::createUuid().toString(QUuid::Id128), path;
  bool opened{};
  MCIERROR command(QString text){return mciSendStringW(text.toStdWString().c_str(),nullptr,0,nullptr);}
  void stop() override {
    if(!opened)return;
    command("stop "+name);command("save "+name+" \""+path+"\"");command("close "+name);opened=false;
  }
  ~WinVoice() override {stop();}
};
std::unique_ptr<AssistantVoice> start_assistant_voice(const QString& path,std::function<void(QString)> ready){
  auto r=std::make_unique<WinVoice>();r->path=path;
  r->opened=!r->command("open new type waveaudio alias "+r->name);
  bool ok=r->opened&&!r->command("set "+r->name+" time format milliseconds bitspersample 16 channels 1 samplespersec 16000")&&!r->command("record "+r->name);
  QTimer::singleShot(0,[ok,ready]{ready(ok?QString{}:QStringLiteral("无法打开麦克风，请检查录音权限"));});return r;
}
}
