#pragma once
#include <QWidget>
#include <QLabel>
#include <QPoint>

// Small dark overlay showing "录制中... 按F10停止"
// Supports dragging to reposition
class RecordOverlayWidget : public QWidget
{
    Q_OBJECT
public:
    explicit RecordOverlayWidget(QWidget *parent = nullptr);
    void updatePosition(int x, int y);

signals:
    void positionChanged(int x, int y);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    bool m_dragging = false;
    QPoint m_dragPos;
};
