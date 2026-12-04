#import <Vision/Vision.h>
#include "ui/document_file_rename.hpp"
#include "ui/ocr_clipboard.hpp"
#include "ui/ultimate_big_bang.hpp"

#include <QDateTime>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QObject>

namespace patchy::ui {

namespace {
NSArray<VNRecognizedTextObservation*>* recognized_lines(const QImage& image, QString* error) {
    CGImageRef pixels = image.toCGImage();
    if (!pixels) { if(error) *error=QObject::tr("Could not read image."); return nil; }
    VNImageRequestHandler* reader = [[VNImageRequestHandler alloc] initWithCGImage:pixels options:@{}];
    CGImageRelease(pixels);
    VNRecognizeTextRequest* request = [[VNRecognizeTextRequest alloc] init];
    request.recognitionLevel = VNRequestTextRecognitionLevelAccurate;
    request.recognitionLanguages = @[@"zh-Hans", @"en-US"];
    NSError* problem=nil;
    if (![reader performRequests:@[request] error:&problem]) {
      if(error) *error=QString::fromNSString(problem.localizedDescription);
      return nil;
    }
    return request.results;
}
}
ocr::Result mac_ocr_fields(const QImage& image, QString* error) {
  @autoreleasepool {
    ocr::Result result;
    for (VNRecognizedTextObservation* obs in recognized_lines(image,error)) {
      auto text=[obs topCandidates:1].firstObject;
      if (!text || !text.string.length) continue;
      const auto box=obs.boundingBox;
      ocr::Line line;
      line.text=QString::fromNSString(text.string).toStdString();
      line.box={box.origin.x*image.width(),(1-CGRectGetMaxY(box))*image.height(),
                box.size.width*image.width(),box.size.height*image.height()};
      line.quad=ocr::quad_from_box(line.box);
      const auto story=QString::fromNSString(text.string);
      auto runs=bigbang_runs().globalMatch(story);
      while (runs.hasNext()) {
        const auto m=runs.next();
        const auto range=NSMakeRange(m.capturedStart(),m.capturedLength());
        const auto part=[text boundingBoxForRange:range error:nil];
        const CGRect r=part.boundingBox;
        ocr::Word word;
        word.text=m.captured().toStdString();
        word.box={r.origin.x*image.width(),(1-CGRectGetMaxY(r))*image.height(),r.size.width*image.width(),r.size.height*image.height()};
        word.quad=ocr::quad_from_box(word.box);
        line.words.push_back(std::move(word));
      }
      result.lines.push_back(std::move(line));
    }
    return result;
  }
}
QStringList mac_ocr_lines(const QImage& image, QString* error) {
  @autoreleasepool {
    QStringList lines;
    for (VNRecognizedTextObservation* line in recognized_lines(image,error)) {
      auto candidate=[line topCandidates:1].firstObject;
      if (candidate) {
        const auto text=QString::fromNSString(candidate.string).trimmed();
        if(!text.isEmpty()) lines.push_back(text);
      }
    }
    return lines;
  }
}
QStringList mac_word_tokens(const QString& text) {
  @autoreleasepool {
    NSString* s=text.toNSString();
    __block NSUInteger end=0;
    __block QStringList tokens;
    [s enumerateSubstringsInRange:NSMakeRange(0,s.length) options:NSStringEnumerationByWords|NSStringEnumerationLocalized
       usingBlock:^(NSString* word, NSRange range, NSRange, BOOL*) {
      if(range.location>end) tokens << text.mid(end,range.location-end);
      tokens << QString::fromNSString(word); end=NSMaxRange(range);
    }];
    if(end<s.length) tokens << text.mid(end);
    return tokens;
  }
}
QString suggested_image_stem(const QImage& image) {
  @autoreleasepool {
    QString title;
    double largest = 0;
    QStringList lines;
    const QRegularExpression letters(QStringLiteral("\\p{L}"));
    const QRegularExpression unsafe(QStringLiteral("[^\\p{L}\\p{N} _-]+"));
    for (VNRecognizedTextObservation* line in recognized_lines(image,nullptr)) {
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
    if (title.isEmpty()) {
      CGImageRef pixels = image.toCGImage();
      if (!pixels) return {};
      VNImageRequestHandler* reader = [[VNImageRequestHandler alloc] initWithCGImage:pixels options:@{}];
      CGImageRelease(pixels);
      VNClassifyImageRequest* classify = [[VNClassifyImageRequest alloc] init];
      if (![reader performRequests:@[classify] error:nil]) return {};
      for (VNClassificationObservation* item in classify.results) {
        if (item.confidence < 0.7) continue;
        title = QString::fromNSString(item.identifier).section(',',0,0).replace('_',' ').remove(unsafe).simplified().left(28);
        if (!title.isEmpty()) break;
      }
      if (title.isEmpty()) return {};
    }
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
