#include "ConfigPage.h"
#include "FeaturePanelWidget.h"
#include "DelaySliderWidget.h"
#include "HotkeyCaptureButton.h"
#include "ToggleSwitch.h"
#include "globals_qt.h"

#include <QVBoxLayout>
#include <QScrollArea>
#include <QComboBox>
#include <QRadioButton>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QPalette>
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

// Helper: make QLineEdit with gray background
static QLineEdit* makeGrayLineEdit(const QString &text, int width = 0) {
    auto *edit = new QLineEdit(text);
    if (width > 0) edit->setFixedWidth(width);
    edit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 5px 8px; font-size: 16px; color: #212126; }"
    );
    return edit;
}

// Helper: join vector<string> with comma
static std::string joinKeys(const std::vector<std::string>& keys) {
    std::string r;
    for (size_t i = 0; i < keys.size(); i++) {
        if (i > 0) r += ",";
        r += keys[i];
    }
    return r;
}

ConfigPage::ConfigPage(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet("background: #F7F7FA;");
    setupUi();

    // Timer to sync UI with g_Config (for external changes from hooks)
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &ConfigPage::refreshState);
    timer->start(200);
}

void ConfigPage::setupUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(24, 20, 24, 20);
    mainLayout->setSpacing(16);

    // Title
    auto *titleLabel = new QLabel(QString::fromUtf8("跑图协助"));
    titleLabel->setStyleSheet("font-size: 25px; font-weight: 600; color: #212126;");
    mainLayout->addWidget(titleLabel);

    // Scroll area for feature panels
    auto *scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea { background: transparent; border: none; }");

    auto *scrollContent = new QWidget();
    scrollContent->setStyleSheet("background: transparent;");
    auto *scrollLayout = new QVBoxLayout(scrollContent);
    scrollLayout->setContentsMargins(0, 0, 8, 0);
    scrollLayout->setSpacing(12);

    scrollLayout->addWidget(createLaunchPanel());
    scrollLayout->addWidget(createThrowPanel());
    scrollLayout->addWidget(createMountPanel());
    scrollLayout->addWidget(createMount2Panel());
    scrollLayout->addWidget(createRecallPanel());
    scrollLayout->addStretch();

    scrollArea->setWidget(scrollContent);
    mainLayout->addWidget(scrollArea, 1);

    refreshState();
}

