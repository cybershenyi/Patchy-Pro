// Register a generated crop against visible, unchanged detail before applying
// the selection mask.
#include "ui/openai_images.hpp"

#include <QPainter>
#include <algorithm>
#include <cmath>
#include <vector>

namespace patchy::ui::openai {
namespace {
struct Match {
  double x, y, u, v;
};
struct Mapping {
  double sx = 1, sy = 1, tx = 0, ty = 0;
  double error(const Match &m) const {
    return std::hypot(sx * m.x + tx - m.u, sy * m.y + ty - m.v);
  }
};

double median(std::vector<double> values) {
  const auto middle = values.begin() + values.size() / 2;
  std::nth_element(values.begin(), middle, values.end());
  return *middle;
}

std::vector<Match> landmarks(const QImage &source, const QImage &result) {
  const auto a = source.convertToFormat(QImage::Format_Grayscale8);
  const auto b = result.convertToFormat(QImage::Format_Grayscale8);
  const auto alpha = source.convertToFormat(QImage::Format_Alpha8);
  const int w = a.width(), h = a.height();
  const int radius = std::clamp(std::min(w, h) / 24, 6, 12);
  const int search = std::clamp(std::max(w, h) / 16, 4, 28);
  std::vector<Match> points;
  for (int row = 0; row < 8; ++row)
    for (int col = 0; col < 8; ++col) {
      const int x = (2 * col + 1) * w / 16, y = (2 * row + 1) * h / 16;
      if (x < radius || y < radius || x + radius >= w || y + radius >= h)
        continue;
      double sum = 0, squares = 0;
      std::vector<int> patch;
      bool opaque = true;
      for (int j = -radius; j <= radius; j += 2) {
        auto line = a.constScanLine(y + j);
        auto mask = alpha.constScanLine(y + j);
        for (int i = -radius; i <= radius; i += 2) {
          const int value = line[x + i];
          opaque &= mask[x + i] >= 240;
          patch.push_back(value);
          sum += value;
          squares += value * value;
        }
      }
      const double count = patch.size(), energy = squares - sum * sum / count;
      if (!opaque || energy < 64 * count)
        continue;
      double best = -1;
      int bx = x, by = y;
      auto score = [&](int u, int v) {
        if (u - radius < 0 || v - radius < 0 || u + radius >= w ||
            v + radius >= h)
          return;
        int t = 0, s = 0, ss = 0, cross = 0;
        for (int j = -radius; j <= radius; j += 2) {
          auto line = b.constScanLine(v + j);
          for (int i = -radius; i <= radius; i += 2) {
            const int value = line[u + i];
            s += value;
            ss += value * value;
            cross += patch[t++] * value;
          }
        }
        const double variance = ss - double(s) * s / count;
        if (variance < count)
          return;
        const double corr =
            (cross - sum * s / count) / std::sqrt(energy * variance);
        if (corr > best) {
          best = corr;
          bx = u;
          by = v;
        }
      };
      score(x, y);
      for (int v = y - search; v <= y + search; v += 2)
        for (int u = x - search; u <= x + search; u += 2)
          score(u, v);
      const int coarseX = bx, coarseY = by;
      for (int v = coarseY - 2; v <= coarseY + 2; ++v)
        for (int u = coarseX - 2; u <= coarseX + 2; ++u)
          score(u, v);
      if (best >= 0.72)
        points.push_back({double(x), double(y), double(bx), double(by)});
    }
  return points;
}

bool fit(const std::vector<Match> &points, QSize size, Mapping &map) {
  if (points.size() < 6)
    return false;
  std::vector<double> xs, ys, dx, dy;
  for (size_t i = 0; i < points.size(); ++i) {
    const auto &a = points[i];
    for (size_t j = 0; j < i; ++j) {
      const auto &b = points[j];
      if (std::abs(a.x - b.x) > size.width() / 3.)
        xs.push_back((a.u - b.u) / (a.x - b.x));
      if (std::abs(a.y - b.y) > size.height() / 3.)
        ys.push_back((a.v - b.v) / (a.y - b.y));
    }
  }
  if (xs.empty() || ys.empty())
    return false;
  map.sx = median(xs);
  map.sy = median(ys);
  for (const auto &p : points) {
    dx.push_back(p.u - map.sx * p.x);
    dy.push_back(p.v - map.sy * p.y);
  }
  map.tx = median(dx);
  map.ty = median(dy);
  std::vector<Match> reliable;
  for (const auto &p : points)
    if (map.error(p) <= 2.2)
      reliable.push_back(p);
  if (reliable.size() < 6 || reliable.size() * 5 < points.size() * 3)
    return false;
  Match mean{};
  for (const auto &p : reliable) {
    mean.x += p.x;
    mean.y += p.y;
    mean.u += p.u;
    mean.v += p.v;
  }
  const double n = reliable.size();
  mean.x /= n;
  mean.y /= n;
  mean.u /= n;
  mean.v /= n;
  double xx = 0, yy = 0, xu = 0, yv = 0;
  std::vector<double> initial, residual;
  for (const auto &p : reliable) {
    xx += (p.x - mean.x) * (p.x - mean.x);
    yy += (p.y - mean.y) * (p.y - mean.y);
    xu += (p.x - mean.x) * (p.u - mean.u);
    yv += (p.y - mean.y) * (p.v - mean.v);
    initial.push_back(std::hypot(p.x - p.u, p.y - p.v));
  }
  if (xx < n * std::pow(size.width() * 0.12, 2) ||
      yy < n * std::pow(size.height() * 0.12, 2))
    return false;
  // A common integer offset needs only a translation. Keep an already
  // pixel-aligned result sharp even if a few weak features differ by a pixel.
  std::vector<double> shiftsX, shiftsY;
  for (const auto &point : reliable) {
    shiftsX.push_back(point.u - point.x);
    shiftsY.push_back(point.v - point.y);
  }
  Mapping translation{1, 1, median(shiftsX), median(shiftsY)};
  const auto exact =
      std::count_if(reliable.begin(), reliable.end(),
                    [&](const auto &p) { return translation.error(p) < 0.1; });
  if (exact >= n * 0.75) {
    map = translation;
    return map.tx != 0 || map.ty != 0;
  }
  map.sx = xu / xx;
  map.sy = yv / yy;
  map.tx = mean.u - map.sx * mean.x;
  map.ty = mean.v - map.sy * mean.y;
  // Quantized patch matches can imply a tiny stretch even for an exact
  // translation. Prefer the integer solution if both ends agree to 1/4 px.
  if (std::max(std::abs(map.tx - translation.tx),
               std::abs((map.sx - 1) * size.width() + map.tx -
                        translation.tx)) < 0.25 &&
      std::max(std::abs(map.ty - translation.ty),
               std::abs((map.sy - 1) * size.height() + map.ty -
                        translation.ty)) < 0.25)
    map = translation;
  for (const auto &p : reliable)
    residual.push_back(map.error(p));
  return std::abs(map.sx - 1) < 0.12 && std::abs(map.sy - 1) < 0.12 &&
         median(initial) > median(residual) + 0.8;
}
} // namespace

QImage aligned_edit_result(const QImage &raw, const MaskedEditImages &sent,
                           const QImage &original) {
  const auto placed = result_for_region(raw, sent);
  if (placed.size() != original.size() ||
      std::min(placed.width(), placed.height()) < 48)
    return placed;
  auto size = placed.size();
  if (std::max(size.width(), size.height()) > 448)
    size.scale(448, 448, Qt::KeepAspectRatio);
  const auto proxy = [size](const QImage &image) {
    return image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  };
  Mapping map;
  if (!fit(landmarks(proxy(original), proxy(placed)), size, map))
    return placed;
  // Sample the raw response directly so correction adds no second interpolation
  // pass.
  const double rx = double(raw.width()) / sent.padded_size.width(),
               ry = double(raw.height()) / sent.padded_size.height();
  const auto crop = sent.content_rect;
  const double tx = map.tx * crop.width() / size.width(),
               ty = map.ty * crop.height() / size.height();
  const QRectF source((crop.x() + tx) * rx, (crop.y() + ty) * ry,
                      crop.width() * map.sx * rx, crop.height() * map.sy * ry);
  // Pixels outside the returned content have no match. Use the source at those
  // edges.
  QImage corrected = original.convertToFormat(QImage::Format_RGBA8888);
  QPainter painter(&corrected);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  const QRectF valid(crop.x() * rx, crop.y() * ry, crop.width() * rx,
                     crop.height() * ry);
  const auto clipped = source.intersected(valid);
  const double kx = crop.width() / source.width(),
               ky = crop.height() / source.height();
  painter.drawImage(QRectF((clipped.x() - source.x()) * kx,
                           (clipped.y() - source.y()) * ky,
                           clipped.width() * kx, clipped.height() * ky),
                    raw, clipped);
  return corrected;
}
} // namespace patchy::ui::openai
