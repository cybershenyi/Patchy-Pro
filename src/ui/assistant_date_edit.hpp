#pragma once

#include <QDate>
#include <QRegularExpression>
#include <QString>
#include <QTime>
#include <array>
#include <optional>

namespace patchy::ui {

// Preserve the original date separators, spaces and component widths.
inline std::optional<QString> preserve_assistant_date_parts(const QString& original,
    const QString& proposed, const QString& instruction, QDate today) {
  static const QRegularExpression timestamp(
      QStringLiteral(R"(^(?:(?:(\d{4})[-/.–年])?(\d{1,2})[-/.–月](\d{1,2})日?)?(?:\s*(\d{1,2})[:：](\d{2})(?:[:：](\d{2}))?)?$)"));
  const auto before=timestamp.match(original);
  if (!before.hasMatch()) return proposed;
  bool hasParts=false;
  for (int i=1;i<=6;++i) hasParts|=!before.captured(i).isEmpty();
  if (!hasParts) return proposed;
  const auto after=timestamp.match(proposed);
  const QString digit=QStringLiteral("[0-9零〇一二两三四五六七八九十]+");
  const std::array<QString,6> units{"年","月","[日号]","[点时]","分","秒"};
  std::array<bool,6> mentioned{};
  for (std::size_t i=0;i<units.size();++i) {
    const QRegularExpression part(digit+QStringLiteral("\\s*")+units[i]+QStringLiteral("|")+
        units[i]+QStringLiteral("(?:份|钟|数)?\\s*(?:改成|改为|改到|设为|调到|换成)\\s*")+digit);
    mentioned[i]=instruction.contains(part);
  }
  static const QRegularExpression explicitDate(QStringLiteral(R"((?<!\d)(?:(\d{4})[-/.])?(\d{1,2})[-/.](\d{1,2})(?!\d))"));
  const auto date=explicitDate.match(instruction);
  if (date.hasMatch()) {
    mentioned[0]|=!date.captured(1).isEmpty();
    mentioned[1]=mentioned[2]=true;
  }
  static const QRegularExpression explicitTime(QStringLiteral(R"(\d{1,2}[:：]\d{2}([:：]\d{2})?)"));
  const auto time=explicitTime.match(instruction);
  if (time.hasMatch()) {
    mentioned[3]=mentioned[4]=true;
    mentioned[5]|=!time.captured(1).isEmpty();
  }
  const bool wholeHour=instruction.contains(QRegularExpression(QStringLiteral("[点时]整")));
  mentioned[4]|=wholeHour || instruction.contains(QRegularExpression(QStringLiteral("[点时]半|一刻|三刻")));
  mentioned[5]|=wholeHour;

  QDate relative;
  const std::array<const char*,5> days{"前天","昨天","今天","明天","后天"};
  for (int i=0;i<5;++i) {
    if (!instruction.contains(QString::fromUtf8(days[i]))) continue;
    if (relative.isValid()) return std::nullopt;
    relative=today.addDays(i-2);
    mentioned[0]=mentioned[1]=mentioned[2]=true;
  }
  QString result=original;
  for (int i=6;i>=1;--i) {
    if (!mentioned[static_cast<std::size_t>(i-1)] || before.captured(i).isEmpty()) continue;
    QString replacement=after.captured(i);
    if (relative.isValid() && i<=3) {
      const std::array<int,3> parts{relative.year(),relative.month(),relative.day()};
      replacement=QString::number(parts[static_cast<std::size_t>(i-1)]);
    }
    if (wholeHour && i>=5) replacement=QStringLiteral("00");
    if (replacement.isEmpty()) return std::nullopt;
    const int width=static_cast<int>(before.capturedLength(i));
    if (width==2) replacement=replacement.rightJustified(2,QLatin1Char('0'));
    result.replace(before.capturedStart(i),before.capturedLength(i),replacement);
  }
  const auto updated=timestamp.match(result);
  const auto number=[&](int pos) {return updated.captured(pos).toInt();};
  if (!updated.captured(2).isEmpty() &&
      !QDate(updated.captured(1).isEmpty() ? 2000 : number(1),number(2),number(3)).isValid()) return std::nullopt;
  if (!updated.captured(4).isEmpty() && !QTime(number(4),number(5),number(6)).isValid()) return std::nullopt;
  return result;
}
}  // namespace patchy::ui
