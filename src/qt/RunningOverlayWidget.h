#pragma once
#include <QWidget>
#include <QTimer>
#include <QVector>
#include <QString>
#include <QPoint>
#include <QElapsedTimer>
#include <QIcon>

// Draggable overlay showing running script status
class RunningOverlayWidget : public QWidget
{
    Q_OBJECT
public:
    struct StatusItem {
        QString name;
        QString hotkey;
        bool running = false;
        QString stage;
    };

    explicit RunningOverlayWidget(QWidget *parent = nullptr);

    void setItems(const QVector<StatusItem> &items);
    void updatePosition(int x, int y);
    void setFontSize(int size);
    void setLocked(bool locked);
    bool isLocked() const { return m_locked; }
    void toggleLock();
    void setLockHotkeyText(const QString &text);
    void setGlobalState(bool enabled, const QString &hotkey);
    void setWidth(int w);

signals:
    void positionChanged(int x, int y);
    void lockStateChanged(bool locked);
    void sizeChanged(int w, int h);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updateWindowFlags();

    QVector<StatusItem> m_items;
    int m_fontSize = 24;
    bool m_dragging = false;
    bool m_resizing = false;
    QPoint m_dragPos;
    QPoint m_resizeStartPos;
    int m_resizeStartWidth = 0;
    bool m_locked = true;  // 默认锁定
    QString m_lockHotkeyText = "F11";  // 锁定/解锁热键显示文本

    // 图标
    QIcon m_icon;

    // 呼吸灯动画
    QTimer *m_breathTimer = nullptr;
    QElapsedTimer m_elapsed;
    qreal m_breathAlpha = 1.0;

    // 全局开关状态
    bool m_globalEnabled = true;
    QString m_globalHotkey;
};
