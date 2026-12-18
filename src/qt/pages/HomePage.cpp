// HomePage.cpp — 与 FeaturePanelWidget 风格一致

#include "HomePage.h"
#include "HotkeyCaptureButton.h"
#include "globals_qt.h"
#include "version.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>

HomePage::HomePage(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet("background: #F7F7FA;");
    setupUi();

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &HomePage::refreshState);
    timer->start(200);
}

void HomePage::setupUi()
{
    auto *rootLayout = new QHBoxLayout(this);
    rootLayout->setContentsMargins(24, 20, 24, 20);
    rootLayout->setSpacing(20);

    // ===== 左栏：全局控制 =====
    auto *leftPanel = new QWidget();
    leftPanel->setStyleSheet("background: transparent;");
    auto *left = new QVBoxLayout(leftPanel);
    left->setContentsMargins(0, 0, 0, 0);
    left->setSpacing(16);

    // 标题
    auto *controlTitle = new QLabel(QString::fromUtf8("全局控制"));
    controlTitle->setStyleSheet("font-size: 25px; font-weight: 600; color: #212126; background: transparent; border: none;");
    left->addWidget(controlTitle);

    // 全局开关卡片
    {
        auto *card = new QFrame();
        card->setStyleSheet("QFrame { background: #FFFFFF; border: 1px solid #E8E8ED; border-radius: 8px; }");
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        auto *row = new QHBoxLayout();
        row->setSpacing(10);

        auto *label = new QLabel(QString::fromUtf8("全局开关"));
        label->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; border: none;");
        row->addWidget(label);
        row->addStretch();

        m_globalToggleBtn = new QPushButton();
        m_globalToggleBtn->setFixedSize(80, 28);
        m_globalToggleBtn->setCursor(Qt::PointingHandCursor);
        connect(m_globalToggleBtn, &QPushButton::clicked, this, [this]() {
            g_Config.globalEnabled = !g_Config.globalEnabled;
            g_GlobalEnabledAtomic.store(g_Config.globalEnabled);
            if (!g_Config.globalEnabled) StopAllScripts();
            UpdateIconsForGlobalState(g_Config.globalEnabled);
            SaveConfig(g_Config);
            refreshState();
        });
        row->addWidget(m_globalToggleBtn);
        cardLayout->addLayout(row);

        left->addWidget(card);
    }

    // 开关热键卡片
    {
        auto *card = new QFrame();
        card->setStyleSheet("QFrame { background: #FFFFFF; border: 1px solid #E8E8ED; border-radius: 8px; }");
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        auto *row = new QHBoxLayout();
        row->setSpacing(10);

        auto *label = new QLabel(QString::fromUtf8("开关热键"));
        label->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; border: none;");
        row->addWidget(label);
        row->addStretch();

        m_globalHotkeyBtn = new HotkeyCaptureButton();
        m_globalHotkeyBtn->setTargetHotkey(&g_Config.globalToggleHotkey);
        connect(m_globalHotkeyBtn, &HotkeyCaptureButton::hotkeyCaptured, this, [](const QString &) {
            MarkConfigDirty();
        });
        row->addWidget(m_globalHotkeyBtn);
        cardLayout->addLayout(row);

        left->addWidget(card);
    }

    // 输入模式卡片
    {
        auto *card = new QFrame();
        card->setStyleSheet("QFrame { background: #FFFFFF; border: 1px solid #E8E8ED; border-radius: 8px; }");
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        auto *row = new QHBoxLayout();
        row->setSpacing(10);

        auto *label = new QLabel(QString::fromUtf8("输入模式"));
        label->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; border: none;");
        row->addWidget(label);
        row->addStretch();

        m_inputModeBtn = new QPushButton();
        m_inputModeBtn->setFixedWidth(175);
        m_inputModeBtn->setFixedHeight(28);
        m_inputModeBtn->setCursor(Qt::ArrowCursor);
        row->addWidget(m_inputModeBtn);
        cardLayout->addLayout(row);

        left->addWidget(card);
    }

    // 硬件状态卡片
    {
        auto *card = new QFrame();
        card->setStyleSheet("QFrame { background: #FFFFFF; border: 1px solid #E8E8ED; border-radius: 8px; }");
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        auto *row = new QHBoxLayout();
        row->setSpacing(10);

        auto *label = new QLabel(QString::fromUtf8("硬件状态"));
        label->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; border: none;");
        row->addWidget(label);
        row->addStretch();

        m_hwStatusLabel = new QLabel();
        m_hwStatusLabel->setStyleSheet("font-size: 16px; background: transparent; border: none;");
        row->addWidget(m_hwStatusLabel);
        cardLayout->addLayout(row);

        left->addWidget(card);
    }

    // 目标识别状态卡片（暂时隐藏，后续恢复）
    {
        auto *card = new QFrame();
        card->setVisible(false);
        card->setStyleSheet("QFrame { background: #FFFFFF; border: 1px solid #E8E8ED; border-radius: 8px; }");
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        auto *row = new QHBoxLayout();
        row->setSpacing(10);

        auto *label = new QLabel(QString::fromUtf8("目标识别"));
        label->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; border: none;");
        row->addWidget(label);
        row->addStretch();

        // 检查 onnxruntime.dll 是否存在
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir(exePath);
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);
        bool hasOnnx = (GetFileAttributesW((exeDir + L"onnxruntime.dll").c_str()) != INVALID_FILE_ATTRIBUTES);

        auto *detLabel = new QLabel();
        detLabel->setStyleSheet("font-size: 16px; background: transparent; border: none;");
        if (hasOnnx) {
            detLabel->setText(QString::fromUtf8("✅ 已就绪（YOLO推理可用）"));
            detLabel->setStyleSheet("font-size: 16px; color: #28B366; font-weight: 600; background: transparent; border: none;");
        } else {
            detLabel->setText(QString::fromUtf8("❌ 缺少 onnxruntime.dll"));
            detLabel->setStyleSheet("font-size: 16px; color: #E64040; font-weight: 600; background: transparent; border: none;");
        }
        row->addWidget(detLabel);
        cardLayout->addLayout(row);

        // 提示信息
        if (!hasOnnx) {
            auto *hint = new QLabel(QString::fromUtf8("缺少该DLL将导致自动捕捉、自动清童话绿球等AI功能不可用，其他功能不受影响。请将 onnxruntime.dll 放到软件同目录下。"));
            hint->setWordWrap(true);
            hint->setStyleSheet("font-size: 12px; color: #999; background: transparent; border: none;");
            cardLayout->addWidget(hint);
        }

        left->addWidget(card);
    }

    left->addStretch();

    // 版本信息
    auto *verLabel = new QLabel(QString::fromUtf8("AisenX v") + APP_VERSION);
    verLabel->setStyleSheet("font-size: 16px; color: #A6A6B3; background: transparent; border: none;");
    left->addWidget(verLabel);

    rootLayout->addWidget(leftPanel, 1);

    refreshState();
}

