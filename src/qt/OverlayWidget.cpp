#include "OverlayWidget.h"

#include <QPainter>
#include <QKeyEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QApplication>

OverlayWidget::OverlayWidget(Mode mode, QWidget *parent)
    : QWidget(parent), m_mode(mode)
{
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint | Qt::Tool | Qt::SplashScreen);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setCursor(Qt::CrossCursor);

    // Fullscreen
    QScreen *screen = QGuiApplication::primaryScreen();
    if (screen) setGeometry(screen->geometry());

    setMouseTracking(true);

    // 延迟显示覆盖层
    QTimer::singleShot(100, this, [this]() {
        showFullScreen();
        raise();
        activateWindow();
        setFocus();
    });
}

void OverlayWidget::finish(bool confirm)
{
    m_confirmed = confirm;
    if (confirm) {
        if (m_mode == RegionCapture) {
            m_region = QRect(m_startPoint, m_endPoint).normalized();
        } else {
            m_pickPoint = m_currentMouse;
        }
    }
    close();

    // 恢复主窗口到前台
    QTimer::singleShot(100, this, [this, confirm]() {
        QWidget *mainWindow = QApplication::activeWindow();
        if (mainWindow) {
            mainWindow->showNormal();
            mainWindow->raise();
            mainWindow->activateWindow();
        }
        emit finished(confirm);
    });
}

void OverlayWidget::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        finish(false);
    } else if (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return) {
        if (m_mode == PointPick || !m_startPoint.isNull()) {
            finish(true);
        }
    }
}

void OverlayWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        if (m_mode == PointPick) {
            m_pickPoint = event->pos();
            finish(true);
            return;
        }

        // Check confirm/cancel buttons
        if (!m_startPoint.isNull() && m_confirmBtnRect.contains(event->pos())) {
            finish(true);
            return;
        }
        if (!m_startPoint.isNull() && m_cancelBtnRect.contains(event->pos())) {
            finish(false);
            return;
        }

        // Start region drag
        m_startPoint = event->pos();
        m_endPoint = m_startPoint;
        m_dragging = true;
    }
}

void OverlayWidget::mouseMoveEvent(QMouseEvent *event)
{
    m_currentMouse = event->pos();
    if (m_dragging) {
        m_endPoint = event->pos();
    }
    update();
}

void OverlayWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        m_endPoint = event->pos();

        // If too small, treat as point pick
        QRect r = QRect(m_startPoint, m_endPoint).normalized();
        if (r.width() < 4 && r.height() < 4) {
            m_startPoint = QPoint();
            update();
        }
    }
}

void OverlayWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // Semi-transparent overlay
    p.fillRect(rect(), QColor(0, 0, 0, 128));

    if (m_mode == RegionCapture && !m_startPoint.isNull()) {
        QRect sel = QRect(m_startPoint, m_endPoint).normalized();

        // Clear selected region (transparent)
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.fillRect(sel, Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);

        // Selection border
        p.setPen(QPen(QColor(77, 115, 242), 2));
        p.drawRect(sel);

        // Crosshairs
        p.setPen(QPen(QColor(255, 255, 255, 150), 1, Qt::DashLine));
        p.drawLine(0, m_currentMouse.y(), width(), m_currentMouse.y());
        p.drawLine(m_currentMouse.x(), 0, m_currentMouse.x(), height());

        // Coordinate display
        QString coordText = QString("(%1, %2) %3×%4")
            .arg(sel.x()).arg(sel.y()).arg(sel.width()).arg(sel.height());
        p.setPen(QColor(255, 255, 255));
        p.setFont(QFont("Microsoft YaHei", 12));
        p.drawText(sel.x(), sel.y() - 8, coordText);

        // Confirm/cancel buttons (bottom-right of selection)
        int btnW = 60, btnH = 28;
        int btnY = sel.bottom() + 8;
        int btnX = sel.right() - btnW * 2 - 10;

        // Confirm button
        m_confirmBtnRect = QRect(btnX, btnY, btnW, btnH);
        p.setBrush(QColor(40, 179, 102, 220));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(m_confirmBtnRect, 4, 4);
        p.setPen(Qt::white);
        p.drawText(m_confirmBtnRect, Qt::AlignCenter, QString::fromUtf8("确认"));

        // Cancel button
        m_cancelBtnRect = QRect(btnX + btnW + 10, btnY, btnW, btnH);
        p.setBrush(QColor(204, 51, 51, 220));
        p.drawRoundedRect(m_cancelBtnRect, 4, 4);
        p.setPen(Qt::white);
        p.drawText(m_cancelBtnRect, Qt::AlignCenter, QString::fromUtf8("取消"));

    } else if (m_mode == PointPick) {
        // Crosshair at mouse position
        p.setPen(QPen(QColor(255, 255, 255, 200), 1));
        p.drawLine(0, m_currentMouse.y(), width(), m_currentMouse.y());
        p.drawLine(m_currentMouse.x(), 0, m_currentMouse.x(), height());

        // Coordinate label
        QString coordText = QString("(%1, %2)").arg(m_currentMouse.x()).arg(m_currentMouse.y());
        p.setPen(QColor(255, 255, 255));
        p.setFont(QFont("Microsoft YaHei", 14));
        p.drawText(m_currentMouse.x() + 12, m_currentMouse.y() - 12, coordText);

        // Hint
        p.setFont(QFont("Microsoft YaHei", 12));
        p.drawText(rect(), Qt::AlignHCenter | Qt::AlignBottom,
                   QString::fromUtf8("点击选择坐标，ESC取消"));
    } else {
        // No selection yet - show hint
        p.setPen(QColor(255, 255, 255, 180));
        p.setFont(QFont("Microsoft YaHei", 14));
        p.drawText(rect(), Qt::AlignCenter,
                   QString::fromUtf8("拖拽鼠标选择区域，ESC取消"));

        // Crosshair at mouse position
        p.setPen(QPen(QColor(255, 255, 255, 100), 1, Qt::DashLine));
        p.drawLine(0, m_currentMouse.y(), width(), m_currentMouse.y());
        p.drawLine(m_currentMouse.x(), 0, m_currentMouse.x(), height());
    }
}
