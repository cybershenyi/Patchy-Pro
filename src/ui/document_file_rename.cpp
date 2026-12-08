#include "ui/document_file_rename.hpp"

#include "ui/action_icons.hpp"
#include "ui/dialog_utils.hpp"
#include "ui/project_ledger.hpp"
#include "ui/qt_paths.hpp"
#include "ui/export_card_motion.hpp"
#include "ui/theme_qss.hpp"

#include <QAction>
#include <QCheckBox>
#include <QCoreApplication>
#include <QGraphicsOpacityEffect>
#include <QImageReader>
#include <QPointer>
#include <QPropertyAnimation>
#include <QRegularExpression>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include "ui/localization.hpp"
#include <QDialog>
#include <QThread>
#include <QTimer>
#include <memory>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRandomGenerator>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <filesystem>
#include <system_error>
#include <utility>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace patchy::ui {
namespace {

bool is_windows_device_name(const QString& name) {
  // Windows reserves these with any extension ("con.psd", "nul.tar.gz") and ignores
  // trailing spaces before the dot; superscript digits count too.
  const auto base = name.section(QLatin1Char('.'), 0, 0).trimmed().toUpper();
  static const std::array<QString, 4> plain = {QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"),
                                               QStringLiteral("NUL")};
  for (const auto& reserved : plain) {
    if (base == reserved) return true;
  }
  if (base.size() == 4 && (base.startsWith(QStringLiteral("COM")) || base.startsWith(QStringLiteral("LPT")))) {
    const auto digit = base.at(3);
    return (digit >= QLatin1Char('0') && digit <= QLatin1Char('9')) || digit == QChar(0x00B9) ||
           digit == QChar(0x00B2) || digit == QChar(0x00B3);
  }
  return false;
}

// Same file under two spellings: `to` names the file `from` names (a case-only
// change on a case-insensitive file system), not a second file.
bool names_same_file(const QString& from, const QString& to) {
  if (QFileInfo(from).fileName().compare(QFileInfo(to).fileName(), Qt::CaseInsensitive) != 0) {
    return false;
  }
  std::error_code error;
  const bool same = std::filesystem::equivalent(to_filesystem_path(from), to_filesystem_path(to), error);
  return same && !error;
}

#ifdef Q_OS_WIN
QString windows_error_text(DWORD code) {
  wchar_t* buffer = nullptr;
  const auto length = FormatMessageW(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0,
      reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
  QString text = length > 0 ? QString::fromWCharArray(buffer, static_cast<int>(length)).trimmed() : QString();
  if (buffer != nullptr) LocalFree(buffer);
  return text.isEmpty() ? QStringLiteral("Windows error %1").arg(code) : text;
}
#endif

// One rename that refuses an existing target. MoveFileExW without
// MOVEFILE_REPLACE_EXISTING on Windows, for its own error codes (a file another
// program holds open is a sharing violation there). Elsewhere QFile::rename, whose
// engine refuses an existing target (renameat2 RENAME_NOREPLACE or link/unlink on
// Linux, renamex_np RENAME_EXCL on macOS).
FileRenameResult rename_once(const QString& from, const QString& to) {
#ifdef Q_OS_WIN
  const auto source = to_filesystem_path(from);
  const auto target = to_filesystem_path(to);
  if (MoveFileExW(source.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH) != 0) {
    return {FileRenameStatus::Renamed, {}};
  }
  const auto code = GetLastError();
  switch (code) {
    case ERROR_FILE_EXISTS:
    case ERROR_ALREADY_EXISTS:
      return {FileRenameStatus::TargetExists, {}};
    case ERROR_FILE_NOT_FOUND:
      return {FileRenameStatus::SourceMissing, {}};
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
      return {FileRenameStatus::Failed,
              QCoreApplication::translate("patchy::ui::MainWindow", "The file is open in another program.")};
    default:
      return {FileRenameStatus::Failed, windows_error_text(code)};
  }
#else
  QFile file(from);
  if (file.rename(to)) {
    return {FileRenameStatus::Renamed, {}};
  }
  if (!QFileInfo::exists(from)) return {FileRenameStatus::SourceMissing, {}};
  if (QFileInfo::exists(to)) return {FileRenameStatus::TargetExists, {}};
  return {FileRenameStatus::Failed, file.errorString()};
#endif
}

QString unique_sibling_temporary(const QString& path) {
  const QFileInfo info(path);
  for (;;) {
    const auto candidate = info.dir().filePath(QStringLiteral("%1.%2-%3.patchy-rename")
                                                   .arg(info.fileName())
                                                   .arg(QCoreApplication::applicationPid())
                                                   .arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0')));
    if (!QFileInfo::exists(candidate) && !QFileInfo(candidate).isSymLink()) {
      return candidate;
    }
  }
}

}  // namespace

FileNameParts split_file_name(const QString& file_name) {
  const auto dot = file_name.lastIndexOf(QLatin1Char('.'));
  if (dot <= 0) {
    return {file_name, QString()};
  }
  return {file_name.left(dot), file_name.mid(dot)};
}

QString file_name_problem(const QString& stem, const QString& extension) {
  if (stem.trimmed().isEmpty()) {
    return QCoreApplication::translate("patchy::ui::MainWindow", "Enter a file name.");
  }
  for (const auto character : stem) {
    if (character == QLatin1Char('/') || character == QLatin1Char('\\')) {
      return QCoreApplication::translate("patchy::ui::MainWindow", "A file name cannot contain / or \\.");
    }
    if (character.unicode() < 0x20 || character.unicode() == 0x7f) {
      return QCoreApplication::translate("patchy::ui::MainWindow", "A file name cannot contain control characters.");
    }
#if defined(Q_OS_WIN)
    if (QStringLiteral("<>:\"|?*").contains(character)) {
      return QCoreApplication::translate("patchy::ui::MainWindow",
                                         "A file name cannot contain any of these characters: %1")
          .arg(QStringLiteral("< > : \" | ? *"));
    }
#elif defined(Q_OS_MACOS)
    if (character == QLatin1Char(':')) {
      return QCoreApplication::translate("patchy::ui::MainWindow",
                                         "A file name cannot contain any of these characters: %1")
          .arg(QStringLiteral(":"));
    }
#endif
  }
  const auto name = stem + extension;
  if (std::all_of(stem.begin(), stem.end(),
                  [](QChar character) { return character == QLatin1Char('.') || character == QLatin1Char(' '); })) {
    return QCoreApplication::translate("patchy::ui::MainWindow", "A file name cannot be only dots and spaces.");
  }
#ifdef Q_OS_WIN
  if (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' '))) {
    return QCoreApplication::translate("patchy::ui::MainWindow", "A file name cannot end with a dot or a space.");
  }
#endif
  if (is_windows_device_name(name)) {
    return QCoreApplication::translate("patchy::ui::MainWindow", "%1 is a reserved device name on Windows.")
        .arg(name.section(QLatin1Char('.'), 0, 0).trimmed());
  }
#ifdef Q_OS_WIN
  const bool too_long = name.size() > 255;
#else
  const bool too_long = name.toUtf8().size() > 255;
#endif
  if (too_long) {
    return QCoreApplication::translate("patchy::ui::MainWindow", "The file name is too long.");
  }
  return {};
}