QWidget *ConfigPage::createLaunchPanel()
{
    m_launchPanel = new FeaturePanelWidget(
        QString::fromUtf8("长按投掷自动切宠"),
        QString::fromUtf8(""));

    m_launchPanel->setEnabled(g_Config.launch.enabled);
    if (!g_Config.launch.hotkey.name.empty())
        m_launchPanel->setHotkeyName(QString::fromStdString(g_Config.launch.hotkey.name));
    m_launchPanel->setTargetHotkey(&g_Config.launch.hotkey);

    connect(m_launchPanel, &FeaturePanelWidget::enabledChanged, this, [](bool enabled) {
        g_Config.launch.enabled = enabled;
        MarkConfigDirty();
    });
    connect(m_launchPanel, &FeaturePanelWidget::hotkeyCaptured, this, [](const QString &) {
        MarkConfigDirty();
    });

    auto *content = new QWidget();
    content->setStyleSheet("background: transparent;");
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(8);

    // Click mode combo
    auto *modeRow = new QHBoxLayout();
    auto *modeLabel = new QLabel(QString::fromUtf8("点击模式"));
    modeLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    modeRow->addWidget(modeLabel);
    m_launchModeCombo = new QComboBox();
    m_launchModeCombo->addItems({QString::fromUtf8("不点击"), QString::fromUtf8("点击")});
    m_launchModeCombo->setFixedWidth(140);
    m_launchModeCombo->setCurrentIndex(g_Config.launch.click);
    m_launchModeCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    fixComboPopup(m_launchModeCombo);
    connect(m_launchModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (m_refreshing) return;
        g_Config.launch.click = idx;
        MarkConfigDirty();
    });
    modeRow->addWidget(m_launchModeCombo);
    modeRow->addStretch();
    layout->addLayout(modeRow);

    // Loop keys input
    auto *loopRow = new QHBoxLayout();
    auto *loopLabel = new QLabel(QString::fromUtf8("循环键位"));
    loopLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    loopRow->addWidget(loopLabel);
    m_launchLoopEdit = new QLineEdit(QString::fromStdString(joinKeys(g_Config.launch.loopKeys)));
    m_launchLoopEdit->setFixedWidth(240);
    m_launchLoopEdit->setPlaceholderText(QString::fromUtf8("例: E,R,T"));
    m_launchLoopEdit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 5px 8px; font-size: 16px; color: #212126; }"
    );
    connect(m_launchLoopEdit, &QLineEdit::editingFinished, this, [this]() {
        if (m_refreshing) return;
        g_Config.launch.loopKeys = SplitString(m_launchLoopEdit->text().toStdString(), ',');
        MarkConfigDirty();
    });
    loopRow->addWidget(m_launchLoopEdit);
    loopRow->addStretch();
    layout->addLayout(loopRow);

    // Delay sliders
    m_launchD1 = new DelaySliderWidget(QString::fromUtf8("延迟1 (D1)"), g_Config.launch.delay1, 0, 5000);
    m_launchD2 = new DelaySliderWidget(QString::fromUtf8("延迟2 (D2)"), g_Config.launch.delay2, 0, 5000);
    m_launchRelease = new DelaySliderWidget(QString::fromUtf8("释放延迟"), g_Config.launch.releaseDelay, 0, 5000);
    m_launchRand = new DelaySliderWidget(QString::fromUtf8("随机范围"), g_Config.launch.randRange, 0, 500);
    layout->addWidget(m_launchD1);
    layout->addWidget(m_launchD2);
    layout->addWidget(m_launchRelease);
    layout->addWidget(m_launchRand);

    connect(m_launchD1, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.launch.delay1 = v; MarkConfigDirty(); });
    connect(m_launchD2, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.launch.delay2 = v; MarkConfigDirty(); });
    connect(m_launchRelease, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.launch.releaseDelay = v; MarkConfigDirty(); });
    connect(m_launchRand, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.launch.randRange = v; MarkConfigDirty(); });

    // Press-E step toggle
    auto *pressERow = new QHBoxLayout();
    pressERow->setSpacing(8);
    auto *pressELabel = new QLabel(QString::fromUtf8("按E步骤"));
    pressELabel->setStyleSheet("font-size: 16px; font-weight: 600; color: #4D73F2; background: transparent;");
    pressERow->addWidget(pressELabel);

    m_launchPressEBtn = new QPushButton(g_Config.launch.pressE
        ? QString::fromUtf8("已开启") : QString::fromUtf8("已关闭"));
    m_launchPressEBtn->setFixedWidth(85);
    m_launchPressEBtn->setStyleSheet(g_Config.launch.pressE
        ? "QPushButton { background: rgba(40,179,102,0.85); color: white; border: none; border-radius: 5px; font-size: 13px; font-weight: 600; padding: 4px 0; }"
        : "QPushButton { background: rgba(128,128,128,0.7); color: white; border: none; border-radius: 5px; font-size: 13px; font-weight: 600; padding: 4px 0; }");
    pressERow->addWidget(m_launchPressEBtn);
    pressERow->addStretch();
    layout->addLayout(pressERow);

    // Press-E sub-delays
    m_launchPressEContainer = new QWidget();
    m_launchPressEContainer->setStyleSheet("background: transparent;");
    auto *pressELayout = new QVBoxLayout(m_launchPressEContainer);
    pressELayout->setContentsMargins(0, 8, 0, 8);
    pressELayout->setSpacing(12);
    m_launchPressEBefore = new DelaySliderWidget(QString::fromUtf8("按前延迟"), g_Config.launch.pressEBeforeDelay, 0, 5000);
    m_launchPressEHold = new DelaySliderWidget(QString::fromUtf8("按住时长"), g_Config.launch.pressEHoldMs, 0, 5000);
    m_launchPressEAfter = new DelaySliderWidget(QString::fromUtf8("按后延迟"), g_Config.launch.pressEAfterDelay, 0, 5000);
    pressELayout->addWidget(m_launchPressEBefore);
    pressELayout->addWidget(m_launchPressEHold);
    pressELayout->addWidget(m_launchPressEAfter);
    m_launchPressEContainer->setVisible(g_Config.launch.pressE);
    m_launchPressEContainer->setMinimumHeight(120);
    m_launchPressEContainer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    layout->addWidget(m_launchPressEContainer);

    connect(m_launchPressEBtn, &QPushButton::clicked, this, [this]() {
        if (m_refreshing) return;
        g_Config.launch.pressE = !g_Config.launch.pressE;
        m_launchPressEContainer->setVisible(g_Config.launch.pressE);
        m_launchPressEBtn->setText(g_Config.launch.pressE
            ? QString::fromUtf8("已开启") : QString::fromUtf8("已关闭"));
        m_launchPressEBtn->setStyleSheet(g_Config.launch.pressE
            ? "QPushButton { background: rgba(40,179,102,0.85); color: white; border: none; border-radius: 5px; font-size: 13px; font-weight: 600; padding: 4px 0; }"
            : "QPushButton { background: rgba(128,128,128,0.7); color: white; border: none; border-radius: 5px; font-size: 13px; font-weight: 600; padding: 4px 0; }");
        // 强制更新展开区域高度
        m_launchPanel->updateExpandHeight();
        MarkConfigDirty();
    });

    connect(m_launchPressEBefore, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.launch.pressEBeforeDelay = v; MarkConfigDirty(); });
    connect(m_launchPressEHold, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.launch.pressEHoldMs = v; MarkConfigDirty(); });
    connect(m_launchPressEAfter, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.launch.pressEAfterDelay = v; MarkConfigDirty(); });

    m_launchPanel->contentArea()->setLayout(new QVBoxLayout());
    m_launchPanel->contentArea()->layout()->setContentsMargins(0, 0, 0, 0);
    m_launchPanel->contentArea()->layout()->addWidget(content);

    return m_launchPanel;
}

