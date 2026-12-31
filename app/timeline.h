#pragma once
#include "core/studio.h"
#include "narration.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QListWidget>
#include <QMimeData>
#include <QMouseEvent>
#include <QWidget>
#include <functional>
#include <memory>

namespace oz {

class Ribbon : public QWidget {
  public:
    QList<double> ends;
    QStringList labels;
    QList<int> sceneRows;
    QListWidget *scenes = nullptr;
    std::function<void(int)> seek;
    double pos = 0;
    QList<VideoLayer> clips;
    std::function<void(int, int)> transition;
    std::function<void(int, int, int)> retimeKey;
    std::function<void(int, int)> selectLayer;
    int movingKey = -1;
    QList<QImage> posters;
    bool videoDrag = false;
    int videoTop = 53, laneHeight = 20;
    std::function<void(int, int, int, int)> moveClip;
    std::function<void(int)> editClip;
    std::function<void(QString, int)> addClip;
    int fps = 30;
    QList<double> markers;
    QList<QPair<double, double>> titles;
    int total = 1, drag = -1, handle = 0, anchor = 0;
    QPair<double, double> original;
    std::function<void(int, int, int)> retime;
    std::shared_ptr<const Narration> narration;

    Ribbon();
    int lane(double y) const;
    static QString dropped(const QMimeData *data);

  protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void paintEvent(QPaintEvent *) override;
};

} // namespace oz
