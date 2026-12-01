#include "ui/app_settings.hpp"
#include "ui/localization.hpp"
#include "ui/main_window.hpp"
#include "ui/new_layer_dialog.hpp"
#include <QApplication>
#include <QDockWidget>
#include <QFileInfo>
#include <QInputDialog>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <iostream>

namespace patchy::ui {
static void require(bool ok, const char *why) {
  if (!ok)
    throw std::runtime_error(why);
}
class StudioActionTest {
public:
  static void run(QString dir) {
    auto makeDoc = [](MainWindow &w, int width, const char *name) {
      Document d(width, 80, PixelFormat::rgba8());
      d.add_pixel_layer("Base", PixelBuffer(width, 80, PixelFormat::rgba8()));
      w.add_document_session(std::move(d), name);
    };
    {
      MainWindow w;
      w.show();
      makeDoc(w, 160, "First");
      auto *dock = w.findChild<QDockWidget *>("customActionsDock");
      require(dock, "action dock");

      QTimer::singleShot(0, [&] {
        auto *d =
            qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        if (d) {
          d->setTextValue("QA");
          d->accept();
        }
      });
      dock->findChild<QPushButton *>("actionRecordButton")->click();
      require(w.recording_name_ == "QA", "record button");
      NewLayerSettings n;
      n.name = "Test";
      w.add_layer(&n);
      w.add_text_at({16, 20});
      auto *editor = w.findChild<QTextEdit *>("inlineTextEditor");
      require(editor, "text editor");
      editor->insertPlainText("Sample");
      w.commit_active_text_editor();
      const auto &source = w.document().layers();
      w.create_layer_folder_from_layers(
          {source.back().id(), source.at(1).id()});
      auto *group = w.document().find_layer(*w.document().active_layer_id());
      require(group, "group");
      group->layer_style().color_overlays.push_back(
          {true, BlendMode::Normal, {255, 0, 0}, 1});
      w.record_layer_template("style", *group);
      VectorFill fill;
      fill.kind = VectorFillKind::Solid;
      fill.color = {255, 0, 0};
      w.create_fill_layer(fill, "Red", "Fill");
      require(
          w.save_document_to_path(dir + "/First.psd", {}, {false, true, false}),
          "first PSD");
      ImageSaveOptions o;
      o.png_palette = true;
      o.palette_colors = 32;
      w.record_file_step(dir + "/First.png", o, true);
      dock->findChild<QPushButton *>("actionStopButton")->click();
      require(w.recording_name_.isEmpty(), "stop");
      auto steps = w.recorded_actions_.value("QA").toList();
      for (auto step : steps)
        std::cout << step.toMap().value("kind").toString().toStdString() << " ";
      std::cout << std::endl;
      require(steps.size() == 7, "recorded step count");
    }
    MainWindow w;
    w.show();
    makeDoc(w, 100, "Second");
    auto *dock = w.findChild<QDockWidget *>("customActionsDock");
    w.action_tree_->setCurrentItem(w.action_tree_->topLevelItem(0));
    dock->findChild<QPushButton *>("actionPlayButton")->click();
    const auto &doc = std::as_const(w).document();
    bool text = false, group = false, solid = false;
    for (auto &l : doc.layers()) {
      solid |= l.vector_shape() != nullptr;
      if (l.kind() == LayerKind::Group && !l.children().empty()) {
        group = !l.layer_style().color_overlays.empty();
        text = l.children().size() == 2 &&
               std::any_of(
                   l.children().begin(), l.children().end(),
                   [](const Layer &child) { return layer_is_text(child); });
      }
    }
    require(text && group && solid, "editable text + group style + solid fill");
    require(QFileInfo::exists(dir + "/Second.psd"), "second PSD");
    require(QImage(dir + "/Second.png").width() == 100, "second PNG");
    require(w.character_dock_ && !w.character_dock_->isFloating(),
            "character dock");
    std::cout << "PASS record, persist, restart, replay on second document, "
                 "PSD/PNG, character dock"
              << std::endl;
  }
};
} // namespace patchy::ui
int main(int argc, char **argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  patchy::ui::set_app_settings_root(tmp.path());
  patchy::ui::LocalizationManager::instance().set_language("en", false);
  try {
    patchy::ui::StudioActionTest::run(tmp.path());
  } catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
  }
}