QWidget *ConfigPage::createThrowPanel()
{
    m_throwPanel = new FeaturePanelWidget(
        QString::fromUtf8("快捷投掷咕噜球"),
        QString::fromUtf8(""));

    m_throwPanel->setEnabled(g_Config.throwCfg.enabled);
    if (!g_Config.throwCfg.hotkey.name.empty())
        m_throwPanel->setHotkeyName(QString::fromStdString(g_Config.throwCfg.hotkey.name));
    m_throwPanel->setTargetHotkey(&g_Config.throwCfg.hotkey);

    connect(m_throwPanel, &FeaturePanelWidget::enabledChanged, this, [](bool enabled) {
        g_Config.throwCfg.enabled = enabled;
        MarkConfigDirty();
    });
    connect(m_throwPanel, &FeaturePanelWidget::hotkeyCaptured, this, [](const QString &) {
        MarkConfigDirty();
    });

    auto *content = new QWidget();
    content->setStyleSheet("background: transparent;");
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(8);

    m_throwD1 = new DelaySliderWidget(QString::fromUtf8("延迟1 (D1)"), g_Config.throwCfg.delay1, 0, 5000);
    m_throwD2 = new DelaySliderWidget(QString::fromUtf8("延迟2 (D2)"), g_Config.throwCfg.delay2, 0, 5000);
    m_throwD3 = new DelaySliderWidget(QString::fromUtf8("延迟3 (D3)"), g_Config.throwCfg.delay3, 0, 5000);
    m_throwD4 = new DelaySliderWidget(QString::fromUtf8("延迟4 (D4)"), g_Config.throwCfg.delay4, 0, 5000);
    m_throwRand = new DelaySliderWidget(QString::fromUtf8("随机范围"), g_Config.throwCfg.randRange, 0, 500);
    m_throwD5 = new DelaySliderWidget(QString::fromUtf8("点击前延迟 (D5)"), g_Config.throwCfg.delayBeforeClick, 0, 5000);
    layout->addWidget(m_throwD1);
    layout->addWidget(m_throwD2);
    layout->addWidget(m_throwD3);
    layout->addWidget(m_throwD4);
    layout->addWidget(m_throwRand);
    layout->addWidget(m_throwD5);

    connect(m_throwD1, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.throwCfg.delay1 = v; MarkConfigDirty(); });
    connect(m_throwD2, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.throwCfg.delay2 = v; MarkConfigDirty(); });
    connect(m_throwD3, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.throwCfg.delay3 = v; MarkConfigDirty(); });
    connect(m_throwD4, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.throwCfg.delay4 = v; MarkConfigDirty(); });
    connect(m_throwRand, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.throwCfg.randRange = v; MarkConfigDirty(); });
    connect(m_throwD5, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.throwCfg.delayBeforeClick = v; MarkConfigDirty(); });

    m_throwPanel->contentArea()->setLayout(new QVBoxLayout());
    m_throwPanel->contentArea()->layout()->setContentsMargins(0, 0, 0, 0);
    m_throwPanel->contentArea()->layout()->addWidget(content);

    return m_throwPanel;
}

