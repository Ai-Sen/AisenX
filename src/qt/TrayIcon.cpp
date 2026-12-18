#include "TrayIcon.h"
#include "globals_qt.h"
#include <QApplication>
#include <QDir>

TrayIcon::TrayIcon(QObject *parent)
    : QSystemTrayIcon(parent)
{
    // 优先使用嵌入资源（与部署路径无关，始终可用）
    m_iconEnabled = QIcon(":/icon_enabled.ico");
    m_iconDisabled = QIcon(":/icon_disabled.ico");

    // 如果资源加载失败，尝试从文件路径加载
    if (m_iconEnabled.isNull()) {
        QStringList searchPaths;
        searchPaths << QCoreApplication::applicationDirPath()
                    << QCoreApplication::applicationDirPath() + "/.."
                    << QDir::currentPath();

        for (const QString &dir : searchPaths) {
            QString testEnabled = dir + "/icon.ico";
            QString testDisabled = dir + "/icon2.ico";
            if (QFile::exists(testEnabled) && QFile::exists(testDisabled)) {
                m_iconEnabled = QIcon(testEnabled);
                m_iconDisabled = QIcon(testDisabled);
                break;
            }
        }
    }

    // Fallback if icons are still null - use simple colored squares
    if (m_iconEnabled.isNull()) {
        QPixmap pm(32, 32);
        pm.fill(QColor(77, 115, 242)); // Blue fallback
        m_iconEnabled = QIcon(pm);
    }
    if (m_iconDisabled.isNull()) {
        QPixmap pm(32, 32);
        pm.fill(QColor(150, 150, 150)); // Gray fallback
        m_iconDisabled = QIcon(pm);
    }

    setIcon(m_iconEnabled);

    m_menu = new QMenu();

    auto *showAction = m_menu->addAction(QString::fromUtf8("显示主窗口"));
    connect(showAction, &QAction::triggered, this, &TrayIcon::showRequested);

    m_toggleAction = m_menu->addAction(QString::fromUtf8("全局已启用"));
    connect(m_toggleAction, &QAction::triggered, this, &TrayIcon::toggleRequested);

    m_menu->addSeparator();

    auto *exitAction = m_menu->addAction(QString::fromUtf8("退出"));
    connect(exitAction, &QAction::triggered, this, &TrayIcon::exitRequested);

    setContextMenu(m_menu);
    setToolTip("AisenX");

    connect(this, &QSystemTrayIcon::activated, this, [this](ActivationReason reason) {
        if (reason == DoubleClick) emit showRequested();
    });

    setGlobalEnabled(true);
}

void TrayIcon::setGlobalEnabled(bool enabled)
{
    if (enabled) {
        setIcon(m_iconEnabled);
        m_toggleAction->setText(QString::fromUtf8("全局已启用"));
        setToolTip(QString::fromUtf8("AisenX - 已启用"));
    } else {
        setIcon(m_iconDisabled);
        m_toggleAction->setText(QString::fromUtf8("全局已禁用"));
        setToolTip(QString::fromUtf8("AisenX - 已禁用"));
    }
}

void TrayIcon::showTrayMessage(const QString &title, const QString &msg)
{
    int duration = g_Config.notifyDuration > 0 ? g_Config.notifyDuration : 1500;
    showMessage(title, msg, QSystemTrayIcon::Information, duration);
}
