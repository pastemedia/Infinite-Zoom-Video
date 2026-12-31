#include "core/studio.h"
#include "editor.h"
#include "imagepipe.h"
#include <QApplication>
#include <QDateTime>
#include <QGuiApplication>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>
#include <iostream>

static void printUsage() {
    std::cout << "Omega Infinite Zoom Studio 6.1.0\n\n"
              << "Usage:\n"
              << "  omegazoom [project.ozm|project.json]              Launch interactive editor\n"
              << "  omegazoom <command> [options]                     Run headless CLI\n\n"
              << "Commands:\n"
              << "  validate        --project <path>                  Validate project and assets\n"
              << "  inspect         --project <path>                  Print normalized project JSON\n"
              << "  align           --project <path> [--step N]       Match upright portal crop\n"
              << "  journey         --project <path> --out <f.ozmp>   Build automatic journey\n"
              << "  expand          --project <path> --step N --out <f.ozmp> [--neural|--bridge]\n"
              << "  depth           --project <path> --step N --out <f.ozmp|.png> [--threshold T] [--category C] [--layers N] [--remove] [--map-only]\n"
              << "  template        --project <path> --out <f.ozt>    Export route template\n"
              << "  apply-template  --project <path> --template <f.ozt> --out <f.ozmp>\n"
              << "  recipe          --project <path> --recipe <f.ozfx> --out <f.ozmp>\n"
              << "  render          --project <path> --preset <name> --out <dest> [flags]\n"
              << "  batch           --project <path> --presets <a,b> --out <dir> [--all-routes] [flags]\n"
              << "  package         --project <path> --out <f.ozmp>   Create portable archive\n"
              << "  unpack          --project <f.ozmp> --out <dir>    Extract portable archive\n\n"
              << "Render presets:\n"
              << "  720p-mp4, 1080p-mp4, 2160p-mp4, 720p-webm, 1080p-webm, 2160p-webm,\n"
              << "  prores-422, 8k-prores, alpha-4444, png-sequence, 8k-png\n\n"
              << "Render flags:\n"
              << "  --stream          Pipe video frames directly to FFmpeg stdin (no PNG scratch)\n"
              << "  --jobs <1..8>     Parallel CPU render workers (default: auto up to 4)\n"
              << "  --resume          Resume an interrupted PNG-checkpointed render\n"
              << "  --gpu             Use OpenGL worker for artwork rasterization\n"
              << "  --nvenc|--qsv|--amf|--cpu-encode   Override MP4 H.264 encoder selection\n"
              << "  --route <name>    Render a specific route instead of active route\n"
              << "  --control <file>  Cooperative control file (run, pause, cancel)\n\n"
              << "Exit codes: 0 ok, 2 args/project, 3 asset, 4 preset, 5 cancelled, 6 storage, 7 render\n";
}