QWidget *ConfigPage::createMountPanel()
{
    m_mountPanel = new FeaturePanelWidget(
        QString::fromUtf8("快速卡同乘切爱分享"),
        QString::fromUtf8(""));

    m_mountPanel->setEnabled(g_Config.mount.enabled);
    if (!g_Config.mount.hotkey.name.empty())
        m_mountPanel->setHotkeyName(QString::fromStdString(g_Config.mount.hotkey.name));
    m_mountPanel->setTargetHotkey(&g_Config.mount.hotkey);

    connect(m_mountPanel, &FeaturePanelWidget::enabledChanged, this, [](bool enabled) {
        g_Config.mount.enabled = enabled;
        MarkConfigDirty();
    });
    connect(m_mountPanel, &FeaturePanelWidget::hotkeyCaptured, this, [](const QString &) {
        MarkConfigDirty();
    });

    auto *content = new QWidget();
    content->setStyleSheet("background: transparent;");
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(8);

    // Order combo
    auto *orderRow = new QHBoxLayout();
    auto *orderLabel = new QLabel(QString::fromUtf8("滚轮顺序"));
    orderLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    orderRow->addWidget(orderLabel);
    m_mountOrderCombo = new QComboBox();
    m_mountOrderCombo->addItems({QString::fromUtf8("滚轮先下后上"), QString::fromUtf8("滚轮先上后下")});
    m_mountOrderCombo->setFixedWidth(140);
    m_mountOrderCombo->setCurrentIndex(g_Config.mount.order - 1);
    m_mountOrderCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    fixComboPopup(m_mountOrderCombo);
    connect(m_mountOrderCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [](int idx) {
        g_Config.mount.order = idx + 1;
        MarkConfigDirty();
    });
    orderRow->addWidget(m_mountOrderCombo);
    orderRow->addStretch();
    layout->addLayout(orderRow);

    // Key inputs
    auto *keyRow = new QHBoxLayout();
    auto *slotLabel = new QLabel(QString::fromUtf8("同乘位"));
    slotLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    keyRow->addWidget(slotLabel);
    m_mountSlotEdit = new QLineEdit(QString::fromStdString(g_Config.mount.slotKey));
    m_mountSlotEdit->setFixedWidth(140);
    m_mountSlotEdit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 5px 8px; font-size: 16px; color: #212126; }"
    );
    connect(m_mountSlotEdit, &QLineEdit::editingFinished, this, [this]() {
        g_Config.mount.slotKey = m_mountSlotEdit->text().toStdString();
        MarkConfigDirty();
    });
    keyRow->addWidget(m_mountSlotEdit);
    keyRow->addStretch();
    layout->addLayout(keyRow);

    // Delay sliders
    m_mountDelay1 = new DelaySliderWidget(QString::fromUtf8("Ctrl+滚轮后延时"), g_Config.mount.delay1, 0, 5000);
    m_mountDelay2 = new DelaySliderWidget(QString::fromUtf8("按键后延时"), g_Config.mount.delay2, 0, 5000);
    m_mountDelay3 = new DelaySliderWidget(QString::fromUtf8("R键后延时"), g_Config.mount.delay3, 0, 5000);
    m_mountCtrlBeforeDelay = new DelaySliderWidget(QString::fromUtf8("按下Ctrl后等待"), g_Config.mount.ctrlBeforeDelay, 0, 5000);
    m_mountWheelAfterDelay = new DelaySliderWidget(QString::fromUtf8("滚轮后等待"), g_Config.mount.wheelAfterDelay, 0, 5000);
    m_mountCtrlAfterDelay = new DelaySliderWidget(QString::fromUtf8("松开Ctrl后等待"), g_Config.mount.ctrlAfterDelay, 0, 5000);
    m_mountSlotKeyHoldMs = new DelaySliderWidget(QString::fromUtf8("按键按住时间"), g_Config.mount.slotKeyHoldMs, 0, 5000);
    m_mountRKeyHoldMs = new DelaySliderWidget(QString::fromUtf8("R键按住时间"), g_Config.mount.rKeyHoldMs, 0, 5000);
    m_mountEndDelay = new DelaySliderWidget(QString::fromUtf8("结束前按1延时"), g_Config.mount.endDelay, 0, 5000);
    m_mountRand = new DelaySliderWidget(QString::fromUtf8("随机范围"), g_Config.mount.randRange, 0, 500);
    layout->addWidget(m_mountDelay1);
    layout->addWidget(m_mountDelay2);
    layout->addWidget(m_mountDelay3);
    layout->addWidget(m_mountCtrlBeforeDelay);
    layout->addWidget(m_mountWheelAfterDelay);
    layout->addWidget(m_mountCtrlAfterDelay);
    layout->addWidget(m_mountSlotKeyHoldMs);
    layout->addWidget(m_mountRKeyHoldMs);
    layout->addWidget(m_mountEndDelay);
    layout->addWidget(m_mountRand);

    connect(m_mountDelay1, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.delay1 = v; MarkConfigDirty(); });
    connect(m_mountDelay2, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.delay2 = v; MarkConfigDirty(); });
    connect(m_mountDelay3, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.delay3 = v; MarkConfigDirty(); });
    connect(m_mountCtrlBeforeDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.ctrlBeforeDelay = v; MarkConfigDirty(); });
    connect(m_mountWheelAfterDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.wheelAfterDelay = v; MarkConfigDirty(); });
    connect(m_mountCtrlAfterDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.ctrlAfterDelay = v; MarkConfigDirty(); });
    connect(m_mountSlotKeyHoldMs, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.slotKeyHoldMs = v; MarkConfigDirty(); });
    connect(m_mountRKeyHoldMs, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.rKeyHoldMs = v; MarkConfigDirty(); });
    connect(m_mountEndDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.endDelay = v; MarkConfigDirty(); });
    connect(m_mountRand, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount.randRange = v; MarkConfigDirty(); });

    m_mountPanel->contentArea()->setLayout(new QVBoxLayout());
    m_mountPanel->contentArea()->layout()->setContentsMargins(0, 0, 0, 0);
    m_mountPanel->contentArea()->layout()->addWidget(content);

    return m_mountPanel;
}

