#pragma once
#include "psd/psd_text_runs.hpp"
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

namespace patchy::ui {
// Offsets use QTextDocument's UTF-16 units. Keep paragraph spacing separate from
// letter tracking: the latter affects every pair, including two digits.
inline QJsonArray studio_paragraph_info(const QString &raw, const QString &text) {
  QJsonArray rows;
  for (const auto &line : raw.split('\n')) {
    const auto fields=line.split('\t');
    if(fields.size()<3) continue;
    bool validStart=false,validLength=false;
    const int start=fields[0].toInt(&validStart),length=fields[1].toInt(&validLength);
    if(!validStart||!validLength||start<0||length<0||start>text.size()) continue;
    psd::PsdTextParagraphRun settings;
    if(fields.size()>11) psd::parse_paragraph_run_settings(fields[11].toStdString(),settings);
    rows.append(QJsonObject{{"start",start},{"length",length},{"mixedSpacingPercent",settings.mixed_spacing_percent}});
  }
  if(rows.isEmpty()) {
    int at=0;
    for(const auto &part:text.split('\n')){
      int length=int(part.size())+int(at+part.size()<text.size());
      rows.append(QJsonObject{{"start",at},{"length",length},{"mixedSpacingPercent",0},{"inferred",true}});
      at+=length;
    }
  }
  return rows;
}
}
