#import <Vision/Vision.h>
#include "ui/document_file_rename.hpp"

#include <QDateTime>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace patchy::ui {

QString suggested_image_stem(const QImage& image) {
  @autoreleasepool {
    CGImageRef pixels = image.toCGImage();
    if (!pixels) return {};
    VNImageRequestHandler* reader = [[VNImageRequestHandler alloc] initWithCGImage:pixels options:@{}];
    CGImageRelease(pixels);
    VNRecognizeTextRequest* request = [[VNRecognizeTextRequest alloc] init];
    request.recognitionLevel = VNRequestTextRecognitionLevelAccurate;
    request.recognitionLanguages = @[@"zh-Hans", @"en-US"];
    if (![reader performRequests:@[request] error:nil]) return {};
    QString title;
    double largest = 0;
    QStringList lines;
    const QRegularExpression letters(QStringLiteral("\\p{L}"));
    const QRegularExpression unsafe(QStringLiteral("[^\\p{L}\\p{N} _-]+"));
    for (VNRecognizedTextObservation* line in request.results) {
      VNRecognizedText* candidate = [line topCandidates:1].firstObject;
      if (!candidate || candidate.confidence < 0.35) continue;
      QString text = QString::fromNSString(candidate.string).simplified();
      if (!text.contains(letters)) continue;
      lines << text;
      const double height = line.boundingBox.size.height;
      if (height > largest && text.size() > 1) {
        const QString cleaned = text.remove(unsafe).trimmed();
        if (cleaned.isEmpty()) continue;
        title = cleaned.left(28);
        largest = height;
      }
    }
    if (title.isEmpty()) return {};
    // A repeated pair of Han characters in separate lines can identify the subject of
    // a short status heading. Count each line once and skip generic interface labels.
    QHash<QString, int> frequency;
    QString topic;
    int best = 1;
    const QSet<QString> generic{"详情", "查看", "立即", "成功", "用户", "更多", "设置", "取消", "确定"};
    for (const QString& line : lines) {
      QSet<QString> seen;
      for (qsizetype i = 1; i < line.size(); ++i) {
        if (line[i - 1].script() != QChar::Script_Han || line[i].script() != QChar::Script_Han) continue;
        const QString pair = line.mid(i - 1, 2);
        if (seen.contains(pair) || generic.contains(pair) || title.contains(pair)) continue;
        seen.insert(pair);
        const int count = ++frequency[pair];
        if (count > best) { best = count; topic = pair; }
      }
    }
    if (!topic.isEmpty()) title += "_" + topic;
    return title + "_" + QDateTime::currentDateTime().toString("MMddHHmm");
  }
}

}  // namespace patchy::ui
