#pragma once
#include <QWidget>
#include <QPixmap>
#include <QPointF>
#include <vector>

// ============================================================
// 地图画布控件 — 显示地图 + 位置标记 + 路线
// 交互: 滚轮缩放, 左键标点, 右键拖动
// ============================================================

class MapCanvas : public QWidget {
    Q_OBJECT
public:
    explicit MapCanvas(QWidget *parent = nullptr);

    void setMapImage(const QPixmap &pixmap);
    void setMapImage(const QString &imagePath);

    void setCurrentPosition(float x, float y);
    void clearPosition();

    struct Waypoint {
        float x, y;
        QString name;
    };
    void setWaypoints(const std::vector<Waypoint> &points);
    void setHighlightIndex(int idx);

    bool hasMap() const { return !m_mapPixmap.isNull(); }

signals:
    void mapClicked(float mapX, float mapY);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QPointF mapToCanvas(float mapX, float mapY) const;
    QPointF canvasToMap(const QPointF &canvasPos) const;
    void fitMapToWidget();

    QPixmap m_mapPixmap;
    QPointF m_currentPos;
    bool m_hasPosition = false;

    std::vector<Waypoint> m_waypoints;
    int m_highlightIdx = -1;

    // 缩放和平移
    float m_scale = 1.0f;
    QPointF m_offset;

    // 右键拖动状态
    bool m_rightDragging = false;
    QPointF m_dragStart;
    QPointF m_dragOffsetStart;
};