void HomePage::refreshState()
{
    bool enabled = g_Config.globalEnabled;
    bool hwDetected = g_HardwareDetected.load();

    // 更新全局开关按钮 - 与 FeaturePanelWidget 风格一致
    m_globalToggleBtn->setText(enabled
        ? QString::fromUtf8("已启用")
        : QString::fromUtf8("已关闭"));
    m_globalToggleBtn->setStyleSheet(enabled
        ? "QPushButton { background: #29B366; color: white; border: none; "
          "border-radius: 7px; font-size: 16px; font-weight: 600; }"
          "QPushButton:hover { background: #2BB86A; }"
        : "QPushButton { background: #B33232; color: white; border: none; "
          "border-radius: 7px; font-size: 16px; font-weight: 600; }"
          "QPushButton:hover { background: #C83C3C; }"
    );

    // 更新热键
    if (!g_Config.globalToggleHotkey.name.empty()) {
        m_globalHotkeyBtn->setHotkeyName(QString::fromStdString(g_Config.globalToggleHotkey.name));
    }

    // 更新硬件状态
    if (hwDetected) {
        m_hwStatusLabel->setText(QString::fromUtf8("已接入配套HID硬件"));
        m_hwStatusLabel->setStyleSheet("font-size: 16px; color: #28B366; font-weight: 600; background: transparent; border: none;");
    } else {
        m_hwStatusLabel->setText(QString::fromUtf8("未检测到配套HID硬件"));
        m_hwStatusLabel->setStyleSheet("font-size: 16px; color: #E64040; font-weight: 600; background: transparent; border: none;");
    }

    // 更新输入模式
    if (hwDetected) {
        m_inputModeBtn->setText(QString::fromUtf8("配套HID硬件已启用"));
        m_inputModeBtn->setStyleSheet(
            "QPushButton { background: rgba(51,179,102,1.0); color: white; border: none; "
            "border-radius: 5px; font-size: 16px; font-weight: 600; }");
    } else {
        m_inputModeBtn->setText(QString::fromUtf8("未检测到配套HID硬件"));
        m_inputModeBtn->setStyleSheet(
            "QPushButton { background: rgba(89,89,97,1.0); color: rgba(191,191,199,1.0); border: none; "
            "border-radius: 5px; font-size: 16px; font-weight: 600; }");
    }
}
