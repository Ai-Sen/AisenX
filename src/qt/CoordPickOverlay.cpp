#include "CoordPickOverlay.h"

#include <QPainter>
#include <QMouseEvent>
#include <QScreen>
#include <QGuiApplication>
#include <QCursor>
#include <QTimer>
#include <QApplication>
#include <QPushButton>
#include <QFont>

CoordPickOverlay::CoordPickOverlay(QWidget *parent)
    : QWidget(parent)
{
    // Full-screen topmost overlay
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    m_cursorPos = QCursor::pos();

    // 确认按钮（初始隐藏）
    m_confirmBtn = new QPushButton(QString::fromUtf8("确认"), this);
    m_confirmBtn->setFixedSize(80, 32);
    m_confirmBtn->setStyleSheet(
        "QPushButton { background: #28B366; color: white; border: none; "
        "border-radius: 5px; font-size: 14px; font-weight: 600; }"
        "QPushButton:hover { background: #33C473; }"
    );
    m_confirmBtn->hide();
    connect(m_confirmBtn, &QPushButton::clicked, this, &CoordPickOverlay::confirmPick);

    // 取消按钮（初始隐藏）
    m_cancelBtn = new QPushButton(QString::fromUtf8("取消"), this);
    m_cancelBtn->setFixedSize(80, 32);
    m_cancelBtn->setStyleSheet(
        "QPushButton { background: #E64040; color: white; border: none; "
        "border-radius: 5px; font-size: 14px; font-weight: 600; }"
        "QPushButton:hover { background: #F05050; }"
    );
    m_cancelBtn->hide();
    connect(m_cancelBtn, &QPushButton::clicked, this, &CoordPickOverlay::cancelPick);
}

void CoordPickOverlay::startPick()
{
    // 最小化编辑器窗口
    if (m_editorWindow) {
        m_editorWindow->showMinimized();
    }
    // 最小化主窗口
    if (m_mainWindow) {
        m_mainWindow->showMinimized();
    }

    QScreen *screen = QGuiApplication::primaryScreen();
    if (screen) {
        setGeometry(screen->geometry());
    }

    QTimer::singleShot(200, this, [this]() {
        showFullScreen();
        raise();
        activateWindow();
        setFocus();
        grabKeyboard();
        grabMouse();
        m_cursorPos = QCursor::pos();
        update();
    });
}

void CoordPickOverlay::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);

    // Semi-transparent dark overlay
    p.fillRect(rect(), QColor(0, 0, 0, 120));

    if (m_markerPlaced) {
        // 已放置标记：画红色十字标记 + 坐标文字
        int mx = m_markerPos.x();
        int my = m_markerPos.y();

        // 红色十字标记
        p.setPen(QPen(QColor(255, 60, 60), 3));
        p.drawLine(mx - 15, my, mx + 15, my);
        p.drawLine(mx, my - 15, mx, my + 15);

        // 坐标文字
        QString coordText = QString("(%1, %2)").arg(mx).arg(my);
        p.setFont(QFont("Microsoft YaHei", 14, QFont::Bold));
        QFontMetrics fm(p.font());
        int textW = fm.horizontalAdvance(coordText) + 16;
        int textH = fm.height() + 8;
        int textX = mx + 20;
        int textY = my - textH - 4;
        if (textX + textW > width()) textX = mx - textW - 20;
        if (textY < 0) textY = my + 20;

        p.setBrush(QColor(0, 0, 0, 200));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(textX, textY, textW, textH, 4, 4);
        p.setPen(QColor(255, 255, 255));
        p.drawText(textX, textY, textW, textH, Qt::AlignCenter, coordText);

        // 提示文字
        p.setFont(QFont("Microsoft YaHei", 16));
        QString hint = QString::fromUtf8("点击\"确认\"完成 | 点击\"取消\"重选 | 按 ESC 取消");
        QFontMetrics hfm(p.font());
        int hintW = hfm.horizontalAdvance(hint) + 32;
        int hintX = (width() - hintW) / 2;
        p.setBrush(QColor(0, 0, 0, 180));
        p.drawRoundedRect(hintX, 20, hintW, 40, 8, 8);
        p.setPen(QColor(255, 255, 255));
        p.drawText(hintX, 20, hintW, 40, Qt::AlignCenter, hint);
    } else {
        // 未放置标记：画跟随鼠标的十字
        p.setPen(QPen(QColor(255, 100, 100), 2));
        p.drawLine(m_cursorPos.x(), 0, m_cursorPos.x(), height());
        p.drawLine(0, m_cursorPos.y(), width(), m_cursorPos.y());

        // 坐标文字
        QString coordText = QString("(%1, %2)").arg(m_cursorPos.x()).arg(m_cursorPos.y());
        p.setFont(QFont("Microsoft YaHei", 14, QFont::Bold));
        QFontMetrics fm(p.font());
        int textW = fm.horizontalAdvance(coordText) + 16;
        int textH = fm.height() + 8;
        int textX = m_cursorPos.x() + 16;
        int textY = m_cursorPos.y() - textH - 4;
        if (textX + textW > width()) textX = m_cursorPos.x() - textW - 16;
        if (textY < 0) textY = m_cursorPos.y() + 16;

        p.setBrush(QColor(0, 0, 0, 200));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(textX, textY, textW, textH, 4, 4);
        p.setPen(QColor(255, 255, 255));
        p.drawText(textX, textY, textW, textH, Qt::AlignCenter, coordText);

        // 提示文字
        p.setFont(QFont("Microsoft YaHei", 16));
        QString hint = QString::fromUtf8("点击放置标记 | 按 ESC 取消");
        QFontMetrics hfm(p.font());
        int hintW = hfm.horizontalAdvance(hint) + 32;
        int hintX = (width() - hintW) / 2;
        p.setBrush(QColor(0, 0, 0, 180));
        p.drawRoundedRect(hintX, 20, hintW, 40, 8, 8);
        p.setPen(QColor(255, 255, 255));
        p.drawText(hintX, 20, hintW, 40, Qt::AlignCenter, hint);
    }
}

void CoordPickOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        if (!m_markerPlaced) {
            // 第一次点击：放置标记
            m_markerPlaced = true;
            m_markerPos = event->globalPosition().toPoint();

            // 显示确认/取消按钮（放在标记点附近）
            int btnY = m_markerPos.y() + 30;
            if (btnY + 40 > height()) btnY = m_markerPos.y() - 50;
            int confirmX = m_markerPos.x() + 10;
            int cancelX = m_markerPos.x() - 90;
            if (confirmX + 80 > width()) confirmX = width() - 90;
            if (cancelX < 0) cancelX = 10;

            m_confirmBtn->move(confirmX, btnY);
            m_cancelBtn->move(cancelX, btnY);
            m_confirmBtn->show();
            m_cancelBtn->show();
            m_confirmBtn->raise();
            m_cancelBtn->raise();

            // 释放鼠标抓取，允许点击按钮
            releaseMouse();
            update();
        } else {
            // 第二次点击：如果点击在标记附近，忽略（让按钮处理）
            // 如果点击远处，重新放置标记
            QPoint clickPos = event->globalPosition().toPoint();
            int dist = (clickPos - m_markerPos).manhattanLength();
            if (dist > 100) {
                // 重新放置标记
                m_markerPos = clickPos;
                int btnY = m_markerPos.y() + 30;
                if (btnY + 40 > height()) btnY = m_markerPos.y() - 50;
                int confirmX = m_markerPos.x() + 10;
                int cancelX = m_markerPos.x() - 90;
                if (confirmX + 80 > width()) confirmX = width() - 90;
                if (cancelX < 0) cancelX = 10;
                m_confirmBtn->move(confirmX, btnY);
                m_cancelBtn->move(cancelX, btnY);
                update();
            }
        }
    }
}

void CoordPickOverlay::mouseMoveEvent(QMouseEvent *event)
{
    m_cursorPos = event->pos();
    update();
}

void CoordPickOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        cancelPick();
    }
}

void CoordPickOverlay::confirmPick()
{
    int x = m_markerPos.x();
    int y = m_markerPos.y();
    releaseKeyboard();
    hide();

    QTimer::singleShot(100, this, [this, x, y]() {
        // 恢复主窗口
        if (m_mainWindow) {
            m_mainWindow->showNormal();
            m_mainWindow->raise();
            m_mainWindow->activateWindow();
        }
        // 恢复编辑器窗口到前台
        if (m_editorWindow) {
            m_editorWindow->showNormal();
            m_editorWindow->raise();
            m_editorWindow->activateWindow();
        }
        emit positionPicked(x, y);
    });
}

void CoordPickOverlay::cancelPick()
{
    releaseMouse();
    releaseKeyboard();
    hide();

    QTimer::singleShot(100, this, [this]() {
        // 恢复主窗口
        if (m_mainWindow) {
            m_mainWindow->showNormal();
            m_mainWindow->raise();
            m_mainWindow->activateWindow();
        }
        // 恢复编辑器窗口到前台
        if (m_editorWindow) {
            m_editorWindow->showNormal();
            m_editorWindow->raise();
            m_editorWindow->activateWindow();
        }
        emit pickCancelled();
    });
}
