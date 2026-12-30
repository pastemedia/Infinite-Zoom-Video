#pragma once
#include <QGraphicsItem>
#include <QGraphicsView>
#include <QMouseEvent>
namespace oz {
class JunctionView final : public QGraphicsView {
  public:
    using QGraphicsView::QGraphicsView;
    QGraphicsItem *origin = nullptr;
    QGraphicsLineItem *edge = nullptr;
    std::function<void(QString, int, QString, int)> join;
    QGraphicsItem *node(QPoint p) {
        for (auto item : items(p)) {
            while (item->parentItem())
                item = item->parentItem();
            if (item->data(1).isValid())
                return item;
        }
        return nullptr;
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && (origin = node(e->pos()))) {
            scene()->clearSelection();
            origin->setSelected(true);
            edge = scene()->addLine(QLineF(origin->sceneBoundingRect().center(), mapToScene(e->pos())),
                                    QPen(QColor("#ffd28c"), 2));
            edge->setZValue(3);
            return;
        }
        QGraphicsView::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!edge) {
            QGraphicsView::mouseMoveEvent(e);
            return;
        }
        edge->setLine(QLineF(edge->line().p1(), mapToScene(e->pos())));
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (!edge) {
            QGraphicsView::mouseReleaseEvent(e);
            return;
        }
        delete edge;
        edge = nullptr;
        auto next = node(e->pos());
        auto start = origin;
        origin = nullptr;
        if (next && start != next && join)
            join(start->data(0).toString(), start->data(1).toInt(), next->data(0).toString(),
                 next->data(1).toInt());
    }
};
} // namespace oz