QWidget *ConfigPage::createMount2Panel()
{
    m_mount2Panel = new FeaturePanelWidget(
        QString::fromUtf8("快速卡同乘切爱分享（2）"),
        QString::fromUtf8(""));

    m_mount2Panel->setEnabled(g_Config.mount2.enabled);
    if (!g_Config.mount2.hotkey.name.empty())
        m_mount2Panel->setHotkeyName(QString::fromStdString(g_Config.mount2.hotkey.name));
    m_mount2Panel->setTargetHotkey(&g_Config.mount2.hotkey);

    connect(m_mount2Panel, &FeaturePanelWidget::enabledChanged, this, [](bool enabled) {
        g_Config.mount2.enabled = enabled;
        MarkConfigDirty();
    });
    connect(m_mount2Panel, &FeaturePanelWidget::hotkeyCaptured, this, [](const QString &) {
        MarkConfigDirty();
    });

    auto *content = new QWidget();
    content->setStyleSheet("background: transparent;");
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(8);

    // Order combo
    auto *orderRow = new QHBoxLayout();
    auto *orderLabel = new QLabel(QString::fromUtf8("滚轮顺序"));
    orderLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    orderRow->addWidget(orderLabel);
    m_mount2OrderCombo = new QComboBox();
    m_mount2OrderCombo->addItems({QString::fromUtf8("滚轮先下后上"), QString::fromUtf8("滚轮先上后下")});
    m_mount2OrderCombo->setFixedWidth(140);
    m_mount2OrderCombo->setCurrentIndex(g_Config.mount2.order - 1);
    m_mount2OrderCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    fixComboPopup(m_mount2OrderCombo);
    connect(m_mount2OrderCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [](int idx) {
        g_Config.mount2.order = idx + 1;
        MarkConfigDirty();
    });
    orderRow->addWidget(m_mount2OrderCombo);
    orderRow->addStretch();
    layout->addLayout(orderRow);

    // Key inputs
    auto *keyRow = new QHBoxLayout();
    auto *slotLabel = new QLabel(QString::fromUtf8("同乘位"));
    slotLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    keyRow->addWidget(slotLabel);
    m_mount2SlotEdit = new QLineEdit(QString::fromStdString(g_Config.mount2.slotKey));
    m_mount2SlotEdit->setFixedWidth(140);
    m_mount2SlotEdit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 5px 8px; font-size: 16px; color: #212126; }"
    );
    connect(m_mount2SlotEdit, &QLineEdit::editingFinished, this, [this]() {
        g_Config.mount2.slotKey = m_mount2SlotEdit->text().toStdString();
        MarkConfigDirty();
    });
    keyRow->addWidget(m_mount2SlotEdit);
    keyRow->addStretch();
    layout->addLayout(keyRow);

    // Delay sliders
    m_mount2Delay1 = new DelaySliderWidget(QString::fromUtf8("Ctrl+滚轮后延时"), g_Config.mount2.delay1, 0, 5000);
    m_mount2Delay2 = new DelaySliderWidget(QString::fromUtf8("按键后延时"), g_Config.mount2.delay2, 0, 5000);
    m_mount2Delay3 = new DelaySliderWidget(QString::fromUtf8("R键后延时"), g_Config.mount2.delay3, 0, 5000);
    m_mount2CtrlBeforeDelay = new DelaySliderWidget(QString::fromUtf8("按下Ctrl后等待"), g_Config.mount2.ctrlBeforeDelay, 0, 5000);
    m_mount2WheelAfterDelay = new DelaySliderWidget(QString::fromUtf8("滚轮后等待"), g_Config.mount2.wheelAfterDelay, 0, 5000);
    m_mount2CtrlAfterDelay = new DelaySliderWidget(QString::fromUtf8("松开Ctrl后等待"), g_Config.mount2.ctrlAfterDelay, 0, 5000);
    m_mount2SlotKeyHoldMs = new DelaySliderWidget(QString::fromUtf8("按键按住时间"), g_Config.mount2.slotKeyHoldMs, 0, 5000);
    m_mount2RKeyHoldMs = new DelaySliderWidget(QString::fromUtf8("R键按住时间"), g_Config.mount2.rKeyHoldMs, 0, 5000);
    m_mount2EndDelay = new DelaySliderWidget(QString::fromUtf8("结束前按1延时"), g_Config.mount2.endDelay, 0, 5000);
    m_mount2Rand = new DelaySliderWidget(QString::fromUtf8("随机范围"), g_Config.mount2.randRange, 0, 500);
    layout->addWidget(m_mount2Delay1);
    layout->addWidget(m_mount2Delay2);
    layout->addWidget(m_mount2Delay3);
    layout->addWidget(m_mount2CtrlBeforeDelay);
    layout->addWidget(m_mount2WheelAfterDelay);
    layout->addWidget(m_mount2CtrlAfterDelay);
    layout->addWidget(m_mount2SlotKeyHoldMs);
    layout->addWidget(m_mount2RKeyHoldMs);
    layout->addWidget(m_mount2EndDelay);
    layout->addWidget(m_mount2Rand);

    connect(m_mount2Delay1, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.delay1 = v; MarkConfigDirty(); });
    connect(m_mount2Delay2, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.delay2 = v; MarkConfigDirty(); });
    connect(m_mount2Delay3, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.delay3 = v; MarkConfigDirty(); });
    connect(m_mount2CtrlBeforeDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.ctrlBeforeDelay = v; MarkConfigDirty(); });
    connect(m_mount2WheelAfterDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.wheelAfterDelay = v; MarkConfigDirty(); });
    connect(m_mount2CtrlAfterDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.ctrlAfterDelay = v; MarkConfigDirty(); });
    connect(m_mount2SlotKeyHoldMs, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.slotKeyHoldMs = v; MarkConfigDirty(); });
    connect(m_mount2RKeyHoldMs, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.rKeyHoldMs = v; MarkConfigDirty(); });
    connect(m_mount2EndDelay, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.endDelay = v; MarkConfigDirty(); });
    connect(m_mount2Rand, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.mount2.randRange = v; MarkConfigDirty(); });

    m_mount2Panel->contentArea()->setLayout(new QVBoxLayout());
    m_mount2Panel->contentArea()->layout()->setContentsMargins(0, 0, 0, 0);
    m_mount2Panel->contentArea()->layout()->addWidget(content);

    return m_mount2Panel;
}