FileRenameResult rename_file_without_replacing(const QString& from, const QString& to) {
  if (!QFileInfo::exists(from)) {
    return {FileRenameStatus::SourceMissing, {}};
  }
  if (QFileInfo::exists(to) || QFileInfo(to).isSymLink()) {
    if (from == to || !names_same_file(from, to)) {
      return {FileRenameStatus::TargetExists, {}};
    }
    // A case-only change on a case-insensitive file system: `to` is this file.
    // Two plain renames through a name nothing else uses, each refusing a target.
    const auto temporary = unique_sibling_temporary(from);
    if (const auto moved = rename_once(from, temporary); moved.status != FileRenameStatus::Renamed) {
      return moved;
    }
    const auto renamed = rename_once(temporary, to);
    if (renamed.status != FileRenameStatus::Renamed) {
      (void)rename_once(temporary, from);
    }
    return renamed;
  }
  return rename_once(from, to);
}

bool needs_psd_rename_copy(const QString& path) {
  const QFileInfo source(path);
  static const QStringList images = {"png","jpg","jpeg","webp","gif","bmp","tif","tiff","heic","heif","avif"};
  if (path.isEmpty() || !images.contains(source.suffix().toLower())) return false;
  const auto components = source.absolutePath().toLower().split('/');
  for (const auto& part : components) {
    if (part == "com.tencent.xinwechat" || part.endsWith(".com.tencent.xinwechat") || part == "xwechat_files" || part == "wechat files" ||
        part == "wechatwork" || part == "com.tencent.wechat" || part == "微信文件") return true;
  }
  return !QFileInfo(source.absolutePath()).isWritable();
}

