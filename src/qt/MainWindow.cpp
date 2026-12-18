#include "MainWindow.h"
#include "SidebarWidget.h"
#include "PageContainer.h"
#include "TrayIcon.h"
#include "DialogManager.h"
#include "HookBridge.h"
#include "RecordOverlayWidget.h"
#include "RunningOverlayWidget.h"
#include "HotkeyCaptureButton.h"
#include "ActionEditorWindow.h"
#include "globals_qt.h"
#include "config.h"
#include "version.h"
#include "stm32_io.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QCloseEvent>
#include <QApplication>
#include <QTimer>
#include <QScreen>
#include <QFile>
#include <QDir>
#include <QMessageBox>

#include <chrono>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName("MainWindow");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    setMinimumSize(1275, 800);
    resize(1275, 800);
    setWindowTitle(QString::fromWCharArray(APP_TITLE_W));

    // Config is already loaded in main_qt.cpp
    setupUi();

    // Add WS_MINIMIZEBOX for taskbar minimize support
    QTimer::singleShot(0, this, [this]() {
        LONG style = GetWindowLong(HWND(winId()), GWL_STYLE);
        SetWindowLong(HWND(winId()), GWL_STYLE, style | WS_MINIMIZEBOX);
    });
}

void MainWindow::prepareToShow()
{
    // Set window flags right before showing
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);

    // Add WS_MINIMIZEBOX for taskbar minimize support
    LONG style = GetWindowLong(HWND(winId()), GWL_STYLE);
    SetWindowLong(HWND(winId()), GWL_STYLE, style | WS_MINIMIZEBOX);
}

