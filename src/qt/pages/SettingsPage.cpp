// SettingsPage.cpp — 与 FeaturePanelWidget 风格一致

#include "SettingsPage.h"
#include "ToggleSwitch.h"
#include "HotkeyCaptureButton.h"
#include "CustomSpinBox.h"
#include "DelaySliderWidget.h"
#include "CoordPickOverlay.h"
#include "MainWindow.h"
#include "globals_qt.h"
#include "config.h"
#include "version.h"


#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <QPalette>
#include <QApplication>
#include <QAbstractItemView>
#include <QFrame>
#include <QScrollArea>
#include <QFileDialog>
#include <QFile>
#include <QMessageBox>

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

// 创建设置卡片 - 与 FeaturePanelWidget 风格一致
static QFrame* makeSettingsCard()
{
    auto *card = new QFrame();
    card->setStyleSheet("QFrame { background: #FFFFFF; border: 1px solid #E8E8ED; border-radius: 8px; }");
    return card;
}

// 创建卡片标题
static QLabel* makeCardTitle(const QString &text)
{
    auto *label = new QLabel(text);
    label->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; border: none;");
    return label;
}

// 创建卡片描述
static QLabel* makeCardDesc(const QString &text)
{
    auto *label = new QLabel(text);
    label->setStyleSheet("font-size: 16px; color: #666673; background: transparent; border: none;");
    label->setWordWrap(true);
    return label;
}

// 创建开关按钮 - 与 FeaturePanelWidget 风格一致
static QPushButton* makeToggleBtn(bool on, const QString &onText = QString::fromUtf8("已开启"),
                                   const QString &offText = QString::fromUtf8("已关闭"))
{
    auto *btn = new QPushButton(on ? onText : offText);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFixedSize(80, 28);
    if (on) {
        btn->setStyleSheet(
            "QPushButton { background: #29B366; color: white; border: none; "
            "border-radius: 7px; font-size: 16px; font-weight: 600; }"
            "QPushButton:hover { background: #2BB86A; }");
    } else {
        btn->setStyleSheet(
            "QPushButton { background: rgba(128,128,128,0.7); color: white; border: none; "
            "border-radius: 7px; font-size: 16px; font-weight: 600; }"
            "QPushButton:hover { background: rgba(153,153,153,0.85); }");
    }
    return btn;
}

static void updateToggleBtn(QPushButton *btn, bool on)
{
    btn->setText(on ? QString::fromUtf8("已开启") : QString::fromUtf8("已关闭"));
    if (on) {
        btn->setStyleSheet(
            "QPushButton { background: #29B366; color: white; border: none; "
            "border-radius: 7px; font-size: 16px; font-weight: 600; }"
            "QPushButton:hover { background: #2BB86A; }");
    } else {
        btn->setStyleSheet(
            "QPushButton { background: rgba(128,128,128,0.7); color: white; border: none; "
            "border-radius: 7px; font-size: 16px; font-weight: 600; }"
            "QPushButton:hover { background: rgba(153,153,153,0.85); }");
    }
}

SettingsPage::SettingsPage(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet("background: #F7F7FA;");
    setupUi();

    auto *syncTimer = new QTimer(this);
    connect(syncTimer, &QTimer::timeout, this, &SettingsPage::syncUiFromConfig);
    syncTimer->start(500);
}

