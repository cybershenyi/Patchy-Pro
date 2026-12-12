#pragma once
#include <QRegularExpression>
#include <QString>
#include <vector>
namespace patchy::ui {
struct TextSegment {
  int start, length;
  bool western, addGap;
};
// The editor adds mixed spacing only at adjacent Han/Latin or Han/digit
// boundaries. Leave explicit spaces untouched. Indices are UTF-16 like PSD runs.
inline std::vector<TextSegment> studio_segments(const QString& text) {
  static const QRegularExpression latin(QStringLiteral(R"([A-Za-z0-9]+(?:[.:,/'-][A-Za-z0-9]+)*)"));
  std::vector<TextSegment> result;
  int offset=0;
  auto append=[&](int end,bool western){
    if(end<=offset)return;
    const bool gap=offset>0 && text.at(western?offset-1:offset).script()==QChar::Script_Han;
    result.push_back({offset,end-offset,western,gap});
    offset=end;
  };
  auto it=latin.globalMatch(text);
  while(it.hasNext()){
    const auto m=it.next();
    append(int(m.capturedStart()),false);
    append(int(m.capturedEnd()),true);
  }
  append(int(text.size()),false);
  return result;
}
}