void MainWindow::setupUi()
{
    auto *centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);

    auto *mainLayout = new QVBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    mainLayout->addWidget(createTitleBar());

    auto *contentArea = new QWidget();
    contentArea->setObjectName("contentArea");
    contentArea->setAttribute(Qt::WA_StyledBackground, true);
    auto *contentLayout = new QHBoxLayout(contentArea);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    m_sidebar = new SidebarWidget();
    m_sidebar->setAttribute(Qt::WA_StyledBackground, true);
    contentLayout->addWidget(m_sidebar);

    m_pages = new PageContainer();
    m_pages->setAttribute(Qt::WA_StyledBackground, true);
    contentLayout->addWidget(m_pages, 1);

    mainLayout->addWidget(contentArea, 1);

    connect(m_sidebar, &SidebarWidget::pageSelected, this, [this](int pageId) {
        if (m_lastSelectedTab == 3 && pageId != 3) {
            for (auto& sc : g_Config.scripts) {
                if (!sc.filename.empty()) {
                    std::string hotkeyStr;
                    if (sc.hotkey.type != Hotkey::None) {
                        for (const auto& m : sc.hotkey.modifiers) {
                            if (!hotkeyStr.empty()) hotkeyStr += "+";
                            hotkeyStr += m;
                        }
                        if (!hotkeyStr.empty()) hotkeyStr += "+";
                        hotkeyStr += sc.hotkey.name;
                    }
                    WriteScriptFullJson(sc.filename, sc.displayName, hotkeyStr,
                        (int)sc.triggerMode, sc.randRange, sc.active, sc.loopCount,
                        sc.actions, sc.group, sc.variables, sc.trigger,
                        sc.recordW, sc.recordH, sc.coordMode, sc.coordProcess);
                }
            }
            SaveConfig(g_Config);
            g_ShowActionEditor = false;
            g_EditingScriptIdx = -1;
        }
        m_lastSelectedTab = pageId;
        m_pages->switchToPage(pageId);
    });

    m_trayIcon = new TrayIcon(this);
    m_trayIcon->show();
    setWindowIcon(g_Config.globalEnabled ? m_trayIcon->getEnabledIcon() : m_trayIcon->getDisabledIcon());

    connect(m_trayIcon, &TrayIcon::showRequested, this, [this]() {
        showFromTray();
    });
    connect(m_trayIcon, &TrayIcon::toggleRequested, this, [this]() {
        g_Config.globalEnabled = !g_Config.globalEnabled;
        g_GlobalEnabledAtomic.store(g_Config.globalEnabled);
        if (!g_Config.globalEnabled) StopAllScripts();
        updateTrayIcon();
        SaveConfig(g_Config);
    });
    connect(m_trayIcon, &TrayIcon::exitRequested, this, [this]() {
        m_exiting = true;
        // 退出前保存配置
        SaveConfig(g_Config);
        m_trayIcon->hide();
        g_Done.store(true);
        QApplication::quit();
    });

    m_dialogMgr = new DialogManager(this);
    connect(m_dialogMgr, &DialogManager::resetConfirmed, this, [this]() {
        ResetToDefaultConfig();
        LoadConfig(g_Config);
        g_GlobalEnabledAtomic.store(g_Config.globalEnabled);
        updateTrayIcon();
        m_sidebar->setSelectedPage(0);
        m_pages->switchToPage(0);
    });
    connect(m_dialogMgr, &DialogManager::updateConfirmed, this, []() {
        DownloadUpdate();
    });

    connect(HookBridge::instance(), &HookBridge::globalToggleChanged, this, [this](bool enabled) {
        g_Config.globalEnabled = enabled;
        g_GlobalEnabledAtomic.store(enabled);
        updateTrayIcon();
    });
    // F10 切换悬浮窗显示/隐藏（不再用于停止录制）
    connect(HookBridge::instance(), &HookBridge::f10Pressed, this, [this]() {
        g_OverlayVisible = !g_OverlayVisible;
        if (m_runningOverlay) {
            if (g_OverlayVisible) m_runningOverlay->show();
            else m_runningOverlay->hide();
        }
    });

    // F12 停止录制（ActionEditorWindow 的监控定时器统一处理事件转换和窗口恢复）
    connect(HookBridge::instance(), &HookBridge::f12Pressed, this, [this]() {
        if (g_Recording) {
            g_Recording = false;
            if (m_recordOverlay) m_recordOverlay->hide();
        }
    });

    // F11 切换悬浮窗锁定/解锁
    connect(HookBridge::instance(), &HookBridge::f11Pressed, this, [this]() {
        if (m_runningOverlay) {
            m_runningOverlay->toggleLock();
        }
    });

    connect(HookBridge::instance(), &HookBridge::featureToggled, this,
        [this](const QString &name, bool enabled) {
            // Only show tray balloon when notifyMode == 2
            if (g_Config.notifyMode == 2) {
                m_trayIcon->showTrayMessage("AisenX",
                    name + (enabled ? QString::fromUtf8(" 已开启") : QString::fromUtf8(" 已关闭")));
            }
        });

    m_recordOverlay = new RecordOverlayWidget(nullptr);
    connect(m_recordOverlay, &RecordOverlayWidget::positionChanged, this, [](int x, int y) {
        g_Config.recordOverlayX = x;
        g_Config.recordOverlayY = y;
        SaveConfig(g_Config);
    });
    m_runningOverlay = new RunningOverlayWidget(nullptr);
    // Apply font size, default to 20 if not set
    m_runningOverlay->setFontSize(g_Config.overlayFontSize > 0 ? g_Config.overlayFontSize : 20);

    // 设置锁定/解锁热键显示文本（使用映射后的名称）
    if (!g_Config.overlayLockHotkey.name.empty()) {
        QString hotkeyName = QString::fromStdString(g_Config.overlayLockHotkey.name);
        // 添加修饰键
        if (!g_Config.overlayLockHotkey.modifiers.empty()) {
            for (const auto &mod : g_Config.overlayLockHotkey.modifiers) {
                hotkeyName = QString::fromStdString(mod) + "+" + hotkeyName;
            }
        }
        m_runningOverlay->setLockHotkeyText(HotkeyCaptureButton::getDisplayName(hotkeyName));
    }

    // 设置初始位置和宽度
    m_runningOverlay->setWidth(g_Config.runningOverlayWidth);
    m_runningOverlay->updatePosition(g_Config.runningOverlayX, g_Config.runningOverlayY);

    // 保存悬浮窗拖拽后的位置
    connect(m_runningOverlay, &RunningOverlayWidget::positionChanged, this, [](int x, int y) {
        g_Config.runningOverlayX = x;
        g_Config.runningOverlayY = y;
        MarkConfigDirty();
    });

    // 保存悬浮窗拖拽后的尺寸
    connect(m_runningOverlay, &RunningOverlayWidget::sizeChanged, this, [](int w, int h) {
        g_Config.runningOverlayWidth = w;
        MarkConfigDirty();
    });

    // Default g_OverlayVisible to true (not persisted, show overlay on startup)
    g_OverlayVisible = true;
    m_runningOverlay->show();

    updateTrayIcon();

    // Install hooks AFTER window is shown
    QTimer::singleShot(500, this, [this]() {
        g_hWnd = HWND(winId());
        InstallHooks();
    });

    // Prevent Space key from activating focused buttons
    qApp->installEventFilter(this);

    // Business logic timer
    auto *bizTimer = new QTimer(this);
    connect(bizTimer, &QTimer::timeout, this, &MainWindow::processDeferredOperations);
    bizTimer->start(100);
}

