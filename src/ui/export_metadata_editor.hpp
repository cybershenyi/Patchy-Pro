#pragma once
#include "ui/file_info_dialog.hpp"
#include "ui/edit_session_clock.hpp"
#include "ui/ui_text_size.hpp"
#include "ui/theme_qss.hpp"
#include <QToolButton>
#include <QMenu>
#include <QScreen>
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
  form.setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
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
  if (const auto editTime = EditSessionClock::read(packet); editTime > 0)
    form.addRow(title("累计编辑时间", "Total editing time"), new QLabel(EditSessionClock::duration(editTime), &panel));
  struct TagField { QLineEdit* box; IfdKind kind; uint16_t tag; std::string_view ns, key; };
  std::vector<TagField> tags;
  auto tag = [&](QString label, const std::string& value, IfdKind kind, uint16_t id, std::string_view ns, std::string_view key) {
    tags.push_back({field(label, QString::fromStdString(value)), kind,id,ns,key});
  };
  auto* presets = new QToolButton(&panel);
  presets->setObjectName("exportCameraPreset");
  presets->setText(title("选择机型…", "Choose a camera…"));
  presets->setPopupMode(QToolButton::InstantPopup);
  presets->setToolButtonStyle(Qt::ToolButtonTextOnly);
  presets->setCursor(Qt::PointingHandCursor);
  set_themed_style(*presets, QStringLiteral(R"(
    QToolButton#exportCameraPreset {
      padding: 4px 23px 4px 8px;
      text-align: left;
      color: @text_primary;
      background: @field_bg;
      border: 1px solid @field_border;
      border-radius: 4px;
    }
    QToolButton#exportCameraPreset:hover, QToolButton#exportCameraPreset:focus {
      border-color: @icon_accent;
    }
    QToolButton#exportCameraPreset::menu-indicator {
      image: url(@icon(chevron-down));
      subcontrol-origin: border;
      subcontrol-position: right center;
      right: 6px;
      width: 14px;
      height: 14px;
    }
  )"));
  auto* cameraMenu = new QMenu(presets);
  presets->setMenu(cameraMenu);
  form.addRow(title("机型预设", "Camera preset"), presets);
  tag(title("相机厂商","Camera make"), camera.make, IfdKind::Ifd0, md::exif_tag::kMake, md::xmp_ns::kTiff, "Make");
  tag(title("相机型号","Camera model"), camera.model, IfdKind::Ifd0, md::exif_tag::kModel, md::xmp_ns::kTiff, "Model");
  tag(title("镜头型号","Lens model"), camera.lens, IfdKind::Exif, md::exif_tag::kLensModel, md::xmp_ns::kAux, "Lens");
  tag(title("编辑软件","Editing software"), camera.software, IfdKind::Ifd0, md::exif_tag::kSoftware, md::xmp_ns::kXmp, "CreatorTool");
  // Use manufacturer specifications for descriptions, including the equivalent
  // focal length where published. These are editable presets, not EXIF detection.
  const auto addCamera = [&](QMenu* brand, const char* make, const char* model, const char* lens) {
    const std::array<QString,3> values{QString::fromLatin1(make),QString::fromLatin1(model),QString::fromLatin1(lens)};
    auto* action=brand->addAction(values[1]);
    QObject::connect(action,&QAction::triggered,&panel,[&,values] {
      for (std::size_t i=0; i<values.size(); ++i) {
        auto* input=tags[i].box;
        const bool modified=input->isModified() || input->text()!=values[i];
        input->setText(values[i]);
        input->setModified(modified);
      }
    });
  };
  auto* apple=cameraMenu->addMenu("Apple");
  for (auto legacy : {"iPhone 17 Pro","iPhone 17 Pro Max","iPhone 16 Pro","iPhone 16 Pro Max",
                      "iPhone 15 Pro","iPhone 15 Pro Max"})
    addCamera(apple,"Apple",legacy,"Main 24 mm eq. f/1.78");
  for (auto latest : {"iPhone 18 Pro","iPhone 18 Pro Max"})
    addCamera(apple,"Apple",latest,"Fusion Main 24 mm eq.");
  auto* xiaomi=cameraMenu->addMenu("Xiaomi");
  addCamera(xiaomi,"Xiaomi","Xiaomi 17 Ultra","Leica Main 23 mm eq. f/1.67");
  addCamera(xiaomi,"Xiaomi","Xiaomi 15 Ultra","Leica Main 23 mm eq. f/1.63");
  auto* vivo=cameraMenu->addMenu("vivo");
  addCamera(vivo,"vivo","vivo X300 Ultra","ZEISS Main 35 mm eq.");
  addCamera(vivo,"vivo","vivo X300 Pro","ZEISS Main 24 mm eq.");
  addCamera(vivo,"vivo","vivo X200 Pro","ZEISS Main 23 mm eq. f/1.57");
  auto* oppo=cameraMenu->addMenu("OPPO");
  addCamera(oppo,"OPPO","OPPO Find X9 Ultra","Hasselblad Main 23 mm eq. f/1.5");
  addCamera(oppo,"OPPO","OPPO Find X9 Pro","Main 23 mm eq.");
  addCamera(oppo,"OPPO","OPPO Find X8 Ultra","Main 23 mm eq. f/1.8");
  auto* samsung=cameraMenu->addMenu("Samsung");
  addCamera(samsung,"Samsung","Galaxy S26 Ultra","Wide 200 MP f/1.4");
  addCamera(samsung,"Samsung","Galaxy S25 Ultra","Wide 200 MP f/1.7");
  auto* dji=cameraMenu->addMenu("DJI");
  addCamera(dji,"DJI","Osmo Pocket 4","20 mm eq. f/2.0");
  addCamera(dji,"DJI","Osmo Pocket 3","20 mm eq. f/2.0");
  addCamera(dji,"DJI","Osmo Action 6","155 deg f/2.0-4.0");
  auto* insta=cameraMenu->addMenu("Insta360");
  addCamera(insta,"Insta360","Insta360 X6","Dual fisheye 7.78 mm eq.");
  addCamera(insta,"Insta360","Insta360 X5","Dual fisheye 6 mm eq.");
  addCamera(insta,"Insta360","Insta360 X4","Dual fisheye 6.7 mm eq.");
  addCamera(insta,"Insta360","Insta360 Ace Pro 2","13 mm eq. f/2.6");
  auto* cameras=cameraMenu->addMenu(title("数码相机", "Digital cameras"));
  addCamera(cameras,"Canon","Canon EOS R6 Mark III","");
  addCamera(cameras,"SONY","ILCE-7M4","");
  addCamera(cameras,"FUJIFILM","X100VI","FUJINON 23 mm f/2");
  addCamera(cameras,"RICOH IMAGING COMPANY, LTD.","RICOH GR IV","GR LENS 18.3 mm f/2.8");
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
  const int screenWidth = panel.screen()->availableGeometry().width();
  const auto* software = tags[3].box;
  const int textWidth = software->fontMetrics().horizontalAdvance(software->text());
  panel.resize(std::min(screenWidth - 32, std::max(ui_text_length(580), textWidth + ui_text_length(160))),
               panel.sizeHint().height());
  return panel.exec()==QDialog::Accepted;
}
}
