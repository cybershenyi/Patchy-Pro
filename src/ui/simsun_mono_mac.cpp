#include <CoreText/CoreText.h>
#include <QFile>
#include <QPainter>
#include <QRawFont>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <cmath>

namespace patchy::ui {
namespace {
class SimSunFace {
public:
  SimSunFace() {
    if (FT_Init_FreeType(&library))
      return;
    auto font = CTFontCreateWithName(CFSTR("SimSun"), 16, nullptr);
    if (!font)
      return;
    auto url =
        static_cast<CFURLRef>(CTFontCopyAttribute(font, kCTFontURLAttribute));
    CFRelease(font);
    if (!url)
      return;
    auto path = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
    CFRelease(url);
    if (!path)
      return;
    const auto bytes = QFile::encodeName(QString::fromCFString(path));
    CFRelease(path);
    FT_Long count = 1;
    for (FT_Long i = 0; i < count; ++i) {
      if (FT_New_Face(library, bytes.constData(), i, &face))
        break;
      count = face->num_faces;
      const char *name = FT_Get_Postscript_Name(face);
      if (name && QByteArray(name) == "SimSun")
        return;
      FT_Done_Face(face);
      face = nullptr;
    }
  }
  ~SimSunFace() {
    if (face)
      FT_Done_Face(face);
    if (library)
      FT_Done_FreeType(library);
  }
  FT_Library library{};
  FT_Face face{};
};
} // namespace
bool draw_simsun_mono(QPainter &painter, const QRawFont &raw, quint32 glyph,
                      QPointF pen, QColor color, bool faux_bold, bool trim_stroke_tips) {
  const auto transform = painter.worldTransform();
  const auto size = raw.pixelSize() * transform.m22();
  const auto family = raw.familyName();
  if ((family != "SimSun" && family != QStringLiteral("宋体")) ||
      raw.style() != QFont::StyleNormal || raw.weight() != QFont::Normal ||
      painter.device()->devType() != QInternal::Image || painter.device()->devicePixelRatioF() != 1.0 ||
      painter.viewTransformEnabled() || transform.type() > QTransform::TxScale ||
      transform.m22() <= 0.0 || transform.m11() <= 0.0 ||
      std::abs(transform.m11() / transform.m22() - 1.0) > 0.04 ||
      size < 5.5 || size >= 48.5)
    return false;
  thread_local SimSunFace font;
  if (!font.face || FT_Set_Pixel_Sizes(font.face, 0, qRound(size)) ||
      FT_Load_Glyph(font.face, glyph, FT_LOAD_TARGET_MONO | FT_LOAD_MONOCHROME))
    return false;
  const auto slot = font.face->glyph;
  const bool embedded = slot->format == FT_GLYPH_FORMAT_BITMAP;
  if (!embedded && FT_Render_Glyph(slot, FT_RENDER_MODE_MONO))
    return false;
  const auto &bitmap = slot->bitmap;
  if (bitmap.pixel_mode != FT_PIXEL_MODE_MONO || bitmap.pitch < 0)
    return false;
  const auto pixel_pen = transform.map(pen);
  const auto left = qRound(pixel_pen.x()) + slot->bitmap_left;
  const auto top = qRound(pixel_pen.y()) - slot->bitmap_top;
  if (bitmap.width == 0 || bitmap.rows == 0)
    return true;
  // Widen the rendered dots by one pixel, keeping the regular glyph's grid.
  // Coalesce each row so semitransparent ink is only composited once per pixel.
  // Rasterize once on the document grid, without scaling the one-bit result.
  painter.save();
  painter.setWorldTransform(QTransform{});
  const int width = static_cast<int>(bitmap.width);
  const int height = static_cast<int>(bitmap.rows);
  const auto bit = [&](int x, int y) {
    return x >= 0 && x < width && y >= 0 && y < height &&
           (bitmap.buffer[y * bitmap.pitch + x / 8] & (0x80 >> (x % 8)));
  };
  // Some of SimSun's low-size strikes contain a one-pixel hook above the tail
  // of a horizontal stroke. Only trim an isolated terminal on a long run, using
  // the original bitmap so that removing one tip cannot affect its neighbours.
  const auto ink = [&](int x, int y) {
    if (!bit(x, y)) return false;
    if (!trim_stroke_tips || !embedded || bit(x - 1, y) || bit(x + 1, y)) return true;
    for (const int offset : {-1, 1}) {
      if (bit(x - 1, y - offset) || bit(x, y - offset) || bit(x + 1, y - offset)) continue;
      const int stroke_row = y + offset;
      if (bit(x - 3, stroke_row) && bit(x - 2, stroke_row) &&
          bit(x - 1, stroke_row) && bit(x, stroke_row) && !bit(x + 3, stroke_row)) return false;
    }
    return true;
  };
  for (int y = 0; y < height; ++y) {
    int start = -1;
    for (int x = 0; x <= width + int(faux_bold); ++x) {
      if (ink(x, y) || (faux_bold && ink(x - 1, y))) {
        if (start < 0) start = x;
      } else if (start >= 0) {
        painter.fillRect(QRect(left + start, top + y, x - start, 1), color);
        start = -1;
      }
    }
  }
  painter.restore();
  return true;
}
} // namespace patchy::ui
