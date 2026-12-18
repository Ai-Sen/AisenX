#include "MapCanvas.h"
#include <QPainter>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QWheelEvent>
#include <cmath>

MapCanvas::MapCanvas(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(200, 200);
    setMouseTracking(true);
    setStyleSheet("background: #E8E8ED;");
    setFocusPolicy(Qt::StrongFocus);
}

void MapCanvas::setMapImage(const QPixmap &pixmap)
{
    m_mapPixmap = pixmap;
    fitMapToWidget();
    update();
}

void MapCanvas::setMapImage(const QString &imagePath)
{
    QPixmap pm(imagePath);
    if (!pm.isNull()) setMapImage(pm);
}

void MapCanvas::setCurrentPosition(float x, float y)
{
    m_currentPos = QPointF(x, y);
    m_hasPosition = true;
    update();
}

void MapCanvas::clearPosition()
{
    m_hasPosition = false;
    update();
}

void MapCanvas::setWaypoints(const std::vector<Waypoint> &points)
{
    m_waypoints = points;
    update();
}

void MapCanvas::setHighlightIndex(int idx)
{
    m_highlightIdx = idx;
    update();
}

QPointF MapCanvas::mapToCanvas(float mapX, float mapY) const
{
    return QPointF(mapX * m_scale + m_offset.x(),
                   mapY * m_scale + m_offset.y());
}

QPointF MapCanvas::canvasToMap(const QPointF &canvasPos) const
{
    return QPointF((canvasPos.x() - m_offset.x()) / m_scale,
                   (canvasPos.y() - m_offset.y()) / m_scale);
}

void MapCanvas::fitMapToWidget()
{
    if (m_mapPixmap.isNull()) return;
    float sx = (float)width() / m_mapPixmap.width();
    float sy = (float)height() / m_mapPixmap.height();
    m_scale = std::min(sx, sy);
    float drawW = m_mapPixmap.width() * m_scale;
    float drawH = m_mapPixmap.height() * m_scale;
    m_offset = QPointF((width() - drawW) / 2.0f, (height() - drawH) / 2.0f);
}

void MapCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor("#E8E8ED"));

    if (m_mapPixmap.isNull()) {
        p.setPen(QColor("#8C8C99"));
        p.setFont(QFont("Microsoft YaHei UI", 14));
        p.drawText(rect(), Qt::AlignCenter, QString::fromUtf8("等待加载地图..."));
        return;
    }

    QRectF dest(m_offset.x(), m_offset.y(),
                m_mapPixmap.width() * m_scale,
                m_mapPixmap.height() * m_scale);
    p.drawPixmap(dest, m_mapPixmap, m_mapPixmap.rect());

    if (m_waypoints.size() >= 2) {
        QPen routePen(QColor(77, 115, 242, 120), 2, Qt::DashLine);
        p.setPen(routePen);
        for (size_t i = 0; i + 1 < m_waypoints.size(); i++) {
            QPointF a = mapToCanvas(m_waypoints[i].x, m_waypoints[i].y);
            QPointF b = mapToCanvas(m_waypoints[i+1].x, m_waypoints[i+1].y);
            p.drawLine(a, b);
        }
    }

    for (size_t i = 0; i < m_waypoints.size(); i++) {
        QPointF pt = mapToCanvas(m_waypoints[i].x, m_waypoints[i].y);
        bool highlight = ((int)i == m_highlightIdx);
        QColor dotColor = highlight ? QColor("#E05252") : QColor("#4D73F2");
        float radius = highlight ? 7.0f : 5.0f;
        p.setPen(QPen(Qt::white, 2));
        p.setBrush(dotColor);
        p.drawEllipse(pt, radius, radius);
        p.setPen(Qt::white);
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.drawText(QRectF(pt.x() - 8, pt.y() - 6, 16, 12), Qt::AlignCenter,
                   QString::number(i + 1));
    }

    if (m_hasPosition) {
        QPointF pos = mapToCanvas(m_currentPos.x(), m_currentPos.y());
        QRadialGradient glow(pos, 16);
        glow.setColorAt(0, QColor(230, 82, 82, 100));
        glow.setColorAt(1, QColor(230, 82, 82, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(pos, 16, 16);
        p.setPen(QPen(Qt::white, 2));
        p.setBrush(QColor("#E05252"));
        p.drawEllipse(pos, 6, 6);
    }
}

void MapCanvas::mousePressEvent(QMouseEvent *event)
{
    if (m_mapPixmap.isNull()) return;
    if (event->button() == Qt::RightButton) {
        m_rightDragging = true;
        m_dragStart = event->position();
        m_dragOffsetStart = m_offset;
        setCursor(Qt::ClosedHandCursor);
    }
}

void MapCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (m_rightDragging) {
        QPointF delta = event->position() - m_dragStart;
        m_offset = m_dragOffsetStart + delta;
        update();
    }
}

void MapCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        m_rightDragging = false;
        setCursor(Qt::ArrowCursor);
        return;
    }
    if (event->button() == Qt::LeftButton && !m_mapPixmap.isNull()) {
        QPointF mapPos = canvasToMap(event->position());
        if (mapPos.x() >= 0 && mapPos.x() < m_mapPixmap.width() &&
            mapPos.y() >= 0 && mapPos.y() < m_mapPixmap.height()) {
            emit mapClicked(mapPos.x(), mapPos.y());
        }
    }
}

void MapCanvas::wheelEvent(QWheelEvent *event)
{
    if (m_mapPixmap.isNull()) return;
    float factor = (event->angleDelta().y() > 0) ? 1.15f : 1.0f / 1.15f;
    QPointF mousePos = event->position();
    QPointF mapBefore = canvasToMap(mousePos);
    m_scale *= factor;
    m_scale = std::max(0.05f, std::min(20.0f, m_scale));
    m_offset = QPointF(mousePos.x() - mapBefore.x() * m_scale,
                       mousePos.y() - mapBefore.y() * m_scale);
    update();
}

void MapCanvas::resizeEvent(QResizeEvent *)
{
    // 保持用户缩放状态
}
