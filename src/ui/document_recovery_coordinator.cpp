#include "ui/document_recovery_coordinator.hpp"
#include "ui/scratch_location.hpp"
#include <QStandardPaths>
#include <QFile>

#ifndef Q_OS_WASM

#include "psd/psd_document_io.hpp"
#include "ui/background_workers.hpp"
#include "ui/qt_paths.hpp"

#include <QApplication>
#include <QDateTime>
#include <QEventLoop>
#include <QMetaObject>
#include <QPointer>
#include <QTimer>

#include <exception>
#include <string>
#include <system_error>
#include <utility>

namespace patchy::ui {
namespace {

QString original_path_from_entry(const recovery::RecoveryEntry& entry) {
  if (entry.original_path.empty()) {
    return QString();
  }
  return to_qstring(std::filesystem::path(std::u8string(entry.original_path.begin(), entry.original_path.end())));
}

// "<session>.recovery-attempt.patchy-tmp": the note that this copy is being opened
// right now. It is written before the open and removed once the copy is adopted, so a
// marker still on disk at the next launch means the launch that wrote it died in the
// middle of opening that very document. Judged a store file by
// recovery::is_store_file_name (its `.patchy-tmp` tail drops to `<session>.recovery`),
// so the instance folders stay removable.
std::filesystem::path attempt_marker_path(const std::filesystem::path& instance_dir, std::int64_t session_id) {
  return instance_dir / std::filesystem::path(std::to_string(session_id) + ".recovery-attempt.patchy-tmp");
}

void write_attempt_marker(const std::filesystem::path& path, std::int64_t session_id) {
  const auto text = QByteArray::number(static_cast<qlonglong>(QCoreApplication::applicationPid())) + ' ' +
                    QByteArray::number(static_cast<qlonglong>(session_id)) + ' ' +
                    QByteArray::number(QDateTime::currentMSecsSinceEpoch()) + '\n';
  QFile marker(to_qstring(path));
  // Best effort: without the marker the copy is merely recovered twice, which is what
  // happened before this existed.
  if (marker.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    (void)marker.write(text);
    marker.close();
  }
}

void remove_attempt_marker(const std::filesystem::path& path) noexcept {
  std::error_code error;
  std::filesystem::remove(path, error);
}

// Moves one copy out of an orphaned instance folder into `<root>/quarantine/`, beside
// the instance folders (same volume, so the rename is cheap and atomic), and returns
// the directory it went to; empty when nothing could be moved. The files are only
// ever moved, never deleted: this is how a document the user wants back survives a
// launch that cannot open it.
std::filesystem::path quarantine_entry(const OrphanedRecoveryFolder& orphan, std::int64_t session_id,
                                       const std::filesystem::path& psb_path,
                                       const std::filesystem::path& sidecar_path) {
  std::error_code error;
  const auto directory = orphan.directory.parent_path() / "quarantine";
  std::filesystem::create_directories(directory, error);
  if (error) {
    return {};
  }
  // The instance folder name is <pid>-<msecs>, always ASCII, so a plain std::string
  // round-trip is exact here (no wstring locale conversion on the way).
  const auto stem = orphan.directory.filename().string() + '-' + std::to_string(session_id);
  const auto target = directory / std::filesystem::path(stem + ".psb");
  if (!QFile::rename(to_qstring(psb_path), to_qstring(target))) {
    return {};
  }
  QFile::rename(to_qstring(sidecar_path), to_qstring(directory / std::filesystem::path(stem + ".recovery")));
  return directory;
}

}  // namespace

DocumentRecoveryCoordinator::DocumentRecoveryCoordinator(RecoveryHost& host, const QString& root, QObject* parent)
    : QObject(parent), host_(host), folder_(std::make_shared<RecoveryInstanceFolder>(root)) {
  timer_ = new QTimer(this);
  timer_->setObjectName(QStringLiteral("documentRecoveryTimer"));
  timer_->setTimerType(Qt::VeryCoarseTimer);
  connect(timer_, &QTimer::timeout, this, [this] {
    if (!host_.recovery_suppressed_for_automation()) {
      write_now(/*wait=*/false);
    }
  });
}

DocumentRecoveryCoordinator::~DocumentRecoveryCoordinator() = default;

void DocumentRecoveryCoordinator::apply_preferences(bool enabled, int interval_minutes) {
  if (!enabled) {
    timer_->stop();
    return;
  }
  int interval_ms = interval_minutes * 60 * 1000;
  // Test hook: a short interval makes the timer observable inside a test's budget.
  if (const auto override_ms = qEnvironmentVariable("PATCHY_RECOVERY_INTERVAL_MS").toInt(); override_ms > 0) {
    interval_ms = override_ms;
  }
  timer_->start(interval_ms);
}

void DocumentRecoveryCoordinator::stop_timer() { timer_->stop(); }

QString DocumentRecoveryCoordinator::directory() const { return folder_->directory_string(); }

std::vector<recovery::RecoveryEntry> DocumentRecoveryCoordinator::list_entries() const {
  if (!folder_->created()) {
    return {};
  }
  return recovery::scan_instance_dir(folder_->directory());
}

std::vector<OrphanedRecoveryFolder> DocumentRecoveryCoordinator::list_orphaned() {
  QStringList roots{RecoveryInstanceFolder::recovery_root()};
  if (qEnvironmentVariableIsEmpty("PATCHY_RECOVERY_DIR")) {
    roots << QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("AutoRecover");
    auto locations = app_settings().value(kPreviousScratchPaths).toStringList();
    locations << app_settings().value(kScratchOrder).toStringList() << app_settings().value(kScratchPath).toString();
    for (const auto& location : locations)
      if (!location.isEmpty() && QDir(location).exists()) roots << scratch_recovery_root(location);
  }
  roots.removeDuplicates();
  std::vector<OrphanedRecoveryFolder> result;
  for (const auto& root : roots) {
    auto found = RecoveryInstanceFolder::scan_orphaned(root);
    result.insert(result.end(), found.begin(), found.end());
  }
  return result;
}

void DocumentRecoveryCoordinator::discard_folder_on_release() {
  timer_->stop();
  folder_->discard_on_release();
}

void DocumentRecoveryCoordinator::discard_folder_for_forced_exit() {
  timer_->stop();
  if (!folder_->created()) {
    return;
  }
  folder_->discard_on_release();
  // The lock file stays open until the process ends (Windows refuses to delete
  // it), so what may survive is a lock-only folder, which the next start sweeps
  // as an empty orphan.
  (void)RecoveryInstanceFolder::remove_folder(folder_->directory());
}

void DocumentRecoveryCoordinator::discard_for_session(std::int64_t session_id) {
  marks_.erase(session_id);
  if (folder_->created()) {
    recovery::remove_entry(folder_->directory(), session_id);
    // Saved or closed: nothing is left to reopen, so the "being opened" note goes.
    remove_attempt_marker(attempt_marker_path(folder_->directory(), session_id));
  }
}

void DocumentRecoveryCoordinator::refresh_sidecar(std::int64_t session_id) {
  if (write_in_flight_) {
    sidecars_after_write_.push_back(session_id);
    return;
  }
  if (!folder_->created() || !marks_.contains(session_id)) {
    return;  // No copy yet; the next write takes the new fields.
  }
  auto entry = host_.session_recovery_entry(session_id);
  if (!entry.has_value()) {
    return;
  }
  const auto directory = folder_->directory();
  // Keep the copy's own timestamp: the document in it did not change.
  for (const auto& existing : recovery::scan_instance_dir(directory)) {
    if (existing.file_stem == std::to_string(session_id)) {
      entry->saved_at_unix_ms = existing.saved_at_unix_ms;
    }
  }
  try {
    recovery::write_sidecar(directory, session_id, *entry);
  } catch (const std::exception& error) {
    host_.report_recovery_write_error(QString::fromUtf8(error.what()));
  }
}

QStringList DocumentRecoveryCoordinator::write_now(bool wait) {
  QStringList written;
  if (write_in_flight_ || host_.recovery_busy()) {
    return written;
  }
  const auto root = folder_->directory().parent_path();
  if (root.filename() == "Patchy-AutoRecover" && qEnvironmentVariableIsEmpty("PATCHY_RECOVERY_DIR") &&
      !scratch_location_available(to_qstring(root.parent_path()))) {
    // The drive disappeared during the session. Start a fresh recovery set locally,
    // including documents already checkpointed on the detached volume.
    const auto local = QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("AutoRecover");
    folder_ = std::make_shared<RecoveryInstanceFolder>(local);
    marks_.clear();
  }
  auto jobs = std::make_shared<std::vector<RecoveryJob>>(host_.collect_recovery_jobs(marks_));
  if (jobs->empty()) {
    return written;
  }
  if (!folder_->ensure_created()) {
    host_.report_recovery_folder_unavailable(folder_->directory_string());
    return written;
  }
  const auto directory = folder_->directory();
  for (const auto& job : *jobs) {
    written.push_back(to_qstring(recovery::document_path(directory, job.mark.session_id)));
  }
  write_in_flight_ = true;
  auto folder = folder_;
  auto* app = QApplication::instance();
  QPointer<DocumentRecoveryCoordinator> self(this);
  run_tracked_background_worker([app, self, folder, jobs] {
    auto marks = std::make_shared<std::vector<RecoveryMark>>();
    auto errors = std::make_shared<QStringList>();
    for (auto& job : *jobs) {
      try {
        job.entry.saved_at_unix_ms = QDateTime::currentMSecsSinceEpoch();
        const auto bytes = psd::DocumentIo::write_layered_rgb8(job.snapshot, psd::WriteOptions{true});
        recovery::write_entry(folder->directory(), job.mark.session_id, bytes, job.entry);
        marks->push_back(job.mark);
      } catch (const std::exception& error) {
        errors->push_back(QString::fromUtf8(error.what()));
      }
    }
    // Release the snapshots here, off the UI thread.
    jobs->clear();
    if (app == nullptr) {
      return;
    }
    QMetaObject::invokeMethod(
        app,
        [self, folder, marks, errors] {
          if (self != nullptr) {
            self->finish_write(*marks, *errors);
          }
        },
        Qt::QueuedConnection);
  });
  if (wait) {
    while (write_in_flight_) {
      QApplication::processEvents(QEventLoop::AllEvents, 15);
    }
  }
  return written;
}

void DocumentRecoveryCoordinator::finish_write(const std::vector<RecoveryMark>& marks, const QStringList& errors) {
  write_in_flight_ = false;
  for (const auto& mark : marks) {
    if (!host_.modified_session_mark(mark.session_id).has_value()) {
      // Closed or saved while the copy was being written: the copy is stale, and a
      // close or save already removed the previous one, so remove this one too.
      recovery::remove_entry(folder_->directory(), mark.session_id);
      marks_.erase(mark.session_id);
      continue;
    }
    marks_[mark.session_id] = mark;
    // A copy of the live state landed, so this launch clearly survived long enough to
    // snapshot the session again: the "we are opening this copy" note has done its job
    // and no longer sets it aside at the next launch.
    if (folder_->created()) {
      remove_attempt_marker(attempt_marker_path(folder_->directory(), mark.session_id));
    }
  }
  if (!errors.isEmpty()) {
    host_.report_recovery_write_error(errors.front());
  }
  for (const auto session_id : std::exchange(sidecars_after_write_, {})) {
    refresh_sidecar(session_id);
  }
}

std::vector<std::int64_t> DocumentRecoveryCoordinator::recover_orphaned_documents() {
  std::vector<std::int64_t> recovered;
  int failed = 0;
  int left_in_place = 0;
  int quarantined = 0;
  QString quarantine_directory;
  for (const auto& orphan : list_orphaned()) {
    bool folder_clean = true;
    for (const auto& entry : orphan.entries) {
      const auto orphan_session_id = std::stoll(entry.file_stem);
      const auto psb_path = recovery::document_path(orphan.directory, orphan_session_id);
      const auto sidecar_path = recovery::sidecar_path(orphan.directory, orphan_session_id);
      const auto attempt_path = attempt_marker_path(orphan.directory, orphan_session_id);
      std::error_code marker_error;
      if (std::filesystem::exists(attempt_path, marker_error)) {
        // The launch that was opening this copy died doing it. Opening it again is
        // exactly what turned one crash into a launch loop ("crashed, so the next
        // start recovered the same document, so it crashed"), so the copy is set aside
        // instead and the launch gets on with the rest.
        const auto moved_to = quarantine_entry(orphan, orphan_session_id, psb_path, sidecar_path);
        if (moved_to.empty()) {
          ++failed;
          folder_clean = false;
        } else {
          ++quarantined;
          quarantine_directory = to_qstring(moved_to);
          remove_attempt_marker(attempt_path);
        }
        continue;
      }
      write_attempt_marker(attempt_path, orphan_session_id);
      std::int64_t session_id = 0;
      if (!host_.open_recovered_document(to_qstring(psb_path), host_.recovered_document_title(entry.title),
                                         original_path_from_entry(entry), &session_id)) {
        // A refused open is a handled failure, not a crash: the copy stays where it is
        // and the next launch may try it again.
        remove_attempt_marker(attempt_path);
        ++failed;
        folder_clean = false;
        continue;
      }
      recovered.push_back(session_id);
      // Move the copy under this instance so a second crash is covered too; the
      // session's current state IS the copy, so the timer need not rewrite it. The
      // orphan's files go only once the copy is in place under this instance: until
      // then, and whenever the move fails, the old copy stays where it is (the open
      // session has no mark, so the timer writes a fresh copy when it is next due).
      bool adopted = false;
      if (const auto mark = host_.modified_session_mark(session_id); mark.has_value() && folder_->ensure_created()) {
        const auto& directory = folder_->directory();
        std::error_code error;
        if (QFile::rename(to_qstring(psb_path), to_qstring(recovery::document_path(directory, session_id)))) {
          adopted = true;
          std::filesystem::rename(sidecar_path, recovery::sidecar_path(directory, session_id), error);
          if (error) {
            // The sidecar's content is in hand: rewrite it rather than leave the moved
            // copy to recover as untitled next time.
            try {
              recovery::write_sidecar(directory, session_id, entry);
            } catch (const std::exception&) {
              // The PSB is what matters; a missing sidecar only costs the title.
            }
          }
          marks_[session_id] = *mark;
          // The copy now lives in this instance's folder, so the "we are opening it"
          // note has to live there too, or a crash in the next minute would find an
          // unmarked copy and recover it again.
          write_attempt_marker(attempt_marker_path(directory, session_id), session_id);
        }
      }
      remove_attempt_marker(attempt_path);
      if (adopted) {
        recovery::remove_entry(orphan.directory, orphan_session_id);
      } else {
        ++left_in_place;
        folder_clean = false;
      }
    }
    if (folder_clean) {
      (void)RecoveryInstanceFolder::remove_folder(orphan.directory);
    }
  }
  host_.report_recovery_result(static_cast<int>(recovered.size()), failed, left_in_place);
  if (quarantined > 0) {
    host_.report_recovery_quarantine(quarantine_directory, quarantined);
  }
  return recovered;
}

int DocumentRecoveryCoordinator::discard_orphaned() {
  int dropped = 0;
  for (const auto& orphan : list_orphaned()) {
    dropped += static_cast<int>(orphan.entries.size());
    (void)RecoveryInstanceFolder::remove_folder(orphan.directory);
  }
  return dropped;
}

}  // namespace patchy::ui

#endif  // Q_OS_WASM