QWidget *ConfigPage::createRecallPanel()
{
    m_recallPanel = new FeaturePanelWidget(
        QString::fromUtf8("一键召回出战精灵"),
        QString::fromUtf8(""));

    m_recallPanel->setEnabled(g_Config.recall.enabled);
    if (!g_Config.recall.hotkey.name.empty())
        m_recallPanel->setHotkeyName(QString::fromStdString(g_Config.recall.hotkey.name));
    m_recallPanel->setTargetHotkey(&g_Config.recall.hotkey);

    connect(m_recallPanel, &FeaturePanelWidget::enabledChanged, this, [](bool enabled) {
        g_Config.recall.enabled = enabled;
        MarkConfigDirty();
    });
    connect(m_recallPanel, &FeaturePanelWidget::hotkeyCaptured, this, [](const QString &) {
        MarkConfigDirty();
    });

    auto *content = new QWidget();
    content->setStyleSheet("background: transparent;");
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(8);

    // Mode radio
    auto *modeRow = new QHBoxLayout();
    auto *modeLabel = new QLabel(QString::fromUtf8("模式："));
    modeLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    modeRow->addWidget(modeLabel);
    m_recallMode1 = new QRadioButton("K+Esc");
    m_recallMode2 = new QRadioButton(QString::fromUtf8("循环"));
    m_recallMode1->setChecked(g_Config.recall.mode == 1);
    m_recallMode2->setChecked(g_Config.recall.mode == 2);
    connect(m_recallMode1, &QRadioButton::toggled, this, [](bool checked) {
        if (checked) { g_Config.recall.mode = 1; MarkConfigDirty(); }
    });
    connect(m_recallMode2, &QRadioButton::toggled, this, [](bool checked) {
        if (checked) { g_Config.recall.mode = 2; MarkConfigDirty(); }
    });
    modeRow->addWidget(m_recallMode1);
    modeRow->addWidget(m_recallMode2);
    modeRow->addStretch();
    layout->addLayout(modeRow);

    // 召回键 / 结束键（K+Esc 模式需要）
    auto *keyRow = new QHBoxLayout();
    auto *keyLabel = new QLabel(QString::fromUtf8("召回键:"));
    keyLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    keyRow->addWidget(keyLabel);
    auto *recallKeyEdit = new QLineEdit(QString::fromStdString(g_Config.recall.key));
    recallKeyEdit->setFixedWidth(60);
    recallKeyEdit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 5px 8px; font-size: 16px; color: #212126; }"
    );
    connect(recallKeyEdit, &QLineEdit::editingFinished, this, [recallKeyEdit]() {
        g_Config.recall.key = recallKeyEdit->text().toStdString();
        MarkConfigDirty();
    });
    keyRow->addWidget(recallKeyEdit);

    auto *endLabel = new QLabel(QString::fromUtf8("结束键:"));
    endLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent; margin-left: 12px;");
    keyRow->addWidget(endLabel);
    auto *endKeyEdit = new QLineEdit(QString::fromStdString(g_Config.recall.endKey));
    endKeyEdit->setFixedWidth(60);
    endKeyEdit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 5px 8px; font-size: 16px; color: #212126; }"
    );
    connect(endKeyEdit, &QLineEdit::editingFinished, this, [endKeyEdit]() {
        g_Config.recall.endKey = endKeyEdit->text().toStdString();
        MarkConfigDirty();
    });
    keyRow->addWidget(endKeyEdit);
    keyRow->addStretch();
    layout->addLayout(keyRow);

    // Loop keys input
    auto *loopRow = new QHBoxLayout();
    auto *loopLabel = new QLabel(QString::fromUtf8("循环键位"));
    loopLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    loopRow->addWidget(loopLabel);
    m_recallLoopEdit = new QLineEdit(QString::fromStdString(joinKeys(g_Config.recall.loopKeys)));
    m_recallLoopEdit->setFixedWidth(240);
    m_recallLoopEdit->setPlaceholderText(QString::fromUtf8("例: E,R,T"));
    m_recallLoopEdit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 5px 8px; font-size: 16px; color: #212126; }"
    );
    connect(m_recallLoopEdit, &QLineEdit::editingFinished, this, [this]() {
        g_Config.recall.loopKeys = SplitString(m_recallLoopEdit->text().toStdString(), ',');
        MarkConfigDirty();
    });
    loopRow->addWidget(m_recallLoopEdit);
    loopRow->addStretch();
    layout->addLayout(loopRow);

    // Delay sliders D1-D8 + random
    m_recallD1 = new DelaySliderWidget(QString::fromUtf8("延迟1 (D1)"), g_Config.recall.delay1, 0, 5000);
    m_recallD2 = new DelaySliderWidget(QString::fromUtf8("延迟2 (D2)"), g_Config.recall.delay2, 0, 5000);
    m_recallD3 = new DelaySliderWidget(QString::fromUtf8("延迟3 (D3)"), g_Config.recall.delay3, 0, 5000);
    m_recallD4 = new DelaySliderWidget(QString::fromUtf8("延迟4 (D4)"), g_Config.recall.delay4, 0, 5000);
    m_recallD5 = new DelaySliderWidget(QString::fromUtf8("延迟5 (D5)"), g_Config.recall.delay5, 0, 5000);
    m_recallD6 = new DelaySliderWidget(QString::fromUtf8("延迟6 (D6)"), g_Config.recall.delay6, 0, 5000);
    m_recallD7 = new DelaySliderWidget(QString::fromUtf8("延迟7 (D7)"), g_Config.recall.delay7, 0, 5000);
    m_recallD8 = new DelaySliderWidget(QString::fromUtf8("延迟8 (D8)"), g_Config.recall.delay8, 0, 5000);
    m_recallRand = new DelaySliderWidget(QString::fromUtf8("随机范围"), g_Config.recall.randRange, 0, 500);
    layout->addWidget(m_recallD1);
    layout->addWidget(m_recallD2);
    layout->addWidget(m_recallD3);
    layout->addWidget(m_recallD4);
    layout->addWidget(m_recallD5);
    layout->addWidget(m_recallD6);
    layout->addWidget(m_recallD7);
    layout->addWidget(m_recallD8);
    layout->addWidget(m_recallRand);

    connect(m_recallD1, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.delay1 = v; MarkConfigDirty(); });
    connect(m_recallD2, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.delay2 = v; MarkConfigDirty(); });
    connect(m_recallD3, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.delay3 = v; MarkConfigDirty(); });
    connect(m_recallD4, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.delay4 = v; MarkConfigDirty(); });
    connect(m_recallD5, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.delay5 = v; MarkConfigDirty(); });
    connect(m_recallD6, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.delay6 = v; MarkConfigDirty(); });
    connect(m_recallD7, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.delay7 = v; MarkConfigDirty(); });
    connect(m_recallD8, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.delay8 = v; MarkConfigDirty(); });
    connect(m_recallRand, &DelaySliderWidget::valueChanged, this, [](int v) { g_Config.recall.randRange = v; MarkConfigDirty(); });

    m_recallPanel->contentArea()->setLayout(new QVBoxLayout());
    m_recallPanel->contentArea()->layout()->setContentsMargins(0, 0, 0, 0);
    m_recallPanel->contentArea()->layout()->addWidget(content);

    return m_recallPanel;
}

void ConfigPage::refreshState()
{
    // Sync panel enabled states
    m_launchPanel->setEnabled(g_Config.launch.enabled);
    m_throwPanel->setEnabled(g_Config.throwCfg.enabled);
    m_mountPanel->setEnabled(g_Config.mount.enabled);
    m_mount2Panel->setEnabled(g_Config.mount2.enabled);
    m_recallPanel->setEnabled(g_Config.recall.enabled);
}
