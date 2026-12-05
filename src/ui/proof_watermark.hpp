#pragma once
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QString>

class QPainter;
class QWidget;
namespace patchy {
class Document;
}
namespace patchy::ui {
struct ProofWatermark {
  bool enabled{false};
  QString design{"review"};
  QString text;
  int scale{100};
  int angle{-30};
  int opacity{30};
  int inks{1}; // Black, green, blue, red, white.
  int corner{3};
  bool english_preset{false};
  friend bool operator==(const ProofWatermark &,
                         const ProofWatermark &) = default;
  QJsonObject json() const;
  static ProofWatermark from_json(const QJsonObject &);
};
class ProofWatermarks final : public QObject {
  Q_OBJECT
public:
  static ProofWatermarks &instance();
  const ProofWatermark &current() const { return current_; }
  const QImage &tile() const { return tile_; }
  void apply(ProofWatermark mark);
signals:
  void changed();

private:
  ProofWatermarks();
  ProofWatermark current_;
  QImage tile_;
};
QImage proof_watermark_tile(const ProofWatermark &);
void draw_proof_watermark(QPainter &, QSize, const ProofWatermark &,
                          const QImage &);
void add_proof_watermark(Document &, const ProofWatermark &, const QImage &,
                         bool animated = false);
bool edit_proof_watermark(QWidget *, ProofWatermark &);
} // namespace patchy::ui