void SettingsPage::setupUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(24, 20, 24, 20);
    mainLayout->setSpacing(16);

    // 标题
    auto *titleLabel = new QLabel(QString::fromUtf8("设置"));
    titleLabel->setStyleSheet("font-size: 25px; font-weight: 600; color: #212126; background: transparent; border: none;");
    mainLayout->addWidget(titleLabel);

    auto *scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea { background: transparent; border: none; }");

    auto *scrollContent = new QWidget();
    scrollContent->setStyleSheet("background: transparent;");
    auto *columns = new QHBoxLayout(scrollContent);
    columns->setSpacing(20);

    // ============================================================
    // 左栏
    // ============================================================
    auto *leftCol = new QWidget();
    leftCol->setStyleSheet("background: transparent;");
    auto *leftLayout = new QVBoxLayout(leftCol);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(16);

    // --- 基础设置卡片 ---
    {
        auto *card = makeSettingsCard();
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        cardLayout->addWidget(makeCardTitle(QString::fromUtf8("基础设置")));

        // 通知方式
        {
            auto *row = new QHBoxLayout();
            row->setSpacing(10);
            row->addWidget(makeCardDesc(QString::fromUtf8("通知方式")));
            row->addStretch();
            m_notifyCombo = new QComboBox();
            m_notifyCombo->addItems({
                QString::fromUtf8("不通知"),
                QString::fromUtf8("悬浮窗")
            });
            m_notifyCombo->setCurrentIndex(g_Config.notifyMode > 1 ? 0 : g_Config.notifyMode);
            m_notifyCombo->setFixedWidth(120);
            m_notifyCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
            fixComboPopup(m_notifyCombo);
            connect(m_notifyCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
                g_Config.notifyMode = idx;
                MarkConfigDirty();
                if (m_overlaySettingsWidget) m_overlaySettingsWidget->setVisible(idx == 1);
            });
            row->addWidget(m_notifyCombo);
            cardLayout->addLayout(row);
        }

        leftLayout->addWidget(card);
    }

    // --- 悬浮窗设置卡片 ---
    {
        auto *card = makeSettingsCard();
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        cardLayout->addWidget(makeCardTitle(QString::fromUtf8("悬浮窗设置")));

        // 运行悬浮窗设置
        m_overlaySettingsWidget = new QWidget();
        m_overlaySettingsWidget->setVisible(g_Config.notifyMode == 1);
        m_overlaySettingsWidget->setStyleSheet("background: transparent;");
        auto *overlayLayout = new QVBoxLayout(m_overlaySettingsWidget);
        overlayLayout->setContentsMargins(0, 0, 0, 0);
        overlayLayout->setSpacing(8);

        overlayLayout->addWidget(makeCardDesc(QString::fromUtf8("按 F10 切换悬浮窗显示/隐藏")));

        // 悬浮窗锁定/解锁热键
        {
            auto *lockRow = new QHBoxLayout();
            lockRow->setSpacing(12);
            lockRow->addWidget(makeCardDesc(QString::fromUtf8("锁定/解锁悬浮窗")));
            lockRow->addStretch();

            auto *lockHotkeyBtn = new HotkeyCaptureButton();
            lockHotkeyBtn->setTargetHotkey(&g_Config.overlayLockHotkey);
            // 显示当前设置的热键
            if (!g_Config.overlayLockHotkey.name.empty()) {
                lockHotkeyBtn->setHotkeyName(QString::fromStdString(g_Config.overlayLockHotkey.name));
            }
            connect(lockHotkeyBtn, &HotkeyCaptureButton::hotkeyCaptured, this, [this](const QString &) {
                MarkConfigDirty();
                // 立即更新悬浮窗显示
                for (QWidget *w : QApplication::topLevelWidgets()) {
                    if (w->objectName() == "MainWindow") {
                        qobject_cast<MainWindow*>(w)->updateOverlayLockHotkey();
                        break;
                    }
                }
            });
            lockRow->addWidget(lockHotkeyBtn);
            overlayLayout->addLayout(lockRow);
        }
        overlayLayout->addWidget(makeCardDesc(QString::fromUtf8("锁定时鼠标穿透悬浮窗，可直接点击下方内容")));

        m_runOverlayXDelay = new DelaySliderWidget("X", g_Config.runningOverlayX, -1, 9999, "", 1);
        connect(m_runOverlayXDelay, &DelaySliderWidget::valueChanged, [](int v) {
            g_Config.runningOverlayX = v;
            MarkConfigDirty();
        });
        overlayLayout->addWidget(m_runOverlayXDelay);

        m_runOverlayYDelay = new DelaySliderWidget("Y", g_Config.runningOverlayY, -1, 9999, "", 1);
        connect(m_runOverlayYDelay, &DelaySliderWidget::valueChanged, [](int v) {
            g_Config.runningOverlayY = v;
            MarkConfigDirty();
        });
        overlayLayout->addWidget(m_runOverlayYDelay);

        cardLayout->addWidget(m_overlaySettingsWidget);

        // 气泡通知设置
        m_bubbleSettingsWidget = new QWidget();
        m_bubbleSettingsWidget->setVisible(g_Config.notifyMode == 2);
        m_bubbleSettingsWidget->setStyleSheet("background: transparent;");
        auto *bubbleLayout = new QVBoxLayout(m_bubbleSettingsWidget);
        bubbleLayout->setContentsMargins(0, 0, 0, 0);
        bubbleLayout->setSpacing(8);

        m_notifyDurationDelay = new DelaySliderWidget(QString::fromUtf8("显示时长(ms)"), g_Config.notifyDuration, 500, 10000, "", 1);
        connect(m_notifyDurationDelay, &DelaySliderWidget::valueChanged, [](int v) {
            g_Config.notifyDuration = v;
            MarkConfigDirty();
        });
        bubbleLayout->addWidget(m_notifyDurationDelay);

        cardLayout->addWidget(m_bubbleSettingsWidget);

        // 录制悬浮窗位置
        auto *sep = new QFrame();
        sep->setFrameShape(QFrame::HLine);
        sep->setStyleSheet("background: #E8E8ED;");
        cardLayout->addWidget(sep);

        cardLayout->addWidget(makeCardDesc(QString::fromUtf8("录制悬浮窗位置")));

        m_overlayXDelay = new DelaySliderWidget("X", g_Config.recordOverlayX, -1, 9999, "", 1);
        connect(m_overlayXDelay, &DelaySliderWidget::valueChanged, [](int v) {
            g_Config.recordOverlayX = v;
            MarkConfigDirty();
        });
        cardLayout->addWidget(m_overlayXDelay);

        m_overlayYDelay = new DelaySliderWidget("Y", g_Config.recordOverlayY, -1, 9999, "", 1);
        connect(m_overlayYDelay, &DelaySliderWidget::valueChanged, [](int v) {
            g_Config.recordOverlayY = v;
            MarkConfigDirty();
        });
        cardLayout->addWidget(m_overlayYDelay);

        // 获取坐标按钮
        auto *pickBtn = new QPushButton(QString::fromUtf8("获取坐标"));
        pickBtn->setCursor(Qt::PointingHandCursor);
        pickBtn->setFixedSize(100, 28);
        pickBtn->setStyleSheet(
            "QPushButton { background: #4D73F2; color: white; border: none; "
            "border-radius: 5px; font-size: 13px; font-weight: 600; }"
            "QPushButton:hover { background: #5A80FF; }"
        );
        connect(pickBtn, &QPushButton::clicked, this, [this]() {
            auto *overlay = new CoordPickOverlay(this);
            QWidget *mainWin = nullptr;
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (w->objectName() == "MainWindow") { mainWin = w; break; }
            }
            overlay->setMainWindow(mainWin);
            connect(overlay, &CoordPickOverlay::positionPicked, this, [this, overlay](int x, int y) {
                g_Config.recordOverlayX = x;
                g_Config.recordOverlayY = y;
                MarkConfigDirty();
                if (m_overlayXDelay) m_overlayXDelay->setValue(x);
                if (m_overlayYDelay) m_overlayYDelay->setValue(y);
                overlay->deleteLater();
            });
            connect(overlay, &CoordPickOverlay::pickCancelled, overlay, &QObject::deleteLater);
            overlay->startPick();
        });
        cardLayout->addWidget(pickBtn, 0, Qt::AlignLeft);

        leftLayout->addWidget(card);
    }

    leftLayout->addStretch();
    columns->addWidget(leftCol, 1);

    // ============================================================
    // 右栏
    // ============================================================
    auto *rightCol = new QWidget();
    rightCol->setStyleSheet("background: transparent;");
    auto *rightLayout = new QVBoxLayout(rightCol);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(16);

    // --- 高级设置卡片 ---
    {
        auto *card = makeSettingsCard();
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        cardLayout->addWidget(makeCardTitle(QString::fromUtf8("高级设置")));

        // 调试模式
        {
            auto *row = new QHBoxLayout();
            row->setSpacing(10);

            auto *label = new QLabel(QString::fromUtf8("调试模式"));
            label->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; border: none;");
            row->addWidget(label);

            auto *warnLabel = new QLabel(QString::fromUtf8("严重影响性能，非必要勿开启"));
            warnLabel->setStyleSheet("font-size: 16px; color: rgba(217,51,51,1.0); background: transparent; border: none;");
            row->addWidget(warnLabel);
            row->addStretch();

            m_debugToggleBtn = makeToggleBtn(g_Config.debugMode);
            connect(m_debugToggleBtn, &QPushButton::clicked, this, [this]() {
                g_Config.debugMode = !g_Config.debugMode;
                updateToggleBtn(m_debugToggleBtn, g_Config.debugMode);
                MarkConfigDirty();
            });
            row->addWidget(m_debugToggleBtn);
            cardLayout->addLayout(row);
        }

        rightLayout->addWidget(card);
    }

    // --- 配置文件卡片 ---
    {
        auto *card = makeSettingsCard();
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        cardLayout->addWidget(makeCardTitle(QString::fromUtf8("配置文件")));
        cardLayout->addWidget(makeCardDesc(QString::fromUtf8("导入或导出 config.ini 配置文件，方便备份和迁移设置。")));

        {
            auto *btnRow = new QHBoxLayout();
            btnRow->setSpacing(8);

            auto *importBtn = new QPushButton(QString::fromUtf8("导入 config.ini"));
            importBtn->setCursor(Qt::PointingHandCursor);
            importBtn->setFixedSize(140, 32);
            importBtn->setStyleSheet(
                "QPushButton { background: rgba(38,128,191,0.9); color: white; border: none; "
                "border-radius: 5px; font-size: 14px; font-weight: 600; }"
                "QPushButton:hover { background: rgba(51,141,204,1.0); }"
            );
            connect(importBtn, &QPushButton::clicked, this, [this]() {
                QString file = QFileDialog::getOpenFileName(this, QString::fromUtf8("导入配置文件"), "", "INI Files (*.ini)");
                if (!file.isEmpty()) {
                    QFile::copy(file, QString::fromStdString(GetConfigPath()));
                    LoadConfig(g_Config);
                    syncUiFromConfig();
                    QMessageBox::information(this, QString::fromUtf8("导入成功"), QString::fromUtf8("配置文件已导入，部分设置需要重启软件生效。"));
                }
            });
            btnRow->addWidget(importBtn);

            auto *exportBtn = new QPushButton(QString::fromUtf8("导出 config.ini"));
            exportBtn->setCursor(Qt::PointingHandCursor);
            exportBtn->setFixedSize(140, 32);
            exportBtn->setStyleSheet(
                "QPushButton { background: rgba(38,128,191,0.9); color: white; border: none; "
                "border-radius: 5px; font-size: 14px; font-weight: 600; }"
                "QPushButton:hover { background: rgba(51,141,204,1.0); }"
            );
            connect(exportBtn, &QPushButton::clicked, this, [this]() {
                QString file = QFileDialog::getSaveFileName(this, QString::fromUtf8("导出配置文件"), "config.ini", "INI Files (*.ini)");
                if (!file.isEmpty()) {
                    QFile::copy(QString::fromStdString(GetConfigPath()), file);
                    QMessageBox::information(this, QString::fromUtf8("导出成功"), QString::fromUtf8("配置文件已导出到：") + file);
                }
            });
            btnRow->addWidget(exportBtn);

            btnRow->addStretch();
            cardLayout->addLayout(btnRow);
        }

        rightLayout->addWidget(card);
    }

    // --- 恢复默认卡片 ---
    {
        auto *card = makeSettingsCard();
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 15, 20, 15);
        cardLayout->setSpacing(10);

        cardLayout->addWidget(makeCardTitle(QString::fromUtf8("恢复默认")));
        cardLayout->addWidget(makeCardDesc(QString::fromUtf8("将所有设置恢复为默认值。此操作不可撤销。")));

        auto *resetBtn = new QPushButton(QString::fromUtf8("恢复默认设置"));
        resetBtn->setCursor(Qt::PointingHandCursor);
        resetBtn->setFixedSize(140, 32);
        resetBtn->setStyleSheet(
            "QPushButton { background: rgba(217,51,51,0.9); color: white; border: none; "
            "border-radius: 5px; font-size: 14px; font-weight: 600; }"
            "QPushButton:hover { background: rgba(230,76,76,1.0); }"
        );
        connect(resetBtn, &QPushButton::clicked, this, [this]() {
            QMessageBox::StandardButton reply = QMessageBox::question(this,
                QString::fromUtf8("恢复默认设置"),
                QString::fromUtf8("确定要恢复所有设置到默认值吗？\n此操作不可撤销。"),
                QMessageBox::Yes | QMessageBox::No);
            if (reply == QMessageBox::Yes) {
                ResetToDefaultConfig();
                LoadConfig(g_Config);
                syncUiFromConfig();
                QMessageBox::information(this, QString::fromUtf8("已恢复"), QString::fromUtf8("所有设置已恢复为默认值。"));
            }
        });
        cardLayout->addWidget(resetBtn, 0, Qt::AlignLeft);

        rightLayout->addWidget(card);
    }

    rightLayout->addStretch();
    columns->addWidget(rightCol, 1);

    scrollArea->setWidget(scrollContent);
    mainLayout->addWidget(scrollArea, 1);

}

void SettingsPage::syncUiFromConfig()
{
    if (m_overlayXDelay) m_overlayXDelay->setValue(g_Config.recordOverlayX);
    if (m_overlayYDelay) m_overlayYDelay->setValue(g_Config.recordOverlayY);
    if (m_runOverlayXDelay) m_runOverlayXDelay->setValue(g_Config.runningOverlayX);
    if (m_runOverlayYDelay) m_runOverlayYDelay->setValue(g_Config.runningOverlayY);
}
