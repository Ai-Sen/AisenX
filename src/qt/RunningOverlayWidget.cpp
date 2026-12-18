#include "RunningOverlayWidget.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QGuiApplication>

extern bool g_OverlayVisible;
#include <QScreen>
#include <QMap>
#include <QFile>
#include <QCoreApplication>
#include <QtMath>

// Hotkey display name mapping
static const QMap<QString, QString>& getHotkeyDisplayMap()
{
    static const QMap<QString, QString> displayMap = {
        {"LButton", QString::fromUtf8("鼠标左键")},
        {"RButton", QString::fromUtf8("鼠标右键")},
        {"MButton", QString::fromUtf8("滚轮按下")},
        {"XButton1", QString::fromUtf8("鼠标下侧键")},
        {"XButton2", QString::fromUtf8("鼠标上侧键")},
        {"CapsLock", QString::fromUtf8("大写锁定")},
        {"NumLock", QString::fromUtf8("数字锁定")},
        {"ScrollLock", QString::fromUtf8("滚动锁定")},
        {"PrintScreen", QString::fromUtf8("截屏")},
        {"Pause", QString::fromUtf8("暂停")},
        {"Space", QString::fromUtf8("空格")},
        {"Enter", QString::fromUtf8("回车")},
        {"NumEnter", QString::fromUtf8("小键盘回车")},
        {"Backspace", QString::fromUtf8("退格")},
        {"Delete", QString::fromUtf8("删除")},
        {"Insert", QString::fromUtf8("插入")},
        {"Home", QString::fromUtf8("Home")},
        {"End", QString::fromUtf8("End")},
        {"PgUp", QString::fromUtf8("PageUp")},
        {"PgDn", QString::fromUtf8("PageDown")},
        {"Up", QString::fromUtf8("方向键上")},
        {"Down", QString::fromUtf8("方向键下")},
        {"Left", QString::fromUtf8("方向键左")},
        {"Right", QString::fromUtf8("方向键右")},
        {"Num*", QString::fromUtf8("小键盘*")},
        {"Num+", QString::fromUtf8("小键盘+")},
        {"Num-", QString::fromUtf8("小键盘-")},
        {"Num.", QString::fromUtf8("小键盘.")},
        {"Num/", QString::fromUtf8("小键盘/")},
    };
    return displayMap;
}

static QString mapHotkeyDisplayName(const QString &keyName)
{
    const auto &displayMap = getHotkeyDisplayMap();

    if (keyName.contains("+")) {
        QStringList parts = keyName.split("+");
        QStringList displayParts;
        for (const QString &part : parts) {
            QString trimmed = part.trimmed();
            auto it = displayMap.find(trimmed);
            if (it != displayMap.end()) {
                displayParts.append(*it);
            } else if (trimmed.startsWith("Num") && trimmed.size() == 4 &&
                       trimmed[3] >= '0' && trimmed[3] <= '9') {
                displayParts.append(QString::fromUtf8("小键盘%1").arg(trimmed[3]));
            } else {
                displayParts.append(trimmed);
            }
        }
        return displayParts.join("+");
    }

    auto it = displayMap.find(keyName);
    if (it != displayMap.end()) return *it;

    if (keyName.startsWith("Num") && keyName.size() == 4 && keyName[3] >= '0' && keyName[3] <= '9') {
        return QString::fromUtf8("小键盘%1").arg(keyName[3]);
    }

    return keyName;
}

RunningOverlayWidget::RunningOverlayWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumWidth(280);
    setMaximumWidth(500);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);

    // 默认解锁状态
    m_locked = false;
    updateWindowFlags();
    setMouseTracking(true);

    // 加载 enabled 图标 - 优先使用嵌入资源
    m_icon = QIcon(":/icon_enabled.ico");
    if (m_icon.isNull()) {
        QStringList searchPaths;
        searchPaths << QCoreApplication::applicationDirPath()
                    << QCoreApplication::applicationDirPath() + "/..";
        for (const QString &dir : searchPaths) {
            QString iconPath = dir + "/icon.ico";
            if (QFile::exists(iconPath)) {
                m_icon = QIcon(iconPath);
                break;
            }
        }
    }

    // 呼吸灯动画定时器 (~60fps)
    m_breathTimer = new QTimer(this);
    connect(m_breathTimer, &QTimer::timeout, this, [this]() {
        qint64 ms = m_elapsed.elapsed();
        m_breathAlpha = 0.5 + 0.5 * qSin(ms * 0.003);
        update();
    });
    m_breathTimer->start(16);
    m_elapsed.start();
}

