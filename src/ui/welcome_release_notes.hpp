#pragma once
#include <QFrame>
#include <functional>

namespace patchy::ui {
class WelcomeReleaseNotes final : public QFrame {
 public:
  explicit WelcomeReleaseNotes(QWidget* parent);
  void retranslate();
 private:
  std::function<void()> update_text_;
};
}
