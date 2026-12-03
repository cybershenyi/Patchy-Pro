#include "ui/proof_watermark.hpp"
#include "core/document.hpp"
#include "ui/app_settings.hpp"
#include "ui/image_document_io.hpp"
#include <QBuffer>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace patchy::ui {
namespace {
struct Design {
  const char *id;
  const char *name;
  const char *title;
  const char *line;
};
const Design designs[] = {
    {"review", QT_TRANSLATE_NOOP("QObject", "Original proof strip"),
     "定稿去水印", ""},
    {"type", QT_TRANSLATE_NOOP("QObject", "Minimal type"), "水印", ""},
    {"moon", QT_TRANSLATE_NOOP("QObject", "Moon and stars"), "审稿样片",
     "仅供确认 · 定稿后去水印"},
    {"wave", QT_TRANSLATE_NOOP("QObject", "Ripple lines"), "定稿后去水印",
     "CLIENT PROOF"},
    {"ticket", QT_TRANSLATE_NOOP("QObject", "Delivery ticket"), "定稿后结账",
     "付完款发原图"},
    {"frame", QT_TRANSLATE_NOOP("QObject", "Crop marks"), "客户审阅稿",
     "请确认版式与文案 · 定稿后交付原图"},
    {"orbit", QT_TRANSLATE_NOOP("QObject", "Orbital seal"), "仅供预览",
     "REVIEW EDITION"}};
QString asset_dir() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
      .filePath("proof-watermarks");
}
const Design &style(const QString &key) {
  for (const auto &d : designs)
    if (key == QLatin1String(d.id))
      return d;
  return designs[1];
}
void star(QPainter &p, QPointF c, double r) {
  QPainterPath path;
  path.moveTo(c.x(), c.y() - r);
  path.quadTo(c, c + QPointF(r, 0));
  path.quadTo(c, c + QPointF(0, r));
  path.quadTo(c, c - QPointF(r, 0));
  path.quadTo(c, c - QPointF(0, r));
  p.fillPath(path, p.pen().color());
}
class Sample final : public QWidget {
public:
  ProofWatermark mark;
  QImage tile;
  using QWidget::QWidget;
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    QLinearGradient gradient(0, 0, width(), height());
    gradient.setColorAt(0, QColor("#eee8dd"));
    gradient.setColorAt(.49, QColor("#d7c5af"));
    gradient.setColorAt(.50, QColor("#666d78"));
    gradient.setColorAt(1, QColor("#303d4e"));
    p.fillRect(rect(), gradient);
    draw_proof_watermark(p, size(), mark, tile);
  }
};
} // namespace
QJsonObject ProofWatermark::json() const {
  return {{"on", enabled},  {"design", design}, {"text", text},
          {"scale", scale}, {"angle", angle},   {"opacity", opacity}};
}
ProofWatermark ProofWatermark::from_json(const QJsonObject &v) {
  return {v.value("on").toBool(),
          v.value("design").toString("review"),
          v.value("text").toString(),
          std::clamp(v.value("scale").toInt(100), 10, 400),
          std::clamp(v.value("angle").toInt(-45), -180, 180),
          std::clamp(v.value("opacity").toInt(30), 0, 100)};
}
QImage proof_watermark_tile(const ProofWatermark &m) {
  if (m.design.startsWith("image:")) {
    const auto id = m.design.mid(6);
    if (id.size() != 64 || id.contains('/') || id.contains('\\'))
      return {};
    return QImage(QDir(asset_dir()).filePath(id + ".png"));
  }
  if (m.design == "review")
    return QImage(":/patchy/proofs/review.png");
  const auto &d = style(m.design);
  QImage image(540, 170, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  QPainter p(&image);
  p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
  const QColor ink = m.design == "ticket" ? QColor("#a83d32")
                     : m.design == "moon" ? QColor("#8066a2")
                     : m.design == "wave" ? QColor("#326e7c")
                                          : QColor("#656978");
  p.setPen(QPen(ink, 2));
  QRect box(42, 28, 455, 72);
  if (m.design == "moon") {
    QPainterPath disc, cut;
    disc.addEllipse(24, 37, 54, 54);
    cut.addEllipse(44, 24, 54, 54);
    p.fillPath(disc.subtracted(cut), ink);
    star(p, {90, 41}, 13);
    star(p, {465, 85}, 10);
    box.adjust(55, 0, -20, 0);
  } else if (m.design == "wave") {
    for (int j = 0; j < 3; ++j) {
      QPainterPath wave;
      for (int x = 26; x <= 513; ++x) {
        const double y = 136 + j * 6 + 5 * std::sin(x * .054);
        if (x == 26)
          wave.moveTo(x, y);
        else
          wave.lineTo(x, y);
      }
      p.drawPath(wave);
    }
  } else if (m.design == "ticket") {
    p.drawRoundedRect(QRectF(15, 17, 508, 126), 12, 12);
    p.setPen(QPen(ink, 2, Qt::DashLine));
    p.drawLine(105, 18, 105, 142);
    p.setPen(QPen(ink, 2));
    QFont tag = p.font();
    tag.setPixelSize(16);
    tag.setBold(true);
    p.setFont(tag);
    p.drawText(QRect(16, 30, 90, 95), Qt::AlignCenter, "PROOF");
    box.adjust(77, 0, 0, 0);
  } else if (m.design == "frame") {
    for (int x : {22, 515})
      for (int y : {20, 145}) {
        p.drawLine(x, y, x + (x == 22 ? 32 : -32), y);
        p.drawLine(x, y, x, y + (y == 20 ? 20 : -20));
      }
  } else if (m.design == "orbit") {
    p.drawEllipse(QRectF(21, 35, 88, 70));
    p.drawEllipse(QRectF(12, 56, 106, 29));
    star(p, {89, 42}, 12);
    box.adjust(78, 0, 0, 0);
  }
  QFont font;
  font.setPixelSize(m.design == "type" ? 58 : 43);
  font.setBold(true);
  const QString title = m.text.isEmpty() ? QString::fromUtf8(d.title) : m.text;
  while (font.pixelSize() > 8 &&
         QFontMetrics(font).horizontalAdvance(title) > box.width())
    font.setPixelSize(font.pixelSize() - 1);
  p.setFont(font);
  if (m.design == "type")
    box.setHeight(112);
  p.drawText(box, Qt::AlignCenter,
             QFontMetrics(font).elidedText(title, Qt::ElideRight, box.width()));
  font.setPixelSize(18);
  font.setBold(false);
  font.setLetterSpacing(QFont::AbsoluteSpacing, 2);
  p.setFont(font);
  p.drawText(QRect(box.x(), 99, box.width(), 28), Qt::AlignCenter,
             QString::fromUtf8(d.line));
  return image;
}
void draw_proof_watermark(QPainter &p, QSize size, const ProofWatermark &m,
                          const QImage &tile) {
  if (!m.enabled || tile.isNull() || size.isEmpty() || !m.opacity)
    return;
  const double factor = std::max(1, std::min(size.width(), size.height())) *
                        .42 * m.scale / 100.0 / tile.width();
  QBrush brush(tile);
  QTransform matrix;
  matrix.translate(size.width() * .5, size.height() * .5);
  matrix.rotate(m.angle);
  matrix.scale(factor, factor);
  matrix.translate(-tile.width() * .5, -tile.height() * .5);
  brush.setTransform(matrix);
  p.save();
  p.setOpacity(m.opacity / 100.);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  p.fillRect(QRect(QPoint(), size), brush);
  p.restore();
}
void add_proof_watermark(Document &doc, const ProofWatermark &m,
                         const QImage &tile, bool animated) {
  if (!m.enabled)
    return;
  if (tile.isNull())
    throw std::runtime_error("Watermark image is unavailable");
  QImage overlay(doc.width(), doc.height(),
                 QImage::Format_ARGB32_Premultiplied);
  if (overlay.isNull())
    throw std::bad_alloc();
  overlay.fill(Qt::transparent);
  {
    QPainter p(&overlay);
    draw_proof_watermark(p, overlay.size(), m, tile);
  }
  doc.add_pixel_layer(animated ? "all" : "Watermark",
                      pixels_from_image_rgba(overlay));
}
ProofWatermarks &ProofWatermarks::instance() {
  static ProofWatermarks store;
  return store;
}
ProofWatermarks::ProofWatermarks() {
  current_ = ProofWatermark::from_json(
      QJsonDocument::fromJson(
          app_settings().value("exportProof/default").toByteArray())
          .object());
  current_.enabled = false;
  tile_ = proof_watermark_tile(current_);
}
void ProofWatermarks::apply(ProofWatermark mark) {
  if (mark == current_)
    return;
  if (mark.text != current_.text || mark.design != current_.design)
    tile_ = proof_watermark_tile(mark);
  current_ = mark;
  app_settings().setValue(
      "exportProof/default",
      QJsonDocument(mark.json()).toJson(QJsonDocument::Compact));
  emit changed();
}
bool edit_proof_watermark(QWidget *parent, ProofWatermark &mark) {
  QDialog dialog(parent);
  dialog.setWindowTitle(QObject::tr("Watermark settings"));
  auto *layout = new QVBoxLayout(&dialog);
  auto *sample = new Sample(&dialog);
  sample->setMinimumSize(330, 140);
  layout->addWidget(sample);
  auto *form = new QFormLayout;
  layout->addLayout(form);
  auto *templates = new QComboBox;
  form->addRow(QObject::tr("Template"), templates);
  for (const auto &d : designs) {
    ProofWatermark preset;
    preset.design = d.id;
    templates->addItem(QObject::tr(d.name), preset.json().toVariantMap());
  }
  auto saved = app_settings().value("exportProof/templates").toMap();
  for (auto it = saved.begin(); it != saved.end(); ++it)
    templates->addItem(it.key(), it.value());
  auto *title = new QLineEdit;
  title->setMaxLength(96);
  form->addRow(QObject::tr("Watermark text:"), title);
  const auto spin = [&](const QString &label, int low, int high,
                        const QString &suffix) {
    auto *s = new QSpinBox;
    s->setRange(low, high);
    s->setSuffix(suffix);
    form->addRow(label, s);
    return s;
  };
  auto *scale = spin(QObject::tr("Scale"), 10, 400, "%");
  auto *angle = spin(QObject::tr("Rotation"), -180, 180, "°");
  auto *opacity = spin(QObject::tr("Opacity"), 0, 100, "%");
  auto *actions = new QHBoxLayout;
  layout->addLayout(actions);
  auto *import = new QPushButton(QObject::tr("Import image"));
  auto *save = new QPushButton(QObject::tr("Save template"));
  actions->addWidget(import);
  actions->addWidget(save);
  auto *buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog,
                   &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog,
                   &QDialog::reject);
  ProofWatermark draft = mark;
  const auto refresh = [&] {
    draft.scale = scale->value();
    draft.angle = angle->value();
    draft.opacity = opacity->value();
    draft.text = title->isEnabled() ? title->text() : QString();
    const bool reload = sample->tile.isNull() ||
                        draft.design != sample->mark.design ||
                        draft.text != sample->mark.text;
    sample->mark = draft;
    sample->mark.enabled = true;
    if (reload)
      sample->tile = proof_watermark_tile(draft);
    sample->update();
    buttons->button(QDialogButtonBox::Ok)->setEnabled(!sample->tile.isNull());
  };
  const auto show = [&](ProofWatermark p) {
    QSignalBlocker a(title), b(scale), c(angle), e(opacity);
    draft = p;
    const bool editable =
        p.design != "review" && !p.design.startsWith("image:");
    title->setEnabled(editable);
    title->setText(p.text);
    title->setPlaceholderText(
        editable ? QString::fromUtf8(style(p.design).title) : QString());
    scale->setValue(p.scale);
    angle->setValue(p.angle);
    opacity->setValue(p.opacity);
    refresh();
  };
  int index = -1;
  for (int i = 0; i < templates->count(); ++i) {
    const auto p = ProofWatermark::from_json(
        QJsonObject::fromVariantMap(templates->itemData(i).toMap()));
    if (p.design == mark.design && (index < 0 || p.text == mark.text))
      index = i;
  }
  templates->setCurrentIndex(index);
  show(mark);
  QObject::connect(
      templates, &QComboBox::currentIndexChanged, &dialog, [&](int i) {
        if (i >= 0)
          show(ProofWatermark::from_json(
              QJsonObject::fromVariantMap(templates->itemData(i).toMap())));
      });
  for (auto *s : {scale, angle, opacity})
    QObject::connect(s, &QSpinBox::valueChanged, &dialog, refresh);
  QObject::connect(title, &QLineEdit::textChanged, &dialog, refresh);
  const auto store = [&](const QString &name, ProofWatermark p) {
    saved.insert(name, p.json().toVariantMap());
    app_settings().setValue("exportProof/templates", saved);
    int i = templates->findText(name);
    if (i < static_cast<int>(std::size(designs))) {
      templates->addItem(name, p.json().toVariantMap());
      i = templates->count() - 1;
    } else
      templates->setItemData(i, p.json().toVariantMap());
    templates->setCurrentIndex(i);
    show(p);
  };
  QObject::connect(save, &QPushButton::clicked, &dialog, [&] {
    const auto name =
        QInputDialog::getText(&dialog, QObject::tr("Save template"),
                              QObject::tr("Name:"))
            .trimmed();
    if (name.isEmpty())
      return;
    if (templates->findText(name) >= 0) {
      QMessageBox::information(&dialog, dialog.windowTitle(),
                               QObject::tr("Choose a different name."));
      return;
    }
    store(name, draft);
  });
  QObject::connect(import, &QPushButton::clicked, &dialog, [&] {
    const auto path = QFileDialog::getOpenFileName(
        &dialog, QObject::tr("Import image"), {},
        "PNG, JPEG, WebP (*.png *.jpg *.jpeg *.webp)");
    if (path.isEmpty())
      return;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto size = reader.size();
    if (size.width() > 2048 || size.height() > 2048)
      reader.setScaledSize(size.scaled(2048, 2048, Qt::KeepAspectRatio));
    const auto image = reader.read();
    if (image.isNull()) {
      QMessageBox::warning(&dialog, dialog.windowTitle(), reader.errorString());
      return;
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "PNG") || !QDir().mkpath(asset_dir())) {
      QMessageBox::warning(&dialog, dialog.windowTitle(),
                           QObject::tr("Could not save watermark image."));
      return;
    }
    const auto id = QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    const auto dest = QDir(asset_dir()).filePath(id + ".png");
    if (!QFileInfo::exists(dest)) {
      QSaveFile out(dest);
      if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() ||
          !out.commit()) {
        QMessageBox::warning(&dialog, dialog.windowTitle(), out.errorString());
        return;
      }
    }
    auto p = draft;
    p.design = "image:" + id;
    p.text.clear();
    const QString stem = QFileInfo(path).completeBaseName();
    QString name = stem;
    for (int n = 2; templates->findText(name) >= 0; ++n)
      name = stem + QStringLiteral(" (%1)").arg(n);
    store(name, p);
  });
  if (dialog.exec() != QDialog::Accepted)
    return false;
  draft.enabled = mark.enabled;
  mark = draft;
  return true;
}
} // namespace patchy::ui
