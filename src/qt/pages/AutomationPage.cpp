#include "AutomationPage.h"
#include "FeaturePanelWidget.h"
#include "DelaySliderWidget.h"
#include "ToggleSwitch.h"
#include "HotkeyCaptureButton.h"
#include "CustomSpinBox.h"
#include "NoWheelSlider.h"
#include "globals_qt.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QComboBox>
#include <QSlider>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>

static NoWheelFilter* s_wheelFilter = nullptr;
#include <QAbstractItemView>

// Helper: make QComboBox popup fully opaque
static void fixComboPopup(QComboBox *combo) {
    QPalette pal = combo->palette();
    pal.setColor(QPalette::Base, QColor("#FFFFFF"));
    pal.setColor(QPalette::Text, QColor("#212126"));
    pal.setColor(QPalette::Highlight, QColor(77, 115, 242, 51));
    pal.setColor(QPalette::HighlightedText, QColor("#212126"));
    combo->setPalette(pal);
    QAbstractItemView *view = combo->view();
    view->setAutoFillBackground(false);
    view->setPalette(pal);
    view->setStyleSheet(
        "QAbstractItemView { background: #FFFFFF; border: 2px solid #C0C0C8; border-radius: 4px; }"
        "QAbstractItemView::item { padding: 5px 8px; min-height: 26px; background: #FFFFFF; color: #212126; }"
        "QAbstractItemView::item:selected { background: rgba(77, 115, 242, 0.20); color: #212126; }"
        "QAbstractItemView::item:hover { background: rgba(77, 115, 242, 0.15); color: #212126; }"
    );
}
#include <QDir>
#include <QTimer>

AutomationPage::AutomationPage(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet("background: #F7F7FA;");
    setupUi();

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &AutomationPage::refreshState);
    timer->start(200);
}

static QLabel* makeAccentLabel(const QString &text)
{
    auto *lbl = new QLabel(text);
    lbl->setStyleSheet("font-size: 16px; font-weight: 600; color: #4D73F2; background: transparent;");
    return lbl;
}

static QLabel* makeLabel(const QString &text, const QString &color = "#666673")
{
    auto *lbl = new QLabel(text);
    lbl->setStyleSheet(QString("font-size: 16px; color: %1; background: transparent;").arg(color));
    return lbl;
}

static QLabel* makeHintLabel(const QString &text)
{
    auto *lbl = new QLabel(text);
    lbl->setStyleSheet("font-size: 16px; color: #8C8C99; background: transparent;");
    return lbl;
}