void MainWindow::processDeferredOperations()
{
    // Process deferred hook operations
    if (g_PendingConfigSave.exchange(false)) {
        DWORD dirtyTick = g_ConfigDirtyTick.load();
        DWORD elapsed = GetTickCount() - dirtyTick;
        if (elapsed < 500) {
            // 还在防抖窗口内，标记回去等下次定时器
            g_PendingConfigSave.store(true);
        } else {
            if (ValidateConfig()) {
                SaveConfig(g_Config);
                LoadConfig(g_Config);
                g_GlobalEnabledAtomic.store(g_Config.globalEnabled);
            }
        }
    }

    int toggle = g_PendingGlobalToggle.exchange(-1);
    if (toggle >= 0) {
        g_Config.globalEnabled = (toggle == 1);
        g_GlobalEnabledAtomic.store(g_Config.globalEnabled);
        if (!g_Config.globalEnabled) StopAllScripts();
        updateTrayIcon();
    }

    if (g_PendingFeatureNotify.exchange(false)) {
        // Only show notification when notifyMode == 2
        if (g_Config.notifyMode == 2) {
            bool on = g_PendingFeatureNotifyState;
            auto *notif = new QLabel(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
            notif->setAttribute(Qt::WA_TranslucentBackground);
            notif->setFixedSize(300, 80);
            notif->setAlignment(Qt::AlignCenter);
            if (on) {
                notif->setStyleSheet("background: rgba(40,179,102,200); color: white; font-size: 16px; font-weight: bold; border-radius: 10px;");
            } else {
                notif->setStyleSheet("background: rgba(128,128,128,200); color: white; font-size: 16px; font-weight: bold; border-radius: 10px;");
            }
            notif->setText(QString::fromStdString(g_PendingFeatureNotifyName) +
                (on ? QString::fromUtf8(" 已开启") : QString::fromUtf8(" 已关闭")));
            QScreen *screen = QGuiApplication::primaryScreen();
            if (screen) {
                QRect sg = screen->geometry();
                int x = (g_Config.notifyX >= 0) ? g_Config.notifyX : (sg.width() - 300) / 2;
                int y = (g_Config.notifyY >= 0) ? g_Config.notifyY : (sg.height() - 80) / 2;
                notif->move(x, y);
            }
            notif->show();
            int duration = g_Config.notifyDuration > 0 ? g_Config.notifyDuration : 1500;
            QTimer::singleShot(duration, notif, &QWidget::deleteLater);
        }
    }

    // Poll dialog state (set by hooks.cpp)
    if (g_ShowDialog != DIALOG_NONE) {
        DialogManager::DialogType dt = DialogManager::NONE;
        switch (g_ShowDialog) {
            case DIALOG_UPGRADE:         dt = DialogManager::UPGRADE; break;
            case DIALOG_SAVE_SUCCESS:    dt = DialogManager::SAVE_SUCCESS; break;
            case DIALOG_SAVE_FAIL:       dt = DialogManager::SAVE_FAIL; break;
            case DIALOG_HOTKEY_CONFLICT: dt = DialogManager::HOTKEY_CONFLICT; break;
            case DIALOG_CONFIRM_RESET:   dt = DialogManager::CONFIRM_RESET; break;
            case DIALOG_CONFIRM_UPDATE:  dt = DialogManager::CONFIRM_UPDATE; break;
            default: break;
        }
        if (dt != DialogManager::NONE) {
            g_ShowDialog = DIALOG_NONE;
            m_dialogMgr->showDialog(dt, QString::fromStdString(g_DialogMsg));
        }
    }

    // Update tray icon if global state changed externally
    if (g_Config.globalEnabled != m_lastGlobalEnabled) {
        updateTrayIcon();
    }

    // Check STM32 hardware periodically and manage connection
    static int hwCheckCounter = 0;
    if (++hwCheckCounter >= 10) { // every 1 second
        hwCheckCounter = 0;
        bool wasHardware = g_HardwareDetected.load();
        g_HardwareDetected.store(CheckSTM32Hardware());

        if (g_HardwareDetected && !wasHardware) {
            STM32_AutoConnect();
            m_stm32DisconnectActive = false; // 重连成功，停止计时
        } else if (!g_HardwareDetected && wasHardware) {
            STM32_CloseAll();
            // 刚断开，开始精确计时
            m_stm32DisconnectTime = std::chrono::steady_clock::now();
            m_stm32DisconnectActive = true;
        } else if (g_HardwareDetected) {
            STM32_PollConnection();
            m_stm32DisconnectActive = false; // 连接正常，停止计时
        } else {
            // 持续断开状态，检查精确时间
            if (m_stm32DisconnectActive) {
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::steady_clock::now() - m_stm32DisconnectTime).count();
                if (elapsed >= 60) {
                    m_stm32DisconnectActive = false;
                    qWarning("STM32 disconnected for 60 seconds, closing application");
                    QMessageBox::warning(this, QString::fromUtf8("AisenX配套HID硬件断开"),
                        QString::fromUtf8("检测到AisenX配套HID硬件连接超时，软件将自动关闭。"));
                    m_exiting = true;
                    m_trayIcon->hide();
                    g_Done.store(true);
                    QApplication::quit();
                }
            }
        }
    }

    // Record overlay control
    if (g_Recording) {
        if (m_recordOverlay && !m_recordOverlay->isVisible()) {
            int ox = g_Config.recordOverlayX;
            int oy = g_Config.recordOverlayY;
            if (ox < 0 || oy < 0) {
                // Default: top-right of primary screen
                QScreen *screen = QApplication::primaryScreen();
                if (screen) {
                    QRect geo = screen->availableGeometry();
                    ox = geo.right() - 220;
                    oy = geo.top() + 10;
                }
            }
            m_recordOverlay->updatePosition(ox, oy);
            m_recordOverlay->show();
        }
    } else {
        if (m_recordOverlay && m_recordOverlay->isVisible()) {
            m_recordOverlay->hide();
        }
    }

    // Running overlay control
    if (g_PendingHideRecordOverlay.exchange(false)) {
        if (m_recordOverlay) m_recordOverlay->hide();
    }

    if (g_PendingShowRunningOverlay.exchange(false)) {
        if (m_runningOverlay && !m_runningOverlay->isVisible()) {
            m_runningOverlay->show();
        }
    }

    if (g_PendingHideRunningOverlay.exchange(false)) {
        if (m_runningOverlay) m_runningOverlay->hide();
        g_OverlayVisible = false;
    }

    // Update overlay font size if changed
    static int s_lastOverlayFontSize = g_Config.overlayFontSize;
    if (m_runningOverlay && s_lastOverlayFontSize != g_Config.overlayFontSize) {
        s_lastOverlayFontSize = g_Config.overlayFontSize;
        m_runningOverlay->setFontSize(g_Config.overlayFontSize);
    }

    // 悬浮窗始终显示

    // Update running overlay items periodically
    if (g_OverlayVisible && m_runningOverlay && m_runningOverlay->isVisible()) {
        static int overlayUpdateCounter = 0;
        if (++overlayUpdateCounter >= 2) { // every 200ms
            overlayUpdateCounter = 0;
            QVector<RunningOverlayWidget::StatusItem> items;

            // Add scripts
            for (const auto& sc : g_Config.scripts) {
                if (sc.active) {
                    RunningOverlayWidget::StatusItem item;
                    item.name = QString::fromStdString(sc.displayName.empty() ? sc.filename : sc.displayName);
                    // Build hotkey display string
                    if (sc.hotkey.type != Hotkey::None) {
                        QString mods;
                        for (const auto& m : sc.hotkey.modifiers) {
                            if (!mods.isEmpty()) mods += "+";
                            mods += QString::fromStdString(m);
                        }
                        if (!mods.isEmpty()) mods += "+";
                        item.hotkey = mods + QString::fromStdString(sc.hotkey.name);
                    }
                    auto it = g_ScriptIsRunning.find(sc.filename);
                    item.running = (it != g_ScriptIsRunning.end() && it->second.load());
                    items.append(item);
                }
            }

            // Add automation features (like ImGui version)
            auto buildHotkeyStr = [](const Hotkey& hk) -> QString {
                if (hk.type == Hotkey::None) return {};
                QString s;
                for (const auto& m : hk.modifiers) {
                    if (!s.isEmpty()) s += "+";
                    s += QString::fromStdString(m);
                }
                if (!s.isEmpty()) s += "+";
                s += QString::fromStdString(hk.name);
                return s;
            };

            if (g_Config.autoCapture.enabled) {
                RunningOverlayWidget::StatusItem item;
                item.name = QString::fromUtf8("自动捕捉");
                item.hotkey = buildHotkeyStr(g_Config.autoCapture.hotkey);
                item.running = s_AutoCaptureRunning.load();
                items.append(item);
            }
            if (g_Config.autoClearBox.enabled) {
                RunningOverlayWidget::StatusItem item;
                item.name = QString::fromUtf8("自动清童话绿球");
                item.hotkey = buildHotkeyStr(g_Config.autoClearBox.hotkey);
                item.running = s_AutoClearBoxRunning.load();
                items.append(item);
            }

            m_runningOverlay->setGlobalState(g_GlobalEnabledAtomic.load(),
                buildHotkeyStr(g_Config.globalToggleHotkey));
            m_runningOverlay->setItems(items);
        }
    }

    // Flush pending logs
    FlushPendingLog();
}

