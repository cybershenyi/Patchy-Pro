#pragma once
#include <QString>
#include <functional>
#include <memory>
namespace patchy::ui {
class AssistantVoice {
public:
  virtual ~AssistantVoice()=default;
  virtual void stop()=0;
  virtual double level()=0;
};
std::unique_ptr<AssistantVoice> start_assistant_voice(const QString& path,std::function<void(QString)> ready);
}