QString save_rename_copy(const QString& folder, const QString& stem, const std::function<bool(const QString&)>& save) {
  if (const auto error = file_name_problem(stem, ".psd"); !error.isEmpty()) return error;
  if (folder.isEmpty() || !QDir().mkpath(folder)) return project_ledger::label("无法创建文件夹：%1","Could not create folder: %1").arg(folder);
  const QString path = QDir(folder).absoluteFilePath(stem + ".psd");
  QFile reservation(path);
  if (!reservation.open(QIODevice::WriteOnly | QIODevice::NewOnly))
    return path + QStringLiteral(": ") + reservation.errorString();
  reservation.close();
  if (save(path)) return {};
  if (QFileInfo(path).size() == 0) reservation.remove();
  return project_ledger::label("无法保存 %1","Could not save %1").arg(path);
}

static bool request_file_rename_impl(QWidget* parent, const QString& current_path,
                                    const std::function<QString(const FileRenameChanges&)>& attempt,
                                    QRect tab_anchor, std::function<QImage()> source_image, bool start_image_naming,
                                    const QString& proposed_stem, const QString& paired_path, bool document_rename) {
  const QFileInfo current(current_path);
  const auto current_name = current.fileName();
  const bool psd_copy = document_rename && needs_psd_rename_copy(current_path);
  auto parts = split_file_name(current_name);
  if (psd_copy) parts.extension = ".psd";

  QDialog dialog(parent);
  dialog.setObjectName(QStringLiteral("patchyRenameFileDialog"));
  auto* root = new QVBoxLayout(&dialog);
  auto* content =
      install_dark_dialog_chrome(dialog, root, QCoreApplication::translate("patchy::ui::MainWindow", "Rename File"));
  auto* body = new QVBoxLayout();
  body->setContentsMargins(14, 12, 14, 12);
  body->setSpacing(10);
  content->addLayout(body);

  auto* form = new QFormLayout();
  auto* field_row = new QHBoxLayout();
  field_row->setSpacing(4);
  auto* name_edit = new QLineEdit(proposed_stem.isEmpty() ? parts.stem : proposed_stem, &dialog);
  name_edit->setObjectName(QStringLiteral("renameFileNameEdit"));
  name_edit->setMinimumWidth(300);
  const auto original_stem = parts.stem;
  std::size_t name_revision = 0;
  auto* reset_name = name_edit->addAction(
      themed_glyph_icon(QStringLiteral("rename-reset"), 16, &ThemePalette::text_primary,
                       [](QPainter& painter, const QColor& ink) {
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(ink, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawArc(QRectF(3, 3, 10, 10), 140 * 16, -290 * 16);
        QPainterPath arrow;
        arrow.moveTo(3.0, 3.0);
        arrow.lineTo(3.0, 6.3);
        arrow.lineTo(6.3, 6.3);
        painter.drawPath(arrow);
      }), QLineEdit::TrailingPosition);
  reset_name->setObjectName(QStringLiteral("renameFileResetNameAction"));
  reset_name->setText(QObject::tr("Restore original file name"));
  reset_name->setToolTip(reset_name->text());
  reset_name->setEnabled(name_edit->text() != original_stem);
  QObject::connect(name_edit, &QLineEdit::textChanged, &dialog, [&, reset_name](const QString& name) {
    ++name_revision;
    reset_name->setEnabled(name != original_stem);
  });
  QObject::connect(reset_name, &QAction::triggered, &dialog, [name_edit, original_stem] {
    name_edit->setText(original_stem);
    name_edit->setFocus();
    name_edit->selectAll();
  });
  field_row->addWidget(name_edit, 1);
  auto* extension_label = new QLabel(parts.extension, &dialog);
  extension_label->setObjectName(QStringLiteral("renameFileExtensionLabel"));
  extension_label->setVisible(paired_path.isEmpty() && !parts.extension.isEmpty());
  field_row->addWidget(extension_label);
  form->addRow(QCoreApplication::translate("patchy::ui::MainWindow", "Name:"), field_row);
  body->addLayout(form);
  QList<QPair<QString, QCheckBox*>> targets{{current_path, nullptr}};
  if (!paired_path.isEmpty()) {
    targets.append({paired_path, nullptr});
    for (auto& [path, checkbox] : targets) {
      const auto filename = QFileInfo(path).fileName();
      checkbox = new QCheckBox(&dialog);
      checkbox->setText(checkbox->fontMetrics().elidedText(filename, Qt::ElideMiddle, 340)
                            .replace(u'&', QStringLiteral("&&")));
      checkbox->setToolTip(path);
      checkbox->setChecked(true);
      body->addWidget(checkbox);
    }
  }

  auto* problem_label = new QLabel(&dialog);
  problem_label->setObjectName(QStringLiteral("renameFileProblemLabel"));
  problem_label->setWordWrap(true);
  problem_label->setVisible(false);
  set_themed_style(*problem_label,
                   QStringLiteral("QLabel#renameFileProblemLabel { background: @warning_banner_bg; border: 1px solid "
                                  "@warning_banner_border; border-radius: 3px; color: @warning_banner_text; "
                                  "padding: 7px 9px; }"));
  body->addWidget(problem_label);

  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
  body->addWidget(buttons);
  auto* ok_button = buttons->button(QDialogButtonBox::Ok);
  ok_button->setText(QCoreApplication::translate("patchy::ui::MainWindow", "Rename"));

  if (psd_copy) ok_button->setText(project_ledger::label("另存为 PSD","Save as PSD"));

  const auto show_problem = [problem_label, ok_button](const QString& problem, bool blocks_ok) {
    problem_label->setText(problem);
    problem_label->setVisible(!problem.isEmpty());
    ok_button->setEnabled(!blocks_ok || problem.isEmpty());
  };
  const auto changes_for = [&](const QString& stem, FileRenameChanges* changes) {
    for (const auto& [path, checkbox] : targets) {
      if (checkbox && !checkbox->isChecked()) continue;
      const QFileInfo file(path);
      const auto extension = psd_copy ? QStringLiteral(".psd") : split_file_name(file.fileName()).extension;
      if (const auto problem = file_name_problem(stem, extension); !problem.isEmpty()) return problem;
      const auto new_name = stem + extension;
      if (changes && new_name != file.fileName()) changes->append({path, file.dir().filePath(new_name)});
    }
    return QString{};
  };
  const auto validate = [&] {
    show_problem(changes_for(name_edit->text(), nullptr), true);
    if (targets.size() > 1 && !targets[0].second->isChecked() && !targets[1].second->isChecked()) {
      ok_button->setEnabled(false);
    }
  };
  QObject::connect(name_edit, &QLineEdit::textChanged, &dialog, validate);
  for (const auto& target : targets) {
    if (target.second) QObject::connect(target.second, &QCheckBox::toggled, &dialog, validate);
  }
#ifdef Q_OS_MACOS
  if (source_image) {
    auto* suggest = new QPushButton(QCoreApplication::translate("patchy::ui::MainWindow", "Name from image"), &dialog);
    suggest->setObjectName("nameFromImage");
    suggest->setAutoDefault(false);
    field_row->addWidget(suggest);
    QObject::connect(suggest, &QPushButton::clicked, &dialog, [=, &dialog, &name_revision] {
      const auto initial_revision = name_revision;
      const auto image = source_image();
      suggest->setEnabled(false);
      auto result = std::make_shared<QString>();
      auto* worker = QThread::create([image, result] { *result = suggested_image_stem(image); });
      QObject::connect(worker, &QThread::finished, &dialog, [=, &name_revision] {
        suggest->setEnabled(true);
        if (name_revision != initial_revision) return;
        if (result->isEmpty()) {
          show_problem(QCoreApplication::translate("patchy::ui::MainWindow", "No text was recognized"), false);
          return;
        }
        name_edit->setText(*result);
        name_edit->selectAll();
        name_edit->setFocus();
      });
      QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
      worker->start();
    });
    if (start_image_naming) QTimer::singleShot(0, suggest, &QPushButton::click);
  }
#else
  Q_UNUSED(source_image);
  Q_UNUSED(start_image_naming);
#endif
  if (tab_anchor.isValid()) dialog.setProperty("documentTabAnchor", tab_anchor);
  bool renamed = false;
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
    FileRenameChanges changes;
    if (const auto problem = changes_for(name_edit->text(), &changes); !problem.isEmpty()) {
      show_problem(problem, true);
      return;
    }
    if (changes.isEmpty()) {
      dialog.reject();
      return;
    }
    const auto error = attempt(changes);
    if (!error.isEmpty()) {
      // The disk said no (a file of that name, a lock): keep the dialog for
      // another name, with OK live so the same name can be retried.
      show_problem(error, false);
      name_edit->setFocus();
      name_edit->selectAll();
      return;
    }
    renamed = true;
    dialog.accept();
  });
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

  name_edit->selectAll();
  name_edit->setFocus();
  (void)exec_dialog(dialog);
  return renamed;
}

