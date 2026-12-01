#include "ui/canvas_widget.hpp"
#include <QKeySequenceEdit>
#include <QMouseEvent>
#include <QLineEdit>
#include <QComboBox>
#include <QToolButton>
#include <QMenuBar>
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
      QTimer::singleShot(0, [&] {
        auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d, "options dialog");
        d->findChild<QLineEdit*>()->setText("Workflow");
        d->findChild<QKeySequenceEdit*>()->setKeySequence(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F12));
        d->findChild<QComboBox*>("actionColor")->setCurrentIndex(3);
        d->accept();
      });
      dock->findChild<QPushButton*>("actionOptionsButton")->click();
      require(w.recorded_actions_.value("Workflow").toList() == steps, "rename preserves steps");
      auto* columns = w.findChild<QToolButton*>("studioPaletteColumns");
      columns->click();
      require(w.tool_palette_customization_.two_columns, "two column toolbar");
      auto* inspector = w.findChild<QComboBox*>("studioInspectorStyle");
      inspector->setCurrentIndex(1);
    }
    MainWindow w;
    w.show();
    makeDoc(w, 100, "Second");
    auto *dock = w.findChild<QDockWidget *>("customActionsDock");
    w.action_tree_->setCurrentItem(w.action_tree_->topLevelItem(0));
    require(w.tool_palette_customization_.two_columns, "persisted toolbar");
    require(w.findChild<QComboBox*>("studioInspectorStyle")->currentIndex()==1, "persisted inspector style");
    auto* item = w.action_tree_->currentItem();
    require(item && item->text(0)=="Workflow" && !item->icon(0).isNull(), "persisted name and color");
    const auto* cmd = w.hotkey_registry_.find_command("recorded.Workflow");
    require(cmd && cmd->action && cmd->action->shortcut()==QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F12), "persisted shortcut");
    cmd->action->trigger();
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
    auto* menu = w.menuBar()->findChild<QMenu*>("windowMenu");
    require(menu && menu->actions().contains(w.paragraph_dock_->toggleViewAction()) && menu->actions().contains(w.character_dock_->toggleViewAction()), "Window panel actions");
    auto* toolsFold = w.findChild<QToolButton*>("studioFoldTools");
    auto* propertiesFold = w.findChild<QToolButton*>("studioFoldProperties");
    toolsFold->click();
    require(dock->isHidden() && w.character_dock_->isHidden() && w.paragraph_dock_->isHidden(), "outer column collapsed");
    propertiesFold->click();
    QApplication::processEvents();
    require(w.findChild<QWidget*>("panelColumn")->width()<=30, "inner column collapsed");
    toolsFold->click();
    require(!dock->isHidden() && propertiesFold->isChecked(), "independent columns");
    propertiesFold->click();
    makeDoc(w,160,"Brush");
    const auto* brush = w.hotkey_registry_.find_command("tools.selection_brush");
    require(brush && brush->action, "selection brush in palette");
    brush->action->trigger();
    auto* canvas = w.canvas_;
    canvas->set_quick_select_size(9);
    QApplication::processEvents();
    auto mouse = [&](QEvent::Type type, QPoint docPoint,Qt::MouseButton button, Qt::MouseButtons buttons){
      auto point=canvas->widget_position_for_document_point(docPoint);
      QMouseEvent e(type, point,canvas->mapToGlobal(point),button,buttons,Qt::NoModifier);
      QApplication::sendEvent(canvas,&e);
      QApplication::processEvents();
    };
    mouse(QEvent::MouseButtonPress,{20,30},Qt::LeftButton,Qt::LeftButton);
    mouse(QEvent::MouseMove,{70,30},Qt::NoButton,Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease,{70,30},Qt::LeftButton,Qt::NoButton);
    auto region=canvas->selected_document_region();
    require(region.contains({42,30}) && !region.contains({42,45}), "painted footprint");
    canvas->set_selection_mode(CanvasWidget::SelectionMode::Subtract);
    mouse(QEvent::MouseButtonPress,{42,30},Qt::LeftButton,Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease,{42,30},Qt::LeftButton,Qt::NoButton);
    require(!canvas->selected_document_region().contains({42,30}) && canvas->selected_document_region().contains({24,30}), "subtract dab");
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
