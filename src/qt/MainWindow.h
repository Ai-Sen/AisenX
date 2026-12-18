#pragma once

#include <QMainWindow>
#include <QPoint>

#include <chrono>

class QPushButton;
class QLabel;
class SidebarWidget;
class PageContainer;
class TrayIcon;
class DialogManager;
class RecordOverlayWidget;
class RunningOverlayWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override = default;

public:
    void showFromTray();
    void prepareToShow(); // Call before showing to set window flags
    void updateOverlayLockHotkey(); // 更新悬浮窗锁定热键显示

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void setupUi();
    QWidget* createTitleBar();
    void updateTrayIcon();
    void processDeferredOperations();

    // Title bar buttons
    QPushButton *m_btnMinimize = nullptr;
    QPushButton *m_btnMaximize = nullptr;
    QPushButton *m_btnClose = nullptr;
    QLabel *m_titleLabel = nullptr;

    // Sidebar + pages
    SidebarWidget *m_sidebar = nullptr;
    PageContainer *m_pages = nullptr;

    // Tray + dialogs
    TrayIcon *m_trayIcon = nullptr;
    DialogManager *m_dialogMgr = nullptr;

    // Overlays
    RecordOverlayWidget *m_recordOverlay = nullptr;
    RunningOverlayWidget *m_runningOverlay = nullptr;

    // State tracking for bizTimer
    bool m_lastGlobalEnabled = true;
    int m_lastSelectedTab = -1;
    bool m_exiting = false;
    bool m_wasHiddenToTray = false;
    std::chrono::steady_clock::time_point m_stm32DisconnectTime;  // STM32 断开的精确时间点
    bool m_stm32DisconnectActive = false;  // 是否正在计时
};