void RunningOverlayWidget::updateWindowFlags()
{
    // 保存当前位置
    QPoint currentPos = pos();

    if (m_locked) {
        // 锁定：鼠标穿透，不可拖动
        setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint | Qt::Tool
                       | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
    } else {
        // 解锁：正常交互
        setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint | Qt::Tool
                       | Qt::WindowDoesNotAcceptFocus);
    }

    // 恢复位置并显示（仅当悬浮窗应该可见时）
    move(currentPos);
    if (g_OverlayVisible) {
        show();
    }
}

void RunningOverlayWidget::setLocked(bool locked)
{
    if (m_locked == locked) return;
    m_locked = locked;
    updateWindowFlags();
    emit lockStateChanged(m_locked);
}

void RunningOverlayWidget::toggleLock()
{
    setLocked(!m_locked);
}

void RunningOverlayWidget::setLockHotkeyText(const QString &text)
{
    m_lockHotkeyText = text.isEmpty() ? "F11" : text;
    update();
}

void RunningOverlayWidget::setItems(const QVector<StatusItem> &items)
{
    m_items = items;
    int h = 48 + m_items.size() * (m_fontSize + 20) + 24;  // +24 for hint text
    setFixedHeight(qMax(h, 64));
    update();
}

void RunningOverlayWidget::updatePosition(int x, int y)
{
    if (x >= 0 && y >= 0) {
        move(x, y);
    }
}

void RunningOverlayWidget::setFontSize(int size)
{
    m_fontSize = qBound(12, size, 28);
    if (!m_items.isEmpty()) {
        int h = 48 + m_items.size() * (m_fontSize + 20) + 24;  // +24 for hint text
        setFixedHeight(qMax(h, 64));
    }
    update();
}

void RunningOverlayWidget::setGlobalState(bool enabled, const QString &hotkey)
{
    m_globalEnabled = enabled;
    m_globalHotkey = hotkey;
    update();
}

void RunningOverlayWidget::setWidth(int w)
{
    w = qBound(280, w, 500);
    setFixedWidth(w);
    update();
}

void RunningOverlayWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    int w = width();
    int h = height();
    int radius = 12;

    // 毛玻璃背景（半透明深色）
    QPainterPath bgPath;
    bgPath.addRoundedRect(0, 0, w, h, radius, radius);
    p.setClipPath(bgPath);

    // 背景填充
    p.fillPath(bgPath, QColor(22, 27, 34, 200));

    // 顶部高光（模拟毛玻璃反光）
    QLinearGradient highlight(0, 0, 0, h * 0.4);
    highlight.setColorAt(0, QColor(255, 255, 255, 15));
    highlight.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillPath(bgPath, highlight);

    // 左侧渐变品牌色条 (AisenX 蓝色渐变)
    QLinearGradient accentGrad(0, 0, 0, h);
    accentGrad.setColorAt(0.0, QColor(77, 115, 242));   // #4D73F2
    accentGrad.setColorAt(0.5, QColor(115, 148, 255));  // #7394FF
    accentGrad.setColorAt(1.0, QColor(77, 115, 242));
    p.fillRect(0, 0, 4, h, accentGrad);

    // 外边框（半透明白色描边）
    p.setPen(QPen(QColor(255, 255, 255, 25), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(0, 0, w - 1, h - 1, radius, radius);

    // 标题 - 使用软件图标
    if (!m_icon.isNull()) {
        QPixmap iconPixmap = m_icon.pixmap(20, 20);
        p.drawPixmap(16, 12, iconPixmap);
    }
    p.setPen(QColor(220, 225, 235));
    p.setFont(QFont("Microsoft YaHei", 14, QFont::Bold));
    p.drawText(42, 10, w - 48, 26, Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromUtf8("AisenX"));

    // 全局开关状态指示灯（标题同一行，右侧）
    {
        int dotSize = 10;
        int dotX = w - 160;
        int dotY = 18;

        // 指示灯
        if (m_globalEnabled) {
            int alpha = (int)(180 + 75 * m_breathAlpha);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(46, 204, 64, (int)(60 * m_breathAlpha)));
            p.drawEllipse(dotX - 2, dotY - 2, dotSize + 4, dotSize + 4);
            p.setBrush(QColor(46, 204, 64, alpha));
            p.drawEllipse(dotX, dotY, dotSize, dotSize);
            p.setBrush(QColor(255, 255, 255, (int)(100 * m_breathAlpha)));
            p.drawEllipse(dotX + 2, dotY + 2, 3, 3);
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(220, 50, 50));
            p.drawEllipse(dotX, dotY, dotSize, dotSize);
        }

        // 状态文字
        p.setPen(m_globalEnabled ? QColor(46, 204, 64) : QColor(220, 50, 50));
        p.setFont(QFont("Microsoft YaHei", 11, QFont::DemiBold));
        QString statusText = m_globalEnabled
            ? QString::fromUtf8("已开启")
            : QString::fromUtf8("已关闭");
        p.drawText(dotX + 16, 10, 52, 26, Qt::AlignVCenter | Qt::AlignLeft, statusText);

        // 全局热键徽章
        if (!m_globalHotkey.isEmpty()) {
            QString displayHotkey = mapHotkeyDisplayName(m_globalHotkey);
            QFont hkFont("Microsoft YaHei", 9);
            QFontMetrics fm(hkFont);
            int tw = fm.horizontalAdvance(displayHotkey) + 12;
            int bx = dotX + 68;
            int by = 15;
            QPainterPath badgePath;
            badgePath.addRoundedRect(bx, by, tw, 18, 4, 4);
            p.fillPath(badgePath, QColor(77, 115, 242, 40));
            p.setPen(QPen(QColor(77, 115, 242, 80), 1));
            p.drawPath(badgePath);
            p.setPen(QColor(255, 255, 255));
            p.setFont(hkFont);
            p.drawText(bx, by, tw, 18, Qt::AlignCenter, displayHotkey);
        }
    }

    // 分隔线
    p.setPen(QPen(QColor(255, 255, 255, 20), 1));
    p.drawLine(16, 38, w - 16, 38);

    // 脚本列表
    int y = 44;
    int lineH = m_fontSize + 20;
    int dotSize = 12;
    int dotX = 16;
    int textX = 36;  // 与圆点对齐
    int stageX = 48;  // 阶段文字缩进

    for (const auto &item : m_items) {
        int dotY = y + (item.stage.isEmpty() ? lineH / 2 - dotSize / 2 : lineH / 3 - dotSize / 2);

        // 状态指示灯（带呼吸动画）
        if (item.running) {
            int alpha = (int)(180 + 75 * m_breathAlpha);
            p.setPen(Qt::NoPen);
            // 外发光
            p.setBrush(QColor(46, 204, 64, (int)(60 * m_breathAlpha)));
            p.drawEllipse(dotX - 3, dotY - 3, dotSize + 6, dotSize + 6);
            // 主圆点
            p.setBrush(QColor(46, 204, 64, alpha));
            p.drawEllipse(dotX, dotY, dotSize, dotSize);
            // 高光
            p.setBrush(QColor(255, 255, 255, (int)(100 * m_breathAlpha)));
            p.drawEllipse(dotX + 2, dotY + 2, 4, 4);
        } else if (!item.name.isEmpty()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(77, 115, 242));
            p.drawEllipse(dotX, dotY, dotSize, dotSize);
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(100, 110, 130));
            p.drawEllipse(dotX, dotY, dotSize, dotSize);
        }

        // 脚本名称 - 垂直居中于圆点
        p.setPen(item.running ? QColor(230, 235, 245) : QColor(150, 155, 170));
        p.setFont(QFont("Microsoft YaHei", m_fontSize - 6, item.running ? QFont::DemiBold : QFont::Normal));
        QFontMetrics nameFm(QFont("Microsoft YaHei", m_fontSize - 6));
        int nameHeight = nameFm.height();
        int nameY = item.stage.isEmpty() ? y + (lineH - nameHeight) / 2 : y + lineH / 3 - nameHeight / 2;
        p.drawText(textX, nameY, w - 130, nameHeight, Qt::AlignVCenter | Qt::AlignLeft,
                   item.name);

        // 执行阶段（如果有）- 显示在名称下方
        if (!item.stage.isEmpty()) {
            p.setPen(QColor(120, 130, 150));
            p.setFont(QFont("Microsoft YaHei", m_fontSize - 10));
            p.drawText(stageX, y + lineH * 2 / 3 - 4, w - 140, lineH / 3, Qt::AlignVCenter | Qt::AlignLeft,
                       item.stage);
        }

        // 热键徽章
        if (!item.hotkey.isEmpty()) {
            QString displayHotkey = mapHotkeyDisplayName(item.hotkey);
            QFont hotkeyFont("Microsoft YaHei", m_fontSize - 8);
            QFontMetrics fm(hotkeyFont);
            int tw = fm.horizontalAdvance(displayHotkey) + 16;
            int bx = w - tw - 12;
            int by = y + (lineH - 24) / 2;

            // 徽章背景
            QPainterPath badgePath;
            badgePath.addRoundedRect(bx, by, tw, 24, 6, 6);
            p.fillPath(badgePath, QColor(77, 115, 242, 40));
            p.setPen(QPen(QColor(77, 115, 242, 80), 1));
            p.drawPath(badgePath);

            // 徽章文字 - 白色
            p.setPen(QColor(255, 255, 255));
            p.setFont(hotkeyFont);
            p.drawText(bx, by, tw, 24, Qt::AlignCenter, displayHotkey);
        }

        y += lineH;
    }

    // 底部提示：锁定/解锁快捷键（热键带底色徽章）
    y += 4;
    QFont hintFont("Microsoft YaHei", 11);
    p.setFont(hintFont);
    QFontMetrics hintFm(hintFont);
    QString lockPrefix = m_locked
        ? QString::fromUtf8("🔒 已锁定 | 解锁悬浮窗 ")
        : QString::fromUtf8("🔓 已解锁 | 锁定悬浮窗 ");
    int prefixW = hintFm.horizontalAdvance(lockPrefix);
    int hotkeyW = hintFm.horizontalAdvance(m_lockHotkeyText);
    int badgePadH = 8, badgePadV = 2;
    int totalW = prefixW + hotkeyW + badgePadH * 2;
    int startX = (w - totalW) / 2;
    // 前缀文字
    p.setPen(QColor(150, 155, 170, 180));
    p.drawText(startX, y, prefixW, 20, Qt::AlignVCenter | Qt::AlignLeft, lockPrefix);
    // 热键徽章
    int bx = startX + prefixW;
    int badgeW = hotkeyW + badgePadH * 2;
    QPainterPath badgeBg;
    badgeBg.addRoundedRect(bx, y + 2, badgeW, 16, 4, 4);
    p.fillPath(badgeBg, QColor(77, 115, 242, 60));
    p.setPen(QColor(77, 115, 242, 120));
    p.drawPath(badgeBg);
    p.setPen(QColor(255, 255, 255));
    p.drawText(bx, y, badgeW, 20, Qt::AlignCenter, m_lockHotkeyText);

    // 右下角拖拽手柄（解锁状态才显示）
    if (!m_locked) {
        p.setPen(Qt::NoPen);
        int handleSize = 16;
        int hx = w - handleSize;
        int hy = h - handleSize;
        // 三条斜线
        p.setPen(QPen(QColor(255, 255, 255, 80), 1.5));
        for (int i = 0; i < 3; i++) {
            int offset = i * 5;
            p.drawLine(hx + 3 + offset, hy + handleSize - 3,
                       hx + handleSize - 3, hy + 3 + offset);
        }
    }
}

