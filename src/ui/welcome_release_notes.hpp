#pragma once
#include <QFrame>
#include <functional>

class QBoxLayout;
namespace patchy::ui {
class WelcomeReleaseNotes final : public QFrame {
 public:
  explicit WelcomeReleaseNotes(QWidget* parent);
  void retranslate();
 protected:
  void resizeEvent(QResizeEvent* event) override;
 private:
  QBoxLayout* lead_ = nullptr;
  std::function<void()> update_text_;
};
}