bool request_file_rename(QWidget* parent, const QString& current_path,
                         const std::function<QString(const QString& new_path)>& attempt,
                         QRect tab_anchor, std::function<QImage()> source_image, bool start_image_naming,
                         const QString& proposed_stem) {
  return request_file_rename_impl(parent, current_path, [&](const FileRenameChanges& changes) {
    return attempt(changes.front().second);
  }, tab_anchor, std::move(source_image), start_image_naming, proposed_stem, {}, true);
}

bool request_export_file_rename(QWidget* parent, const QString& image_path, const QString& psd_path,
                                const std::function<QString(const FileRenameChanges&)>& attempt,
                                QRect anchor, QImage image) {
  return request_file_rename_impl(parent, image_path, attempt, anchor,
                                  [image = std::move(image)] { return image; }, true, {}, psd_path, false);
}

#ifdef Q_OS_MACOS
void show_dropped_image_name_suggestion(QTabWidget* tabs, QWidget* canvas, const QString& path,
                                        const QString& stem, std::function<void(const QString&)> accept) {
  const QFileInfo info(path);
  const auto ext = split_file_name(info.fileName()).extension;
  if (canvas->property("imageNamingSource").toString() != path || stem.isEmpty() ||
      !file_name_problem(stem, ext).isEmpty() || tabs->indexOf(canvas) < 0) return;
  const auto proposed = stem + ext;
  auto* card=new QFrame(tabs);
  card->setObjectName("droppedImageNameSuggestion");
  card->setProperty("imageNamingSource",path);
  card->setAutoFillBackground(true);
  card->setFrameShape(QFrame::StyledPanel);
  card->setFocusPolicy(Qt::NoFocus);
  card->hide();
  QObject::connect(canvas,&QObject::destroyed,card,&QObject::deleteLater);
  const bool zh=LocalizationManager::instance().current_language().startsWith("zh");
  auto* row=new QHBoxLayout(card);
  row->setContentsMargins(8,5,6,5);
  row->setSpacing(6);
  set_themed_style(*card,QStringLiteral(
      "QFrame#droppedImageNameSuggestion {background:@panel_bg; border:1px solid @panel_border_strong; border-radius:6px;}"
      "QToolButton {border:1px solid @button_border; border-radius:4px; padding:3px 7px; background:@button_bg; color:@text_primary;}"
      "QToolButton:hover {border-color:@accent;}"
      "QToolButton#applyDroppedImageName {background:@accent; color:@text_on_accent; border:1px solid @accent;}"
      "QToolButton#applyDroppedImageName:hover {background:@accent_pressed_bg;}"));
  auto* preview=new QLabel(card);
  preview->setTextFormat(Qt::PlainText);
  preview->setText(preview->fontMetrics().elidedText(proposed,Qt::ElideMiddle,std::clamp(tabs->width()-220,140,380)));
  preview->setToolTip(proposed);
  row->addWidget(preview);
  auto* apply=new QToolButton(card);
  apply->setObjectName("applyDroppedImageName");
  apply->setText(zh ? QStringLiteral("重命名") : QStringLiteral("Rename"));
  const QString target = QDir(info.absolutePath()).filePath(proposed);
  apply->setToolTip(target);
  auto* skip=new QToolButton(card);
  skip->setText(zh ? QStringLiteral("忽略") : QStringLiteral("Dismiss"));
  for(auto* button:{apply,skip}) { button->setFocusPolicy(Qt::NoFocus); row->addWidget(button); }
  QObject::connect(skip,&QToolButton::clicked,card,&QWidget::deleteLater);
  const QPointer<QTabWidget> tabs_guard(tabs);
  const QPointer<QWidget> canvas_guard(canvas);
  QObject::connect(apply, &QToolButton::clicked, card,
                   [card, tabs_guard, canvas_guard, path, target, accept = std::move(accept),
                    accepted = false]() mutable {
    if (std::exchange(accepted, true)) return;
    // The rename can pump events and delete the card. Dismiss it and let the
    // click unwind before running a job that owns its arguments independently.
    const auto context = canvas_guard;
    auto rename = [tabs_guard, canvas_guard, path, target, accept] {
      if (!tabs_guard || !canvas_guard || tabs_guard->indexOf(canvas_guard.data()) < 0 ||
          canvas_guard->property("imageNamingSource").toString() != path) return;
      accept(target);
    };
    const QPointer<QFrame> card_guard(card);
    card->hide();
    if (card_guard) card_guard->deleteLater();
    if (context) QMetaObject::invokeMethod(context.data(), std::move(rename), Qt::QueuedConnection);
  });
  auto* opacity=new QGraphicsOpacityEffect(card);
  card->setGraphicsEffect(opacity);
  auto* fade=new QPropertyAnimation(opacity,"opacity",card);
  auto present=[=] {
    if (!canvas_guard || tabs->currentWidget()!=canvas_guard.data()) {
      if (card->property("presented").toBool()) card->deleteLater();
      return;
    }
    if(card->property("presented").toBool()) return;
    card->setProperty("presented",true);
    card->adjustSize();
    auto* bar=tabs->tabBar();
    const auto anchor=bar->mapTo(tabs,bar->tabRect(tabs->indexOf(canvas_guard.data())).bottomLeft());
    const QPoint resting(std::clamp(anchor.x(),0,std::max(0,tabs->width()-card->width())),anchor.y()+4);
    auto* arrival=new QPropertyAnimation(card,"pos",card);
    arrival->setDuration(680);
    arrival->setStartValue(resting+QPoint(4,9));
    arrival->setKeyValueAt(.68,resting+QPoint(0,-2));
    arrival->setEndValue(resting);
    arrival->setEasingCurve(QEasingCurve::OutCubic);
    arrival->start(QAbstractAnimation::DeleteWhenStopped);
    opacity->setOpacity(0);
    card->show(); card->raise();
    fade->setDuration(340); fade->setStartValue(0.); fade->setEndValue(1.); fade->start();
    QTimer::singleShot(5680,card,[=] {
      if (card->isHidden()) return;
      QPixmap snapshot(card->size());
      snapshot.fill(Qt::transparent);
      card->render(&snapshot);
      const QRect origin=card->geometry();
      card->hide();
      new ExportCardMotion(tabs,std::move(snapshot),origin,{},{},ExportCardEffect::Dust,{});
      card->deleteLater();
    });
  };
  QObject::connect(tabs,&QTabWidget::currentChanged,card,present);
  present();
}