QWidget* MainWindow::createTitleBar()
{
    auto *titleBar = new QWidget();
    titleBar->setObjectName("titleBar");
    titleBar->setFixedHeight(48);
    titleBar->setStyleSheet(
        "QWidget#titleBar { background-color: #FFFFFF; border-bottom: 1px solid #EDEDF2; }"
    );

    auto *layout = new QHBoxLayout(titleBar);
    layout->setContentsMargins(20, 0, 8, 0);
    layout->setSpacing(0);

    // Title — ImGui: icon + "AisenX" 25px ACCENT + " v{version}" 20px TEXT_LIGHT
    auto *iconLabel = new QLabel();

    // 优先使用嵌入资源（与部署路径无关）
    QPixmap iconPixmap(":/icon_enabled.ico");

    // 如果资源加载失败，尝试从文件路径加载
    if (iconPixmap.isNull()) {
        QStringList searchPaths;
        searchPaths << QCoreApplication::applicationDirPath()
                    << QCoreApplication::applicationDirPath() + "/.."
                    << QDir::currentPath();

        for (const QString &dir : searchPaths) {
            QString iconPath = dir + "/icon.ico";
            if (QFile::exists(iconPath)) {
                iconPixmap = QPixmap(iconPath);
                if (!iconPixmap.isNull()) break;
            }
        }
    }

    if (!iconPixmap.isNull()) {
        iconLabel->setPixmap(iconPixmap.scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    iconLabel->setStyleSheet("background: transparent; border: none;");
    iconLabel->setFixedSize(28, 28);
    layout->addWidget(iconLabel);
    layout->addSpacing(6);

    auto *titleLabel = new QLabel(QString::fromUtf8("AisenX"));
    titleLabel->setStyleSheet("font-size: 22px; font-weight: 600; color: #4D73F2; background: transparent;");
    layout->addWidget(titleLabel);
    auto *verLabel = new QLabel(QString::fromUtf8(" v") + QString::fromUtf8(APP_VERSION));
    verLabel->setStyleSheet("font-size: 18px; color: #A6A6B3; background: transparent;");
    layout->addWidget(verLabel);
    layout->addStretch();

    // Window control buttons
    auto createWinBtn = [](const QString &text, const QString &hoverBg,
                           const QString &textColor, const QString &hoverTextColor) -> QPushButton* {
        auto *btn = new QPushButton(text);
        btn->setFixedSize(46, 48);
        btn->setCursor(Qt::ArrowCursor);
        btn->setStyleSheet(QString(
            "QPushButton { background: transparent; border: none; font-size: 13px; color: %1; }"
            "QPushButton:hover { background-color: %2; color: %3; }"
            "QPushButton:pressed { background-color: %4; color: %3; }"
        ).arg(textColor, hoverBg, hoverTextColor, "#D0D0D8"));
        return btn;
    };

    m_btnMinimize = createWinBtn(QString::fromUtf8("–"), "#E0E0E6", "#737380", "#212126");
    m_btnMaximize = createWinBtn(QString::fromUtf8("□"), "#E0E0E6", "#737380", "#212126");
    m_btnClose = createWinBtn(QString::fromUtf8("×"), "#E9473D", "#737380", "#FFFFFF");

    layout->addWidget(m_btnMinimize);
    layout->addWidget(m_btnMaximize);
    layout->addWidget(m_btnClose);

    connect(m_btnMinimize, &QPushButton::clicked, this, &MainWindow::showMinimized);
    connect(m_btnMaximize, &QPushButton::clicked, this, [this]() {
        if (isMaximized()) {
            showNormal();
            m_btnMaximize->setText(QString::fromUtf8("□"));
        } else {
            showMaximized();
            m_btnMaximize->setText(QString::fromUtf8("❐"));
        }
    });
    connect(m_btnClose, &QPushButton::clicked, this, &MainWindow::close);

    return titleBar;
}

void MainWindow::updateTrayIcon()
{
    bool enabled = g_Config.globalEnabled;
    m_lastGlobalEnabled = enabled;
    m_trayIcon->setGlobalEnabled(enabled);

    // Update window icon to match global state
    setWindowIcon(enabled ? m_trayIcon->getEnabledIcon() : m_trayIcon->getDisabledIcon());
}

void MainWindow::updateOverlayLockHotkey()
{
    if (m_runningOverlay) {
        if (g_Config.overlayLockHotkey.name.empty()) {
            m_runningOverlay->setLockHotkeyText("未设置");
        } else {
            QString hotkeyName = QString::fromStdString(g_Config.overlayLockHotkey.name);
            if (!g_Config.overlayLockHotkey.modifiers.empty()) {
                for (const auto &mod : g_Config.overlayLockHotkey.modifiers) {
                    hotkeyName = QString::fromStdString(mod) + "+" + hotkeyName;
                }
            }
            m_runningOverlay->setLockHotkeyText(HotkeyCaptureButton::getDisplayName(hotkeyName));
        }
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_exiting) {
        // 退出前刷写未保存的配置
        if (g_PendingConfigSave.load()) {
            g_PendingConfigSave.store(false);
            if (ValidateConfig()) {
                SaveConfig(g_Config);
            }
        }
        event->accept();
    } else {
        // Regular close - hide to system tray
        hide();
        event->ignore();
    }
}

void MainWindow::changeEvent(QEvent *event)
{
    // Do NOT hide to tray on minimize - just minimize normally
    QMainWindow::changeEvent(event);
}

// Override showEvent to restore from tray
void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (m_wasHiddenToTray) {
        m_wasHiddenToTray = false;
    }
}

void MainWindow::showFromTray()
{
    showNormal();
    raise();
    activateWindow();
    setWindowState(windowState() & ~Qt::WindowMinimized);
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    if (eventType != "windows_generic_MSG")
        return QMainWindow::nativeEvent(eventType, message, result);

    auto *msg = static_cast<MSG*>(message);

    switch (msg->message) {
    case WM_NCHITTEST: {
        POINT pt = { GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam) };
        ScreenToClient(HWND(winId()), &pt);
        if (pt.y < 48 && pt.x < width() - 138) {
            *result = HTCAPTION;
            return true;
        }
        break;
    }
    case WM_GETMINMAXINFO: {
        auto *mmi = reinterpret_cast<MINMAXINFO*>(msg->lParam);
        mmi->ptMinTrackSize.x = 1275;
        mmi->ptMinTrackSize.y = 800;
        *result = 0;
        return true;
    }
    case WM_ACTIVATE: {
        // Minimize when taskbar is clicked while window is in foreground
        // Only minimize if clicking on taskbar, not on our own window
        if (LOWORD(msg->wParam) == WA_CLICKACTIVE && !isMinimized() && isVisible()) {
            // Check if the click is on the taskbar (not on our window)
            POINT cursorPos;
            GetCursorPos(&cursorPos);
            HWND hwndAtCursor = WindowFromPoint(cursorPos);
            HWND taskbarHwnd = FindWindowW(L"Shell_TrayWnd", nullptr);
            if (hwndAtCursor == taskbarHwnd) {
                QTimer::singleShot(0, this, &MainWindow::showMinimized);
                *result = 0;
                return true;
            }
        }
        break;
    }
    case WM_COPYDATA: {
        // Single instance: another instance wants us to show
        showFromTray();
        *result = 0;
        return true;
    }
    }

    return QMainWindow::nativeEvent(eventType, message, result);
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    // Block Space key from activating focused buttons (prevents accidental clicks)
    if (event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Space) {
            // Only block for QPushButton; allow Space in text edits, etc.
            if (qobject_cast<QPushButton*>(obj)) {
                return true; // consume the event
            }
        }
    }
    return QMainWindow::eventFilter(obj, event);
}
