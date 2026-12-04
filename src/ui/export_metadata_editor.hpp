#pragma once
#include "ui/file_info_dialog.hpp"
#include "ui/localization.hpp"
#include "formats/metadata/exif_tags.hpp"
#include "formats/metadata/tiff_ifd.hpp"
#include "formats/metadata/metadata_view.hpp"
#include "formats/metadata/xmp.hpp"
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QDialog>
#include <QLabel>
#include <QDateTime>
#include <cmath>
#include <array>
#include <QCheckBox>

namespace patchy::ui {
inline bool edit_export_metadata(QWidget* parent, Document& doc, QSize size, QString bytes, bool* exportAll = nullptr) {
  namespace md = metadata;
  using md::IfdKind;
  const bool zh = LocalizationManager::instance().current_language().startsWith("zh");
  auto title = [zh](const char* cn, const char* en) { return QString::fromUtf8(zh ? cn : en); };
  QDialog panel(parent);
  panel.setWindowTitle(title("修改元数据", "Edit metadata"));
  QFormLayout form(&panel);
  auto& info = doc.file_info();
  const auto camera = md::summarize_camera(info);
  const auto parsed = info.exif ? md::parse_tiff(*info.exif) : std::nullopt;
  auto stream = parsed.value_or(md::TiffStream{});
  auto packet = info.xmp ? md::parse_xmp(*info.xmp).value_or(md::XmpPacket{}) : md::XmpPacket{};
  const auto field = [&](QString label, QString value) {
    auto* edit = new QLineEdit(value, &panel);
    form.addRow(label, edit);
    return edit;
  };
  form.addRow(new QLabel(QStringLiteral("%1 × %2 px   ·   %3").arg(size.width()).arg(size.height()).arg(bytes), &panel));
  struct TagField { QLineEdit* box; IfdKind kind; uint16_t tag; std::string_view ns, key; };
  std::vector<TagField> tags;
  auto tag = [&](QString label, const std::string& value, IfdKind kind, uint16_t id, std::string_view ns, std::string_view key) {
    tags.push_back({field(label, QString::fromStdString(value)), kind,id,ns,key});
  };
  tag(title("相机厂商","Camera make"), camera.make, IfdKind::Ifd0, md::exif_tag::kMake, md::xmp_ns::kTiff, "Make");
  tag(title("相机型号","Camera model"), camera.model, IfdKind::Ifd0, md::exif_tag::kModel, md::xmp_ns::kTiff, "Model");
  tag(title("镜头型号","Lens model"), camera.lens, IfdKind::Exif, md::exif_tag::kLensModel, md::xmp_ns::kAux, "Lens");
  tag(title("编辑软件","Editing software"), camera.software, IfdKind::Ifd0, md::exif_tag::kSoftware, md::xmp_ns::kXmp, "CreatorTool");
  const auto* base = stream.find(IfdKind::Ifd0);
  auto* entry = base ? base->find(md::exif_tag::kDateTime) : nullptr;
  tag(title("编辑日期","Modified"), entry ? stream.string_value(*entry) : std::string{}, IfdKind::Ifd0,
      md::exif_tag::kDateTime, md::xmp_ns::kXmp, "ModifyDate");
  tags.back().box->setPlaceholderText("yyyy:MM:dd HH:mm:ss");
  auto coordinate = [&](QString name, std::optional<double> v) { return field(name, v ? QString::number(*v,'f',7) : QString()); };
  auto* lat = coordinate(title("纬度","Latitude"), camera.latitude);
  auto* lon = coordinate(title("经度","Longitude"), camera.longitude);
  auto ppi = [&](QString name, double value) {
    auto* spin = new QDoubleSpinBox(&panel); spin->setRange(0.01, 65535); spin->setValue(value); form.addRow(name,spin); return spin;
  };
  auto* x = ppi(title("水平 DPI","Horizontal DPI"),doc.print_settings().horizontal_ppi);
  auto* y = ppi(title("垂直 DPI","Vertical DPI"),doc.print_settings().vertical_ppi);
  auto* include = new QCheckBox(title("导出全部元数据（含位置）", "Export all metadata, including location"), &panel);
  if (exportAll) { include->setChecked(*exportAll); form.addRow(include); }
  else include->hide();
  QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &panel);
  form.addRow(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&panel,&QDialog::reject);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&panel,[&] {
    const bool gpsChanged = lat->isModified() || lon->isModified();
    bool a,b;
    double latitude = lat->text().toDouble(&a), longitude = lon->text().toDouble(&b);
    if (gpsChanged && !(lat->text().isEmpty() && lon->text().isEmpty()) &&
        (!a || !b || !std::isfinite(latitude) || !std::isfinite(longitude) || std::abs(latitude)>90 || std::abs(longitude)>180)) {
      QMessageBox::information(&panel,panel.windowTitle(), title("请输入有效的经纬度，或同时清空两项。","Enter valid coordinates or clear both fields.")); return;
    }
    const auto date = QDateTime::fromString(tags.back().box->text(), "yyyy:MM:dd HH:mm:ss");
    if (tags.back().box->isModified() && !tags.back().box->text().isEmpty() && !date.isValid()) {
      tags.back().box->setFocus(); tags.back().box->selectAll(); return;
    }
    bool edited = gpsChanged;
    for (const auto& t : tags) {
      if (!t.box->isModified()) continue;
      edited = true;
      auto value = t.box->text().trimmed().toStdString();
      if (value.empty()) {
        stream.find_or_add(t.kind).erase(t.tag);
        packet.erase(t.ns,t.key);
      } else {
        stream.set_ascii(t.kind,t.tag,value);
        packet.set_simple(t.ns,t.key,t.tag == md::exif_tag::kDateTime ? date.toString("yyyy-MM-ddTHH:mm:ss").toStdString() : value);
      }
    }
    if (gpsChanged) {
      auto coord = [&](int tag, double v, const char* ref) {
        auto& gps = stream.find_or_add(IfdKind::Gps);
        gps.erase(tag); gps.erase(tag+1);
        if (lat->text().isEmpty()) return;
        stream.set_ascii(IfdKind::Gps,tag,ref);
        const auto micro = std::llround(std::abs(v)*3600000000.0);
        std::vector<uint8_t> data;
        for (const auto& part : std::array<std::pair<uint32_t,uint32_t>,3>{{{uint32_t(micro/3600000000LL),1},{uint32_t(micro/60000000%60),1},{uint32_t(micro%60000000),1000000}}}) {
          stream.set_rational(IfdKind::Gps,tag+1,part.first,part.second);
          const auto& bytes = gps.find(tag+1)->data;
          data.insert(data.end(),bytes.begin(),bytes.end());
        }
        auto* out = gps.find(tag+1); out->data=std::move(data); out->count=3;
      };
      coord(1,latitude,latitude<0?"S":"N"); coord(3,longitude,longitude<0?"W":"E");
      packet.erase(md::xmp_ns::kExif,"GPSLatitude"); packet.erase(md::xmp_ns::kExif,"GPSLongitude");
    }
    const bool dpiChanged = x->value() != doc.print_settings().horizontal_ppi || y->value() != doc.print_settings().vertical_ppi;
    if (dpiChanged) {
      stream.set_rational(IfdKind::Ifd0, md::exif_tag::kXResolution, uint32_t(std::lround(x->value()*100)),100);
      stream.set_rational(IfdKind::Ifd0, md::exif_tag::kYResolution, uint32_t(std::lround(y->value()*100)),100);
      stream.set_short(IfdKind::Ifd0, md::exif_tag::kResolutionUnit, 2);
    }
    if (edited || dpiChanged) {
      if (info.exif && (!parsed || parsed->truncated)) {
        QMessageBox::information(&panel,panel.windowTitle(),title("原 EXIF 数据不完整，无法安全更新。","The existing EXIF block is incomplete.")); return;
      }
      info.exif=make_metadata_bytes(md::write_tiff(stream));
      const auto xml=md::serialize_xmp(packet);
      info.xmp=make_metadata_bytes({xml.begin(),xml.end()});
    }
    doc.print_settings().horizontal_ppi=x->value();
    doc.print_settings().vertical_ppi=y->value();
    if (exportAll) *exportAll = include->isChecked();
    panel.accept();
  });
  return panel.exec()==QDialog::Accepted;
}
}
