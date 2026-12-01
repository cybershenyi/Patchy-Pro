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
                      QPointF pen, QColor color) {
  const auto size = raw.pixelSize();
  const auto family = raw.familyName();
  if ((family != "SimSun" && family != QStringLiteral("宋体")) ||
      raw.style() != QFont::StyleNormal || raw.weight() != QFont::Normal ||
      size < 6 || size > 48 || std::abs(size - std::round(size)) > 0.01 ||
      painter.transform().type() > QTransform::TxTranslate)
    return false;
  thread_local SimSunFace font;
  if (!font.face || FT_Set_Pixel_Sizes(font.face, 0, qRound(size)) ||
      FT_Load_Glyph(font.face, glyph,
                    FT_LOAD_RENDER | FT_LOAD_TARGET_MONO | FT_LOAD_MONOCHROME))
    return false;
  const auto slot = font.face->glyph;
  const auto &bitmap = slot->bitmap;
  if (bitmap.pixel_mode != FT_PIXEL_MODE_MONO || bitmap.pitch < 0)
    return false;
  const auto left = qRound(pen.x()) + slot->bitmap_left;
  const auto top = qRound(pen.y()) - slot->bitmap_top;
  for (unsigned y = 0; y < bitmap.rows; ++y) {
    const auto *row = bitmap.buffer + y * bitmap.pitch;
    for (unsigned x = 0; x < bitmap.width; ++x)
      if (row[x / 8] & (0x80 >> (x % 8)))
        painter.fillRect(QRect(left + int(x), top + int(y), 1, 1), color);
  }
  return true;
}
} // namespace patchy::ui