void AutomationPage::setupUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(24, 20, 24, 20);
    mainLayout->setSpacing(16);

    // Title
    auto *titleLabel = new QLabel(QString::fromUtf8("自动化"));
    titleLabel->setStyleSheet("font-size: 25px; font-weight: 600; color: #212126;");
    mainLayout->addWidget(titleLabel);

    auto *scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea { background: transparent; border: none; }");

    auto *scrollContent = new QWidget();
    scrollContent->setStyleSheet("background: transparent;");
    auto *scrollLayout = new QVBoxLayout(scrollContent);
    scrollLayout->setContentsMargins(0, 0, 8, 0);
    scrollLayout->setSpacing(12);

    // ===== 自动识别+捕捉 =====
    m_capturePanel = new FeaturePanelWidget(
        QString::fromUtf8("自动识别精灵捕捉"),
        QString::fromUtf8("自动识别目标捕捉+进战斗自动逃跑"));
    m_capturePanel->setEnabled(g_Config.autoCapture.enabled);
    if (!g_Config.autoCapture.hotkey.name.empty())
        m_capturePanel->setHotkeyName(QString::fromStdString(g_Config.autoCapture.hotkey.name));
    m_capturePanel->setTargetHotkey(&g_Config.autoCapture.hotkey);

    connect(m_capturePanel, &FeaturePanelWidget::enabledChanged, this, [this](bool enabled) {
        g_Config.autoCapture.enabled = enabled;
        if (!enabled) {
            StopAutoCapture();
        }
        MarkConfigDirty();
    });
    connect(m_capturePanel, &FeaturePanelWidget::hotkeyCaptured, this, [](const QString &) {
        MarkConfigDirty();
    });

    auto *acContent = new QWidget();
    acContent->setStyleSheet("background: transparent;");
    auto *acLayout = new QVBoxLayout(acContent);
    acLayout->setSpacing(8);

    // Model combo
    auto *modelRow = new QHBoxLayout();
    modelRow->setSpacing(8);
    modelRow->addWidget(makeLabel(QString::fromUtf8("精灵模型")));
    m_acModelCombo = new QComboBox();
    m_acModelCombo->setFixedWidth(180);
    m_acModelCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    fixComboPopup(m_acModelCombo);
    // Scan for models
    {
        QString autoPath = QCoreApplication::applicationDirPath() + "/auto/models/";
        QDir dir(autoPath);
        if (dir.exists()) {
            QStringList filters;
            filters << "*.aism" << "*.onnx";
            for (const auto &entry : dir.entryList(filters, QDir::Files)) {
                m_acModelCombo->addItem(entry);
            }
        }
        if (m_acModelCombo->count() == 0)
            m_acModelCombo->addItem(QString::fromUtf8("(无模型)"));
        // Select current model
        QString curModel = QString::fromStdString(g_Config.autoCapture.spiritModel);
        int idx = m_acModelCombo->findText(curModel);
        if (idx >= 0) m_acModelCombo->setCurrentIndex(idx);
    }
    connect(m_acModelCombo, &QComboBox::currentTextChanged, this, [](const QString &t) {
        g_Config.autoCapture.spiritModel = t.toStdString();
        MarkConfigDirty();
    });
    modelRow->addWidget(m_acModelCombo);
    modelRow->addStretch();
    acLayout->addLayout(modelRow);

    // Detection section
    acLayout->addWidget(makeAccentLabel(QString::fromUtf8("精灵检测")));

    // 置信度
    m_acConfDelay = new DelaySliderWidget(QString::fromUtf8("置信度"), (int)(g_Config.autoCapture.spiritConfThreshold * 100), 10, 95, "%");
    acLayout->addWidget(m_acConfDelay);
    connect(m_acConfDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.autoCapture.spiritConfThreshold = v / 100.0f; MarkConfigDirty(); });

    // NMS阈值
    m_acNmsDelay = new DelaySliderWidget(QString::fromUtf8("NMS阈值"), (int)(g_Config.autoCapture.spiritNmsThreshold * 100), 10, 90, "%");
    acLayout->addWidget(m_acNmsDelay);
    connect(m_acNmsDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.autoCapture.spiritNmsThreshold = v / 100.0f; MarkConfigDirty(); });

    acLayout->addSpacing(4);
    acLayout->addWidget(makeAccentLabel(QString::fromUtf8("分辨率与移动参数")));

    // Resolution
    auto *resRow = new QHBoxLayout();
    resRow->setSpacing(8);
    resRow->addWidget(makeLabel(QString::fromUtf8("分辨率")));
    m_acResCombo = new QComboBox();
    m_acResCombo->addItems({QString::fromUtf8("1920×1080"), QString::fromUtf8("2560×1440"), QString::fromUtf8("1600×900")});
    m_acResCombo->setFixedWidth(160);
    fixComboPopup(m_acResCombo);
    m_acResCombo->setCurrentIndex(g_Config.autoCapture.resolution);
    m_acResCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    connect(m_acResCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [](int idx) {
        int prevRes = g_Config.autoCapture.resolution;
        g_Config.autoCapture.resolution = idx;
        // 切换分辨率时自动更新瞄准速度 (与ImGui版本一致)
        if (prevRes != idx) {
            static const int moveDurByRes[] = { 20, 10, 30 }; // 1080, 1440, 900
            g_Config.autoCapture.moveDuration = moveDurByRes[idx];
        }
        MarkConfigDirty();
    });
    resRow->addWidget(m_acResCombo);
    resRow->addStretch();
    acLayout->addLayout(resRow);

    // Search offset
    auto *searchRow = new QHBoxLayout();
    searchRow->setSpacing(8);
    searchRow->addWidget(makeLabel(QString::fromUtf8("搜索偏移")));
    m_acSearchSpin = new CustomSpinBox(g_Config.autoCapture.searchOffset, -999, 999);
    m_acSearchSpin->setFixedWidth(150);
    connect(m_acSearchSpin, &CustomSpinBox::valueChanged, this, [](int v) {
        g_Config.autoCapture.searchOffset = v;
        MarkConfigDirty();
    });
    searchRow->addWidget(m_acSearchSpin);
    searchRow->addWidget(makeHintLabel(QString::fromUtf8("(-数左移，+数右移)")));
    searchRow->addStretch();
    acLayout->addLayout(searchRow);

    // 瞄准速度
    m_acMoveDurDelay = new DelaySliderWidget(QString::fromUtf8("瞄准速度"), g_Config.autoCapture.moveDuration, 5, 100);
    acLayout->addWidget(m_acMoveDurDelay);
    connect(m_acMoveDurDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.autoCapture.moveDuration = v; MarkConfigDirty(); });

    m_capturePanel->contentArea()->setLayout(new QVBoxLayout());
    m_capturePanel->contentArea()->layout()->setContentsMargins(0, 0, 0, 0);
    m_capturePanel->contentArea()->layout()->addWidget(acContent);
    scrollLayout->addWidget(m_capturePanel);

    m_clearPanel = new FeaturePanelWidget(
        QString::fromUtf8("S3赛季-自动清理四叶草绘本"),
        QString::fromUtf8("自动清理四叶草绘本+异色识别提醒"));
    m_clearPanel->setEnabled(g_Config.autoClearBox.enabled);
    if (!g_Config.autoClearBox.hotkey.name.empty())
        m_clearPanel->setHotkeyName(QString::fromStdString(g_Config.autoClearBox.hotkey.name));
    m_clearPanel->setTargetHotkey(&g_Config.autoClearBox.hotkey);

    connect(m_clearPanel, &FeaturePanelWidget::enabledChanged, this, [this](bool enabled) {
        g_Config.autoClearBox.enabled = enabled;
        if (!enabled) {
            StopAutoClearBox();
        }
        MarkConfigDirty();
    });
    connect(m_clearPanel, &FeaturePanelWidget::hotkeyCaptured, this, [](const QString &) {
        MarkConfigDirty();
    });

    auto *cbContent = new QWidget();
    cbContent->setStyleSheet("background: transparent;");
    auto *cbLayout = new QVBoxLayout(cbContent);
    cbLayout->setSpacing(8);

    // 聚能开关
    auto *juNengRow = new QHBoxLayout();
    juNengRow->setSpacing(8);
    juNengRow->addWidget(makeLabel(QString::fromUtf8("聚能")));
    m_cbJuNengToggle = new ToggleSwitch();
    m_cbJuNengToggle->setCheckedState(g_Config.autoClearBox.juNeng);
    connect(m_cbJuNengToggle, &ToggleSwitch::toggled, this, [](bool checked) {
        g_Config.autoClearBox.juNeng = checked;
        MarkConfigDirty();
    });
    juNengRow->addWidget(m_cbJuNengToggle);
    juNengRow->addStretch();
    cbLayout->addLayout(juNengRow);

    // 分辨率
    auto *cbResRow = new QHBoxLayout();
    cbResRow->setSpacing(8);
    cbResRow->addWidget(makeLabel(QString::fromUtf8("分辨率")));
    m_cbResCombo = new QComboBox();
    m_cbResCombo->addItems({QString::fromUtf8("1920×1080"), QString::fromUtf8("2560×1440"), QString::fromUtf8("1600×900")});
    m_cbResCombo->setFixedWidth(130);
    fixComboPopup(m_cbResCombo);
    m_cbResCombo->setCurrentIndex(g_Config.autoClearBox.resolution);
    m_cbResCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    connect(m_cbResCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [](int idx) {
        int prevRes = g_Config.autoClearBox.resolution;
        g_Config.autoClearBox.resolution = idx;
        if (prevRes != idx) {
            static const int cbMoveDurByRes[] = { 20, 10, 25 };
            g_Config.autoClearBox.moveDuration = cbMoveDurByRes[idx];
        }
        MarkConfigDirty();
    });
    cbResRow->addWidget(m_cbResCombo);
    cbResRow->addStretch();
    cbLayout->addLayout(cbResRow);

    // 瞄准速度
    m_cbMoveDurDelay = new DelaySliderWidget(QString::fromUtf8("瞄准速度"), g_Config.autoClearBox.moveDuration, 5, 100, "ms");
    cbLayout->addWidget(m_cbMoveDurDelay);
    connect(m_cbMoveDurDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.autoClearBox.moveDuration = v; MarkConfigDirty(); });

    // 搜索偏移
    auto *cbSearchRow = new QHBoxLayout();
    cbSearchRow->setSpacing(8);
    cbSearchRow->addWidget(makeLabel(QString::fromUtf8("搜索偏移")));
    m_cbSearchSpin = new CustomSpinBox(g_Config.autoClearBox.cruiseOffset, -999, 999);
    m_cbSearchSpin->setFixedWidth(130);
    connect(m_cbSearchSpin, &CustomSpinBox::valueChanged, this, [](int v) {
        g_Config.autoClearBox.cruiseOffset = v;
        MarkConfigDirty();
    });
    cbSearchRow->addWidget(m_cbSearchSpin);
    cbSearchRow->addWidget(makeHintLabel(QString::fromUtf8("(-数左移，+数右移)")));
    cbSearchRow->addStretch();
    cbLayout->addLayout(cbSearchRow);

    // 精灵位
    auto *spiritRow = new QHBoxLayout();
    spiritRow->setSpacing(8);
    spiritRow->addWidget(makeLabel(QString::fromUtf8("精灵位")));
    m_cbSpiritCombo = new QComboBox();
    m_cbSpiritCombo->addItems({"1", "2", "3", "4", "5", "6"});
    m_cbSpiritCombo->setCurrentIndex(g_Config.autoClearBox.spiritSlot - 1);
    m_cbSpiritCombo->setFixedWidth(80);
    m_cbSpiritCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    fixComboPopup(m_cbSpiritCombo);
    connect(m_cbSpiritCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [](int idx) {
        g_Config.autoClearBox.spiritSlot = idx + 1;
        MarkConfigDirty();
    });
    spiritRow->addWidget(m_cbSpiritCombo);
    spiritRow->addStretch();
    cbLayout->addLayout(spiritRow);

    // 技能位
    auto *skillRow = new QHBoxLayout();
    skillRow->setSpacing(8);
    skillRow->addWidget(makeLabel(QString::fromUtf8("技能位")));
    m_cbSkillCombo = new QComboBox();
    m_cbSkillCombo->addItems({"1", "2", "3", "4"});
    m_cbSkillCombo->setCurrentIndex(g_Config.autoClearBox.skillSlot - 1);
    m_cbSkillCombo->setFixedWidth(60);
    m_cbSkillCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    fixComboPopup(m_cbSkillCombo);
    connect(m_cbSkillCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [](int idx) {
        g_Config.autoClearBox.skillSlot = idx + 1;
        MarkConfigDirty();
    });
    skillRow->addWidget(m_cbSkillCombo);
    skillRow->addStretch();
    cbLayout->addLayout(skillRow);

    // 技能后延迟
    auto *skillWaitRow = new QHBoxLayout();
    skillWaitRow->setSpacing(8);
    skillWaitRow->addWidget(makeLabel(QString::fromUtf8("技能后延迟")));
    m_cbSkillWaitSpin = new CustomSpinBox(g_Config.autoClearBox.skillWaitMs / 1000, 1, 60);
    m_cbSkillWaitSpin->setFixedWidth(100);
    connect(m_cbSkillWaitSpin, &CustomSpinBox::valueChanged, this, [](int v) {
        g_Config.autoClearBox.skillWaitMs = v * 1000;
        MarkConfigDirty();
    });
    skillWaitRow->addWidget(m_cbSkillWaitSpin);
    skillWaitRow->addWidget(makeHintLabel(QString::fromUtf8("秒")));
    skillWaitRow->addStretch();
    cbLayout->addLayout(skillWaitRow);

    // 捕捉后延迟
    auto *captureWaitRow = new QHBoxLayout();
    captureWaitRow->setSpacing(8);
    captureWaitRow->addWidget(makeLabel(QString::fromUtf8("捕捉后延迟")));
    m_cbCaptureWaitSpin = new CustomSpinBox(g_Config.autoClearBox.captureWaitMs / 1000, 1, 60);
    m_cbCaptureWaitSpin->setFixedWidth(100);
    connect(m_cbCaptureWaitSpin, &CustomSpinBox::valueChanged, this, [](int v) {
        g_Config.autoClearBox.captureWaitMs = v * 1000;
        MarkConfigDirty();
    });
    captureWaitRow->addWidget(m_cbCaptureWaitSpin);
    captureWaitRow->addWidget(makeHintLabel(QString::fromUtf8("秒")));
    captureWaitRow->addStretch();
    cbLayout->addLayout(captureWaitRow);

    // 丢失恢复次数
    auto *recoverRow = new QHBoxLayout();
    recoverRow->setSpacing(8);
    recoverRow->addWidget(makeLabel(QString::fromUtf8("丢失恢复次数")));
    m_cbRecoverSpin = new CustomSpinBox(g_Config.autoClearBox.alignRecoverIter, 0, 20);
    m_cbRecoverSpin->setFixedWidth(100);
    connect(m_cbRecoverSpin, &CustomSpinBox::valueChanged, this, [](int v) {
        g_Config.autoClearBox.alignRecoverIter = v;
        MarkConfigDirty();
    });
    recoverRow->addWidget(m_cbRecoverSpin);
    recoverRow->addWidget(makeHintLabel(QString::fromUtf8("(0=禁用)")));
    recoverRow->addStretch();
    cbLayout->addLayout(recoverRow);

    // 恢复步幅倍率
    auto *mulRow = new QHBoxLayout();
    mulRow->setSpacing(8);
    mulRow->addWidget(makeLabel(QString::fromUtf8("恢复步幅倍率")));
    m_cbRecoverMulSpin = new CustomSpinBox(g_Config.autoClearBox.alignRecoverStepMul, 1, 5);
    m_cbRecoverMulSpin->setFixedWidth(80);
    connect(m_cbRecoverMulSpin, &CustomSpinBox::valueChanged, this, [](int v) {
        g_Config.autoClearBox.alignRecoverStepMul = v;
        MarkConfigDirty();
    });
    mulRow->addWidget(m_cbRecoverMulSpin);
    mulRow->addStretch();
    cbLayout->addLayout(mulRow);

    // 对准阈值
    auto *alignRow = new QHBoxLayout();
    alignRow->setSpacing(8);
    alignRow->addWidget(makeLabel(QString::fromUtf8("对准阈值")));
    m_cbAlignSpin = new CustomSpinBox(g_Config.autoClearBox.alignThreshold, 5, 200);
    m_cbAlignSpin->setFixedWidth(100);
    connect(m_cbAlignSpin, &CustomSpinBox::valueChanged, this, [](int v) {
        g_Config.autoClearBox.alignThreshold = v;
        MarkConfigDirty();
    });
    alignRow->addWidget(m_cbAlignSpin);
    alignRow->addWidget(makeHintLabel(QString::fromUtf8("px(1K基准)")));
    alignRow->addStretch();
    cbLayout->addLayout(alignRow);

    // 巡航旋转角度
    auto *rotateRow = new QHBoxLayout();
    rotateRow->setSpacing(8);
    rotateRow->addWidget(makeLabel(QString::fromUtf8("巡航旋转角度")));
    m_cbRotateSpin = new CustomSpinBox(g_Config.autoClearBox.rotateAngle, 0, 5000);
    m_cbRotateSpin->setFixedWidth(120);
    connect(m_cbRotateSpin, &CustomSpinBox::valueChanged, this, [](int v) {
        g_Config.autoClearBox.rotateAngle = v;
        MarkConfigDirty();
    });
    rotateRow->addWidget(m_cbRotateSpin);
    rotateRow->addWidget(makeHintLabel(QString::fromUtf8("(0=自动)")));
    rotateRow->addStretch();
    cbLayout->addLayout(rotateRow);

    // GPU推理
    auto *gpuRow = new QHBoxLayout();
    gpuRow->setSpacing(8);
    gpuRow->addWidget(makeLabel(QString::fromUtf8("GPU推理(需onnxruntime_gpu.dll)")));
    m_cbGpuToggle = new ToggleSwitch();
    m_cbGpuToggle->setChecked(g_Config.autoClearBox.useGpu);
    connect(m_cbGpuToggle, &ToggleSwitch::toggled, this, [](bool checked) {
        g_Config.autoClearBox.useGpu = checked;
        MarkConfigDirty();
    });
    gpuRow->addWidget(m_cbGpuToggle);
    gpuRow->addStretch();
    cbLayout->addLayout(gpuRow);

    m_clearPanel->contentArea()->setLayout(new QVBoxLayout());
    m_clearPanel->contentArea()->layout()->setContentsMargins(0, 0, 0, 0);
    m_clearPanel->contentArea()->layout()->addWidget(cbContent);
    scrollLayout->addWidget(m_clearPanel);

    scrollLayout->addStretch();
    scrollArea->setWidget(scrollContent);
    mainLayout->addWidget(scrollArea, 1);
}

void AutomationPage::refreshState()
{
    if (m_refreshing) return;
    m_refreshing = true;

    // Sync running states FIRST (before enabled, so enabled doesn't override)
    m_capturePanel->setRunning(s_AutoCaptureRunning.load());
    m_clearPanel->setRunning(s_AutoClearBoxRunning.load());

    m_capturePanel->setEnabled(g_Config.autoCapture.enabled);
    m_clearPanel->setEnabled(g_Config.autoClearBox.enabled);

    m_refreshing = false;
}
