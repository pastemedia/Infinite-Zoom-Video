#pragma once
#include "canvas.h"
#include "core/studio.h"
#include "framecache.h"
#include "narration.h"
#include "timeline.h"
#include "visuals.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QStatusBar>
#include <QThreadPool>
#include <functional>

namespace oz {

class Editor : public QMainWindow {
    struct ExportTask {
        Project state;
        QStringList args;
    };

    Ribbon *ribbon = new Ribbon;
    QScrollArea *trackView = new QScrollArea;
    QComboBox *magnify = new QComboBox;
    int trackHeight = 0;
    Project project;
    QList<Project> undo, redo;
    QString path;
    bool dirty = false, syncing = false, edit = true, needsFrame = false;
    QListWidget *list = new QListWidget;
    QLineEdit *search = new QLineEdit;
    QPushButton *removeScene = nullptr;
    Canvas *canvas = new Canvas;
    Welcome *welcome = new Welcome;
    QSlider *timeline = new QSlider(Qt::Horizontal);
    QLabel *clock = new QLabel, *title = new QLabel, *routeInfo = new QLabel;
    QComboBox *mode = new QComboBox, *route = new QComboBox, *transition = new QComboBox,
              *quality = new QComboBox, *rate = new QComboBox, *format = new QComboBox;
    QMap<QString, QDoubleSpinBox *> fields;
    QPushButton *play = nullptr, *exportButton = nullptr;
    QThreadPool assets;
    QCache<QString, QImage> icons{128};
    QSet<QString> pending;
    QHash<QString, QSize> dimensions;
    int adaptiveSide = 960, shown = 0, lastShown = -1, dropped = 0;
    QLabel *qualityInfo = new QLabel;
    QPushButton *pauseButton = nullptr;
    bool paused = false;
    QString controlPath;
    QLabel *tracks = new QLabel;
    int generation = 0;
    QTimer tick, autosave;
    QElapsedTimer elapsed;
    Monitor monitor;
    bool testOutput = false;
    QThreadPool audioPool;
    QByteArray audioKey;
    QCheckBox *mute = new QCheckBox("Mute preview");
    QSlider *volume = new QSlider(Qt::Horizontal);
    QLabel *peakLabel = new QLabel;
    qint64 lastAudio = -1, lastTick = 0;
    int base = 0;
    QThreadPool previewPool;
    bool rendering = false;
    quint64 version = 0, epoch = 0, cacheReads = 0;
    int hits = 0;
    FrameCache frames;
    QProcess worker;
    bool glFailed = false, autoGpu = true;
    QAction *accelerated = nullptr;
    QAction *gpuExport = nullptr;
    QAction *streamExport = nullptr;
    QProgressBar *exportBar = new QProgressBar;
    QComboBox *blur = new QComboBox;
    QTemporaryDir snapshot;
    QByteArray progress;
    int selectedFrame = -1;
    QCache<QString, QImage> posterCache{24};
    QSet<QString> loading;
    QStringList posterIds;
    QSettings recent{QSettings::IniFormat, QSettings::UserScope, "Omega", "InfiniteZoom"};
    QString batchLabel;
    QList<ExportTask> renderQueue;
    QString encoder;
    QString batchFolder;

    QList<Step> &steps() { return project.steps(); }
    int row() const { return list->currentRow(); }
    Scene &scene() { return project.scenes[steps()[row()].scene]; }
    void note(QString s) { statusBar()->showMessage(s); }

    void fitTracks();
    void prepareAudio();
    void startAudio();
    void invalidateFrames();
    void guard(std::function<void()> f);
    void stop();
    void request();
    void change(std::function<void()> f, bool rebuild = false, int select = -1);
    void history(bool back);
    void videoPosters();
    void selectVideo(int i, int j);
    void thumbs();
    void addFiles(QStringList files);
    void filterScenes();
    void refresh(int index = 0);
    void sync();
    QSize previewSize() const;
    void present(const QImage &image, int frame, bool cached);
    void preview();
    bool discard();
    void remember(QString file);
    bool gallery(QString shot = {}, bool demos = false);
    void load(QString f, bool demo = false);
    void save(bool as = false);
    void backup();
    void alignPortal(QString testShot = {}, bool perspective = false);
    void endlessCamera();
    void quickLoop();
    void layerTree();
    void optimizeLoop();
    void studio();
    void photoDepth(bool place = false, QString operation = {}, int category = 0);
    void checkLoop();
    void inspectMove();
    void seek(int frame);
    void review();
    void graph();
    void generate(bool expand, QString shot = {}, bool neural = false);
    void startExport(QStringList command, const Project *state = nullptr);
    void batchExport();
    void exportJob(bool enqueue = false);
    void commandPalette();
    void closeEvent(QCloseEvent *e) override;

  public:
    explicit Editor(QString file);
    ~Editor() override;

    void versions(bool last = false);

    // Offscreen/GUI smoke test entry points (implemented in app/smoke.cpp).
    bool alignmentSmoke(QString file, bool perspective = false);
    bool flightSmoke(QString shot);
    bool opticsSmoke(QString shot);
    bool studioSmoke(const QString &shot);
    bool cameraSmoke(const QString &shot);
    bool searchSmoke();
    bool demoSmoke(QString shot);
    bool gallerySmoke(const QString &shot);
    bool layersSmoke(QString shot);
    bool motionSmoke(QString shot);
    bool generationSmoke(QString shot);
    bool previewSmoke(bool gpu, const QString &shot);
    bool smoke();
};

void scheduleSmokeTests(QApplication &app, Editor &editor);

} // namespace oz