void suggest_dropped_image_name(QTabWidget* tabs, QWidget* canvas, const QString& path,
                                std::function<void(const QString&)> accept) {
  const QFileInfo info(path);
  static const QRegularExpression opaque(QStringLiteral(
      "^(?:(?:mmexport|wx_camera)[_-]?[0-9]{10,}|(?:(?:wx|img)[_-]?)?(?:[a-f0-9]{16,}|[a-f0-9]{8}(?:-[a-f0-9]{4}){3}-[a-f0-9]{12}|(?=[a-z0-9]*[0-9])(?=[a-z0-9]*[a-z])[a-z0-9]{26,}))$"),
      QRegularExpression::CaseInsensitiveOption);
  if (!opaque.match(info.completeBaseName()).hasMatch() ||
      !QImageReader::supportedImageFormats().contains(info.suffix().toLower().toLatin1())) return;
  canvas->setProperty("imageNamingSource",path);
  const QPointer<QTabWidget> tabs_guard(tabs);
  QTimer::singleShot(2200,canvas,[=] {
    if (!tabs_guard || tabs_guard->indexOf(canvas)<0 || canvas->property("imageNamingSource").toString()!=path) return;
    auto result = std::make_shared<QString>();
    auto* worker = QThread::create([path,result] {
      QImageReader file(path);
      file.setAutoTransform(true);
      const auto size=file.size();
      if (size.isValid() && std::max(size.width(),size.height())>1700)
        file.setScaledSize(size.scaled(1700,1700,Qt::KeepAspectRatio));
      const auto image=file.read();
      if (!image.isNull()) *result=suggested_image_stem(image);
    });
    QObject::connect(worker,&QThread::finished,canvas,[=] {
      if (tabs_guard) show_dropped_image_name_suggestion(tabs_guard.data(), canvas, path, *result, accept);
    });
    QObject::connect(worker,&QThread::finished,worker,&QObject::deleteLater);
    worker->start();
  });
}
#endif

}  // namespace patchy::ui
