#include "ui/fill_sampling.hpp"
#include "ui/main_window_shared.hpp"
#include <QShortcut>
#include <QWheelEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <cstring>

namespace patchy::ui {
namespace {
class FillImageView : public QWidget {
public:
  explicit FillImageView(QSize imageSize) : imageSize_(imageSize) {
    setMinimumSize(200, 180);
  }

protected:
  QRectF target() const {
    const QSizeF box = QSizeF(imageSize_).scaled(size(), Qt::KeepAspectRatio) * zoom_;
    const QPointF center(width() / 2., height() / 2.);
    return QRectF(center + pan_ - QPointF(box.width(), box.height()) / 2., box);
  }

  void wheelEvent(QWheelEvent *event) override {
    const double steps = event->angleDelta().y() != 0
                             ? event->angleDelta().y() / 120.
                             : event->pixelDelta().y() / 120.;
    if (!steps) {
      event->ignore();
      return;
    }
    const double next = std::clamp(zoom_ * std::pow(1.2, steps), .25, 16.);
    pan_ += (event->position() - target().center()) * (1. - next / zoom_);
    zoom_ = next;
    update();
    event->accept();
  }

private:
  QSize imageSize_;
  QPointF pan_;
  double zoom_ = 1.;
};

class FillResultView final : public FillImageView {
public:
  using FillImageView::FillImageView;
  void setImage(const QImage &image) {
    image_ = image;
    message_.clear();
    update();
  }
  void setMessage(const QString &message) {
    image_ = {};
    message_ = message;
    update();
  }
private:
  void paintEvent(QPaintEvent *) override {
    QPainter painter(this);
    if (image_.isNull()) {
      painter.setPen(palette().color(QPalette::WindowText));
      painter.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, message_);
    } else {
      painter.setRenderHint(QPainter::SmoothPixmapTransform);
      painter.drawImage(target(), image_);
    }
  }
  QImage image_;
  QString message_;
};

class SamplingView final : public FillImageView {
public:
  explicit SamplingView(const CanvasWidget::RemoveObjectJob &source)
      : FillImageView(source.snapshot.size()), job(source),
        mask(source.snapshot.size(), QImage::Format_ARGB32_Premultiplied) {
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    reset();
  }
  const CanvasWidget::RemoveObjectJob &job;
  QImage mask;
  bool subtract = false;
  int diameter = 36;
  std::function<void()> changed;
  void reset(bool empty = false) {
    mask.fill(Qt::transparent);
    if (!empty) {
      QPainter p(&mask);
      p.fillRect(job.bounds.adjusted(-96, -96, 96, 96),
                 QColor(30, 194, 133, 105));  // color-literal-ok: Sampling-area overlay ink on the artwork.
    }
    update();
    if (changed)
      changed();
  }

private:
  QPointF previous, hover;
  bool showRing=false;
  void leaveEvent(QEvent*) override {showRing=false;update();}
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    const auto r = target();
    p.drawImage(r, job.snapshot);
    p.drawImage(r, mask);
    // Cover the fill target with a distinct overlay; it is always excluded from
    // sampling.
    if (hole.isNull()) {
      hole = QImage(job.bounds.size(), QImage::Format_ARGB32_Premultiplied);
      hole.fill(Qt::transparent);
      for (int y = 0; y < hole.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(hole.scanLine(y));
        for (int x = 0; x < hole.width(); ++x)
          if (job.mask[size_t(y) * hole.width() + x])
            row[x] = qPremultiply(qRgba(230, 94, 81, 160));
      }
    }
    const double k = r.width() / mask.width();
    p.drawImage(QRectF(r.topLeft() + job.bounds.topLeft() * k,
                       QSizeF(job.bounds.size()) * k),
                hole);
    if (showRing) {
      const auto radius=diameter*k/2;
      p.setPen(QPen(Qt::black,3));p.drawEllipse(hover,radius,radius); // color-literal-ok: contrasting outer cursor over image pixels
      p.setPen(QPen(Qt::white,1));p.drawEllipse(hover,radius,radius); // color-literal-ok: contrasting inner cursor over image pixels
    }
  }
  QImage hole;
  void stroke(QMouseEvent *e, bool first) {
    const auto r = target();
    const auto point =
        (e->position() - r.topLeft()) * (mask.width() / r.width());
    QPainter p(&mask);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    const auto color = (subtract != e->modifiers().testFlag(Qt::AltModifier))
                           ? QColor(Qt::transparent)
                           : QColor(30, 194, 133, 105);  // color-literal-ok: Sampling-area overlay ink on the artwork.
    p.setPen(QPen(color, diameter, Qt::SolidLine, Qt::RoundCap));
    if (first)
      p.drawPoint(point);
    else
      p.drawLine(previous, point);
    previous = point;
    update();
    if (changed)
      changed();
  }
  void mousePressEvent(QMouseEvent *e) override {
    if (e->button() == Qt::LeftButton)
      stroke(e, true);
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    hover=e->position();showRing=true;update();
    if (e->buttons() & Qt::LeftButton)
      stroke(e, false);
  }
};
} // namespace
std::optional<CanvasWidget::RemoveObjectComputed>
edit_fill_sampling(QWidget *parent, const CanvasWidget::RemoveObjectJob &job) {
  QDialog dlg(parent);
  dlg.setWindowTitle(QObject::tr("Content-Aware Fill"));
  dlg.resize(780, 440);
  auto *layout = new QVBoxLayout(&dlg);
  auto *tip = new QLabel(QObject::tr("Brush over source pixels in green. The "
                                     "red selection is the area to fill."));
  tip->setWordWrap(true);
  layout->addWidget(tip);
  auto *tools = new QHBoxLayout;
  layout->addLayout(tools);
  auto *subtract = new QPushButton(QObject::tr("Subtract"));
  subtract->setCheckable(true);
  auto *diameter = new QSpinBox;
  diameter->setRange(1, 1000);
  diameter->setValue(36);
  diameter->setSuffix(" px");
  auto *clear = new QPushButton(QObject::tr("Clear"));
  auto *reset = new QPushButton(QObject::tr("Reset"));
  tools->addWidget(subtract);
  tools->addWidget(diameter);
  tools->addWidget(clear);
  tools->addWidget(reset);
  tools->addStretch();
  auto *row = new QHBoxLayout;
  layout->addLayout(row, 1);
  auto *view = new SamplingView(job);
  row->addWidget(view, 1);
  auto *result = new FillResultView(job.snapshot.size());
  result->setObjectName(QStringLiteral("fillResultView"));
  row->addWidget(result, 1);
  auto *buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  auto *preview =
      buttons->addButton(QObject::tr("Preview"), QDialogButtonBox::ActionRole);
  layout->addWidget(buttons);
  auto *ok = buttons->button(QDialogButtonBox::Ok);
  ok->setObjectName("applyFillSampling");
  std::optional<CanvasWidget::RemoveObjectComputed> latest;
  auto cancel = std::make_shared<std::atomic<bool>>(false);
  int generation = 0;
  QTimer debounce;
  debounce.setSingleShot(true);
  view->changed = [&] {
    debounce.start(220);
    ++generation;
    cancel->store(true);
    latest.reset();
    ok->setEnabled(false);
    result->setMessage({});
    preview->setEnabled(true);
  };
  QObject::connect(diameter, &QSpinBox::valueChanged, &dlg,
                   [=](int v) { view->diameter = v; });
  QObject::connect(subtract, &QPushButton::toggled, &dlg,
                   [=](bool v) { view->subtract = v; });
  QObject::connect(clear, &QPushButton::clicked, &dlg,
                   [=] { view->reset(true); });
  QObject::connect(reset, &QPushButton::clicked, &dlg, [=] { view->reset(); });
  const auto compute = [&] {
    debounce.stop();
    cancel->store(true);
    ++generation;
    cancel = std::make_shared<std::atomic<bool>>(false);
    preview->setEnabled(false);
    result->setMessage(QObject::tr("Processing…"));
    const int revision = generation;
    const auto token = cancel;
    const auto mask = view->mask;
    auto output = std::make_shared<CanvasWidget::RemoveObjectComputed>();
    auto *worker = QThread::create([job, mask, output, token] {
      try {
        std::vector<uint8_t> excluded(size_t(mask.width()) * mask.height());
        QRect donors;
        for (int y = 0; y < mask.height(); ++y) {
          if (token->load())
            return;
          auto *rgba = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
          int left = mask.width(), right = -1;
          for (int x = 0; x < mask.width(); ++x) {
            const bool allowed = qAlpha(rgba[x]) != 0;
            excluded[size_t(y) * mask.width() + x] = !allowed;
            if (allowed) {
              left = std::min(left, x);
              right = x;
            }
          }
          if (right >= left)
            donors |= QRect(left, y, right - left + 1, 1);
        }
        if (donors.isEmpty())
          return;
        const QRect reach = donors.united(job.bounds);
        ExemplarInpaintOptions options;
        options.cancel = token.get();
        options.search_radius = std::max(reach.width(), reach.height());
        options.excluded = excluded.data();
        options.excluded_bounds = Rect::from_size(mask.width(), mask.height());
        output->filled = job.snapshot.copy();
        if (output->filled.isNull())
          return;
        const auto r = job.bounds;
        output->inpaint = exemplar_inpaint(
            output->filled.bits(), mask.width(), mask.height(), job.mask.data(),
            {r.x(), r.y(), r.width(), r.height()}, options);
      } catch (const std::exception &) {
        output->filled = {};
      }
    });
    QObject::connect(worker, &QThread::finished, &dlg, [&, revision, output] {
      if (revision != generation)
        return;
      preview->setEnabled(true);
      if (!output->inpaint.filled || output->filled.isNull()) {
        result->setMessage(
            QObject::tr("Add more source pixels and preview again."));
        return;
      }
      latest = *output;
      ok->setEnabled(true);
      result->setImage(output->filled);
    });
    QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
  };
  for (const auto key : {Qt::Key_BracketLeft,Qt::Key_BracketRight}) {
    auto* shortcut=new QShortcut(QKeySequence(key),&dlg);
    QObject::connect(shortcut,&QShortcut::activated,&dlg,[=]{
      int direction=key==Qt::Key_BracketLeft ? -1 : 1;
      diameter->setValue(diameter->value()+direction*proportional_brush_step(diameter->value(),direction,false));
      view->update();
    });
  }
  QObject::connect(&debounce,&QTimer::timeout,&dlg,compute);
  QObject::connect(preview, &QPushButton::clicked, &dlg, compute);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg,
                   &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg,
                   &QDialog::reject);
  QTimer::singleShot(0, &dlg, compute);
  const bool accepted = dlg.exec() == QDialog::Accepted;
  cancel->store(true);
  return accepted ? latest : std::nullopt;
}
} // namespace patchy::ui
