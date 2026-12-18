#include <QApplication>
#include <QFile>
#include <QCoreApplication>
#include <QScreen>
#include <QTimer>
#include <QMessageBox>
#include "MainWindow.h"
#include "HardwareCheckDialog.h"
#include "globals_qt.h"
#include "version.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Single instance mutex
static HANDLE g_hMutex = nullptr;

static const char* THEME_QSS = R"(
/* Global — standardized font sizes */
QWidget {
    font-family: "Microsoft YaHei UI", "Segoe UI", sans-serif;
    font-size: 16px;
    color: #212126;
}

/* Title Bar */
QWidget#titleBar {
    background-color: #FFFFFF;
    border-bottom: 1px solid #EDEDF2;
}

/* Content Area — BG_WHITE #FFFFFF */
QWidget#contentArea {
    background-color: #FFFFFF;
}

/* Sidebar — BG_OFFWHITE #F7F7FA */
QWidget#sidebar {
    background-color: #F7F7FA;
    border-right: 1px solid #EDEDF2;
}

/* Push Button — ImGui FrameRounding=6, FramePadding=(12,8) */
QWidget > QPushButton,
QDialog QPushButton {
    background-color: #F0F0F8;
    border: none;
    border-radius: 6px;
    padding: 6px 10px;
    color: #212126;
    font-size: 16px;
    outline: none;
}

QWidget > QPushButton:hover,
QDialog QPushButton:hover {
    background-color: rgba(77, 115, 242, 0.12);
}

QWidget > QPushButton:pressed,
QDialog QPushButton:pressed {
    background-color: rgba(77, 115, 242, 0.20);
}

QWidget > QPushButton:disabled,
QDialog QPushButton:disabled {
    color: #A6A6B3;
    background-color: #F0F0F3;
}

QWidget > QPushButton:focus,
QDialog QPushButton:focus {
    outline: none;
    border: none;
}

/* Label — standardized */
QLabel {
    color: #212126;
    background: transparent;
    font-size: 16px;
}

/* Line Edit */
QLineEdit, QLineEdit:focus, QLineEdit:disabled {
    background: #F0F0F5;
    border: 2px solid #C0C0C8;
    border-radius: 5px;
    padding: 5px 8px;
    font-size: 16px;
    color: #212126;
}
QLineEdit:focus {
    border-color: #4D73F2;
}
QLineEdit:disabled {
    background: #E8E8ED;
    color: #A6A6B3;
}

/* Combo Box */
QComboBox, QComboBox:focus {
    background: #F0F0F5;
    border: 2px solid #C0C0C8;
    border-radius: 5px;
    padding: 5px 8px;
    font-size: 16px;
    color: #212126;
    min-height: 20px;
}
QComboBox:hover {
    border-color: #4D73F2;
}
QComboBox QAbstractItemView {
    background: #FFFFFF;
    border: 2px solid #C0C0C8;
    border-radius: 4px;
    font-size: 16px;
    color: #212126;
    outline: none;
    padding: 2px;
    selection-background-color: rgba(77, 115, 242, 0.20);
    selection-color: #212126;
}
QComboBox QAbstractItemView::item {
    padding: 5px 8px;
    min-height: 26px;
    border: none;
    background: #FFFFFF;
    color: #212126;
}
QComboBox QAbstractItemView::item:selected {
    background: rgba(77, 115, 242, 0.20);
    color: #212126;
}
QComboBox QAbstractItemView::item:hover {
    background: rgba(77, 115, 242, 0.15);
    color: #212126;
}
QComboBox QAbstractItemView::viewport {
    background: #FFFFFF;
}
QComboBox::popup {
    background: #FFFFFF;
    border: 2px solid #C0C0C8;
}

/* Slider — ImGui GrabRounding=6, GrabMinSize=12, ACCENT=#4D73F2 */
QSlider::groove:horizontal {
    height: 6px;
    background: #E8E8ED;
    border-radius: 3px;
}
QSlider::handle:horizontal {
    width: 14px;
    margin: -4px 0;
    background: #4D73F2;
    border-radius: 7px;
}
QSlider::sub-page:horizontal {
    background: #4D73F2;
    border-radius: 3px;
}

/* CheckBox / RadioButton */
QCheckBox {
    font-size: 16px;
    color: #212126;
    background: transparent;
    spacing: 6px;
}
QRadioButton {
    font-size: 16px;
    color: #666673;
    background: transparent;
    spacing: 6px;
}