void RunningOverlayWidget::mousePressEvent(QMouseEvent *event)
{
    if (m_locked) return;
    if (event->button() == Qt::LeftButton) {
        // 检查是否在右下角拖拽手柄区域
        int handleSize = 16;
        QPoint localPos = event->pos();
        if (localPos.x() >= width() - handleSize && localPos.y() >= height() - handleSize) {
            m_resizing = true;
            m_resizeStartPos = event->globalPosition().toPoint();
            m_resizeStartWidth = width();
        } else {
            m_dragging = true;
            m_dragPos = event->globalPosition().toPoint() - frameGeometry().topLeft();
        }
    }
}

void RunningOverlayWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_locked) return;

    if (m_resizing) {
        int dx = event->globalPosition().toPoint().x() - m_resizeStartPos.x();
        int newWidth = qBound(280, m_resizeStartWidth + dx, 500);
        setFixedWidth(newWidth);
        update();
    } else if (m_dragging) {
        move(event->globalPosition().toPoint() - m_dragPos);
    } else {
        // 悬停时改变光标
        int handleSize = 16;
        QPoint localPos = event->pos();
        if (localPos.x() >= width() - handleSize && localPos.y() >= height() - handleSize) {
            setCursor(Qt::SizeHorCursor);
        } else {
            setCursor(Qt::ArrowCursor);
        }
    }
}

void RunningOverlayWidget::mouseReleaseEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    if (m_locked) return;
    if (m_resizing) {
        m_resizing = false;
        emit sizeChanged(width(), height());
    } else if (m_dragging) {
        m_dragging = false;
        QPoint pos = frameGeometry().topLeft();
        emit positionChanged(pos.x(), pos.y());
    }
}
