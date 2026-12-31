#pragma once
#include "core/studio.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QResizeEvent>
#include <QWidget>
#include <QtOpenGLWidgets/QOpenGLWidget>
#include <functional>

namespace oz {

class GLPreview final : public QOpenGLWidget {
  public:
    explicit GLPreview(QWidget *owner);
    std::function<void(QPainter &)> draw;
    void paintGL() override;
};

class Canvas : public QWidget {
  public:
    QImage image;
    bool noMatch = false;
    int layer = -1;
    QSize media;
    VideoStyle appearance;
    VideoKey pose{}, startPose{};
    QPointF press;
    bool dragging = false, scaling = false;
    std::function<void(int, VideoKey)> place;
    QList<Caption> captions;
    int captionFrame = 0, captionRate = 30;
    QSize aspect{16, 9};
    Step portal, original;
    bool editing = false, resizeMode = false;
    QPointF origin;
    int vertex = -1;
    bool safe = false;
    std::function<void(Step)> commit;
    GLPreview *surface = nullptr;

    QRectF videoBox() const;
    void deselect();
    QPointF vertexPoint(int j) const;
    QPointF normalized(QPointF pt) const;
    QRectF area() const;
    QTransform projection() const;
    QRectF box() const;
    bool accelerate(bool enable);
    void redraw();
    void draw(QPainter &p);

  protected:
    void keyPressEvent(QKeyEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
};

QPolygonF shapeMask(const QString &choice, const QPolygonF &mask);

} // namespace oz