int main(int argc, char **argv) {
    if (argc > 1) {
        const QString first = QString::fromLocal8Bit(argv[1]);
        if (first == "--version" || first == "-v") {
            std::cout << "Omega Infinite Zoom Studio 6.1.0\n";
            return 0;
        }
        if (first == "--help" || first == "-h" || first == "help") {
            printUsage();
            return 0;
        }
    }
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "image-worker-gl") {
        QGuiApplication app(argc, argv);
        return oz::serveImages(true);
    }
    if (argc > 1 && QStringList{"image-worker", "render", "align", "batch", "journey", "expand",
                                "depth", "template", "apply-template"}
                        .contains(QString::fromLocal8Bit(argv[1]))) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QGuiApplication app(argc, argv);
        if (app.arguments().at(1) == "image-worker")
            return oz::serveImages();
        return oz::cli(app.arguments());
    }
    if (argc > 1 &&
        QStringList{"validate", "inspect", "recipe", "render", "package", "unpack"}.contains(
            QString::fromLocal8Bit(argv[1]))) {
        QCoreApplication app(argc, argv);
        return oz::cli(app.arguments());
    }
    QApplication app(argc, argv);
    app.setApplicationName("Omega Infinite Zoom Studio");
    app.setStyle("Fusion");
    app.setStyleSheet(R"(
 QWidget{background:#151722;color:#dce4ed;font-size:13px;}
 QSplitter::handle{background:#0b0d15;}
 QSplitter::handle:hover{background:#8677e0;}
 QMenuBar{padding:2px;background:#10121c;}
 QMenuBar::item:selected{background:#493d81;}
 QToolTip{background:#253447;color:#f0f6fc;padding:6px;border:1px solid #47627a;}
 QLineEdit,QTableWidget{background:#121820;padding:5px;border:1px solid #34394c;border-radius:4px;}
 QComboBox QAbstractItemView::item:selected,QMenu::item:selected{background:#493d81;}
 QMenu::item{padding:6px 25px 6px 12px;} QPushButton:focus,QComboBox:focus,QLineEdit:focus,QDoubleSpinBox:focus{border:1px solid #b8aaff;}
 QLabel#heading{color:#b9abff;font-weight:700;font-size:12px;letter-spacing:1px;padding:7px 0;}
 QPushButton,QComboBox,QDoubleSpinBox,QSpinBox{background:#222634;padding:6px;border-radius:6px;border:1px solid #34394c;}
 QPushButton:hover{background:#3c4a59;}QPushButton#accent{background:#7055df;color:#ffffff;font-weight:bold;}
 QListWidget,QScrollArea{border:0;}QListWidget::item{padding:7px;border-radius:5px;}
 QListWidget::item:selected{background:#41386d;color:#ffffff;}
 QScrollBar:vertical{background:#161b23;width:8px;}QScrollBar::handle:vertical{background:#40505e;border-radius:3px;min-height:28px;}
 QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0px;}QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:#151a20;}
 QSlider::groove:horizontal{background:#34424e;height:10px;border-radius:4px;}
 QSlider::sub-page:horizontal{background:#8065f1;}QSlider::handle:horizontal{background:#c5bcff;width:7px;margin:-5px 0;}
 QPushButton#compareDepth:checked{background:#443774;border-color:#ab98fa;color:white;}
 QPushButton#camera{color:#e1d9ff;background:#362e59;border-color:#7565b6;}
 QPushButton#accent:hover,QPushButton#camera:hover{background:#8067ef;}
 QPushButton:pressed{background:#443773;}
 QPushButton:disabled,QComboBox:disabled,QDoubleSpinBox:disabled{color:#858da5;}
 QPushButton:focus,QPushButton#accent:focus,QPushButton#camera:focus,QComboBox:focus,QSpinBox:focus,QDoubleSpinBox:focus{border-color:#ddd5ff;}
 QListWidget::item:hover{background:#292b43;}
 QStatusBar{color:#aab7c9;}
 )");
    oz::Editor editor(app.arguments().value(1));
    editor.show();
    QSettings health("Omega", "Studio");
    const bool session = app.arguments().size() <= 2 && QGuiApplication::platformName() != "offscreen";
    if (session) {
        if (health.value("activeSession", false).toBool() && app.arguments().size() == 1 &&
            QSettings(QSettings::IniFormat, QSettings::UserScope, "Omega", "InfiniteZoom")
                .contains("lastSnapshot")) {
            QTimer::singleShot(0, &editor, [&editor] {
                if (QMessageBox::question(&editor, "Recovery",
                                          "Open the most recent autosave as a recovered copy?") ==
                    QMessageBox::Yes)
                    editor.versions(true);
            });
        } else if (health.value("activeSession", false).toBool())
            editor.statusBar()->showMessage("An earlier session did not close normally. Open your "
                                            "project to check autosave recovery.",
                                            12000);
        health.setValue("activeSession", true);
        health.setValue("lastLaunch", QDateTime::currentDateTimeUtc());
        health.sync();
    }
    oz::scheduleSmokeTests(app, editor);
    int result = app.exec();
    if (session) {
        health.setValue("activeSession", false);
        health.setValue("lastExit", result);
    }
    return result;
}