/* Scroll Bar — ImGui ScrollbarSize=14 */
QScrollBar:vertical {
    background: #F5F5FA;
    width: 14px;
    border-radius: 7px;
}

QScrollBar::handle:vertical {
    background: #D0D0D8;
    border-radius: 7px;
    min-height: 30px;
}

QScrollBar::handle:vertical:hover {
    background: #B0B0BE;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}

/* ToolTip */
QToolTip {
    background-color: #FFFFFF;
    color: #212126;
    border: 1px solid #C0C0C8;
    border-radius: 4px;
    padding: 6px 10px;
    font-size: 13px;
}

/* Menu */
QMenu {
    background-color: #FFFFFF;
    border: 1px solid #C0C0C8;
    border-radius: 4px;
    padding: 4px 0;
    font-size: 14px;
    color: #212126;
}
QMenu::item {
    padding: 6px 24px 6px 12px;
    background: #FFFFFF;
    color: #212126;
}
QMenu::item:selected {
    background: rgba(77, 115, 242, 0.12);
    color: #212126;
}
QMenu::separator {
    height: 1px;
    background: #E8E8ED;
    margin: 4px 8px;
}

/* Dialog */
QDialog {
    background-color: #FFFFFF;
}
)";

int main(int argc, char *argv[])
{
    // Single instance check
    g_hMutex = CreateMutexW(nullptr, FALSE, L"AisenX_Mutex_v3");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // 查找主窗口（使用完整的窗口标题，避免误找悬浮窗）
        HWND hWnd = FindWindowW(nullptr, L"AisenX v2.3.3");
        if (!hWnd) {
            // 备用方案：尝试查找包含 "AisenX" 的窗口
            hWnd = FindWindowW(nullptr, L"AisenX");
        }
        if (hWnd) {
            // 将窗口激活到前台
            ShowWindow(hWnd, SW_RESTORE);  // 如果最小化了，先恢复
            SetForegroundWindow(hWnd);     // 激活到前台
            BringWindowToTop(hWnd);        // 确保在最顶层

            COPYDATASTRUCT cds;
            cds.dwData = 0x4153454E;
            cds.cbData = 0;
            cds.lpData = nullptr;
            SendMessageW(hWnd, WM_COPYDATA, 0, (LPARAM)&cds);
        }
        if (g_hMutex) { CloseHandle(g_hMutex); g_hMutex = nullptr; }
        return 0;
    }

    SetProcessDPIAware();

    QApplication app(argc, argv);
    app.setApplicationName("AisenX");
    app.setApplicationVersion(APP_VERSION);
    app.setStyleSheet(THEME_QSS);

    // Load config first
    LoadConfig(g_Config);
    LoadScripts(g_Config);
    g_GlobalEnabledAtomic.store(g_Config.globalEnabled);

    // Show hardware check dialog FIRST
    bool userCancelled = false;
    {
        HardwareCheckDialog hwDialog;
        hwDialog.exec();
        userCancelled = hwDialog.isUserCancelled();
    }

    // If user closed the dialog, exit
    if (userCancelled) {
        if (g_hMutex) { CloseHandle(g_hMutex); g_hMutex = nullptr; }
        return 0;
    }

    // Create and show main window after dialog closes
    MainWindow w;
    w.resize(1275, 800);

    // Show main window
    w.show();
    w.raise();
    w.activateWindow();

    // 启动时检查 onnxruntime.dll（一次性）
    {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir(exePath);
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);
        if (GetFileAttributesW((exeDir + L"onnxruntime.dll").c_str()) == INVALID_FILE_ATTRIBUTES) {
            QTimer::singleShot(1500, []() {
                QMessageBox::warning(nullptr,
                    QString::fromUtf8("AisenX - 提示"),
                    QString::fromUtf8(
                        "未检测到 onnxruntime.dll 文件，目标识别相关功能可能无法正常使用！\n\n"
                        "如需使用 YOLO 目标识别功能，请将 onnxruntime.dll 放到软件同目录下，然后重启软件。"),
                    QMessageBox::Ok);
            });
        }
    }

    int ret = app.exec();

    if (g_hMutex) { CloseHandle(g_hMutex); g_hMutex = nullptr; }

    return ret;
}
