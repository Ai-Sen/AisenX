#include "RecordOverlayWidget.h"
#include <QVBoxLayout>
#include <QGuiApplication>
#include <QScreen>
#include <QMouseEvent>

RecordOverlayWidget::RecordOverlayWidget(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint | Qt::Tool);
    setFixedSize(200, 70);
    setWindowOpacity(230.0 / 255.0);
    setStyleSheet("background: #1E1E1E;");
    setCursor(Qt::SizeAllCursor); // 拖拽光标

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(4);

    auto *title = new QLabel(QString::fromUtf8("动作录制中"));
    title->setStyleSheet("font-size: 16px; font-weight: bold; color: #FF6464; background: transparent;");
    layout->addWidget(title);

    auto *hint = new QLabel(QString::fromUtf8("按 F12 结束录制"));
    hint->setStyleSheet("font-size: 16px; color: #C8C8C8; background: transparent;");
    layout->addWidget(hint);
}

void RecordOverlayWidget::updatePosition(int x, int y)
{
    if (x >= 0 && y >= 0) {
        move(x, y);
    } else {
        // Default: top-right of primary screen
        QScreen *screen = QGuiApplication::primaryScreen();
        if (screen) {
            QRect sg = screen->geometry();
            move(sg.right() - 210, sg.top() + 10);
        }
    }
}

void RecordOverlayWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragPos = event->globalPosition().toPoint() - frameGeometry().topLeft();
        event->accept();
    }
}

void RecordOverlayWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragPos);
        event->accept();
    }
}

void RecordOverlayWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        // 保存位置到配置
        emit positionChanged(pos().x(), pos().y());
        event->accept();
    }
}
