#include "ActionEditorWindow.h"
#include "OverlayWidget.h"
#include "CoordPickOverlay.h"
#include "CustomSpinBox.h"
#include "ScriptCodeEditor.h"
#include "globals_qt.h"
#include "config.h"
#include "image_match.h"
#include "yolo_detect.h"
#include "audio_detect.h"

#include <cstddef> // for offsetof
#include <functional>
#include <windows.h>

static void fixComboPopup(QComboBox *combo); // forward declaration

#include <QApplication>
#include <QScreen>
#include <QMainWindow>
#include <QScrollBar>
#include <QDrag>
#include <QMimeData>
#include <QMenu>
#include <QPainter>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QCheckBox>
#include <QDir>
#include <QDateTime>
#include <QTimer>
#include <QMenu>
#include <functional>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <QStandardItemModel>

// 鼠标悬停立即显示 tooltip 的过滤器
class ToolTipFilter : public QObject {
public:
    ToolTipFilter(QWidget *parent, const QString &tip, QObject *obj = nullptr)
        : QObject(obj ? obj : parent), m_tip(tip), m_widget(parent) {}
protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Enter) {
            QToolTip::showText(m_widget->mapToGlobal(QPoint(0, m_widget->height())), m_tip, m_widget);
        } else if (event->type() == QEvent::Leave) {
            QToolTip::hideText();
        }
        return QObject::eventFilter(watched, event);
    }
private:
    QString m_tip;
    QWidget *m_widget;
};

// 自定义 QComboBox：打开下拉框时自动滚动到当前选中项并置于顶部
class ScrollToSelectedCombo : public QComboBox {
public:
    using QComboBox::QComboBox;
protected:
    void showPopup() override {
        QComboBox::showPopup();
        // 延迟一帧执行，确保下拉列表已显示
        QTimer::singleShot(0, this, [this]() {
            QAbstractItemView *v = view();
            if (v) {
                // 使用 QComboBox::currentIndex() 获取实际选中的索引
                int selectedIdx = currentIndex();
                if (selectedIdx >= 0) {
                    QModelIndex modelIdx = model()->index(selectedIdx, 0);
                    if (modelIdx.isValid()) {
                        v->scrollTo(modelIdx, QAbstractItemView::PositionAtTop);
                    }
                }
            }
        });
    }
};

// ============================================================
// Static data
// ============================================================

QVector<ActionEditorWindow::ActionTypeDef> ActionEditorWindow::s_actionTypes;

QVector<ActionEditorWindow::CategoryInfo> ActionEditorWindow::s_categories = {
    { QString::fromUtf8("-- 输入 --"),       QColor(77, 115, 242) },   // 0 blue
    { QString::fromUtf8("-- 变量 --"),       QColor(153, 102, 204) },  // 1 purple
    { QString::fromUtf8("-- 视觉识别 --"),   QColor(242, 115, 38) },   // 2 orange
    { QString::fromUtf8("-- 流程控制 --"),   QColor(40, 179, 102) },   // 3 green
    { QString::fromUtf8("-- 窗口管理 --"),   QColor(102, 140, 217) },  // 4 blue-gray
    { QString::fromUtf8("-- 脚本/提醒 --"),  QColor(128, 128, 140) },  // 5 gray
};

void ActionEditorWindow::initActionTypes()
{
    if (!s_actionTypes.isEmpty()) return;

    // Category 0: 键盘输入
    s_actionTypes << ActionTypeDef{"keyTap",        QString::fromUtf8("按键敲击"),    0};
    s_actionTypes << ActionTypeDef{"keyDown",       QString::fromUtf8("按键按下"),    0};
    s_actionTypes << ActionTypeDef{"keyUp",         QString::fromUtf8("按键释放"),    0};
    s_actionTypes << ActionTypeDef{"comboKey",      QString::fromUtf8("组合键"),      0};
    s_actionTypes << ActionTypeDef{"delay",         QString::fromUtf8("延时"),        0};
    s_actionTypes << ActionTypeDef{"typeText",      QString::fromUtf8("输入文本"),    0};

    // Category 1: 鼠标输入
    s_actionTypes << ActionTypeDef{"mouseClick",    QString::fromUtf8("鼠标点击"),    1};
    s_actionTypes << ActionTypeDef{"mouseDblClick", QString::fromUtf8("鼠标双击"),    1};
    s_actionTypes << ActionTypeDef{"mouseDown",     QString::fromUtf8("鼠标按下"),    1};
    s_actionTypes << ActionTypeDef{"mouseUp",       QString::fromUtf8("鼠标释放"),    1};
    s_actionTypes << ActionTypeDef{"mouseWheel",    QString::fromUtf8("鼠标滚轮"),    1};
    s_actionTypes << ActionTypeDef{"mouseMove",     QString::fromUtf8("鼠标移动"),    1};
    s_actionTypes << ActionTypeDef{"mouseMoveTo",   QString::fromUtf8("移动到坐标"),  1};
    s_actionTypes << ActionTypeDef{"mouseClickAt",  QString::fromUtf8("点击坐标"),    1};
    s_actionTypes << ActionTypeDef{"mouseDrag",     QString::fromUtf8("鼠标拖拽"),    1};

    // Category 2: 变量
    s_actionTypes << ActionTypeDef{"varSet",    QString::fromUtf8("设置变量"),  2};
    s_actionTypes << ActionTypeDef{"varCalc",   QString::fromUtf8("计算变量"),  2};
    s_actionTypes << ActionTypeDef{"varInc",    QString::fromUtf8("递增变量"),  2};
    s_actionTypes << ActionTypeDef{"varDec",    QString::fromUtf8("递减变量"),  2};
    s_actionTypes << ActionTypeDef{"varRandom", QString::fromUtf8("随机变量"),  2};
    s_actionTypes << ActionTypeDef{"varInput",  QString::fromUtf8("输入变量"),  2};
    s_actionTypes << ActionTypeDef{"clipboard", QString::fromUtf8("剪贴板操作"), 2};

    // Category 3: 视觉识别
    s_actionTypes << ActionTypeDef{"setDetectArea", QString::fromUtf8("设置检测区域"),  3};
    s_actionTypes << ActionTypeDef{"varImage",      QString::fromUtf8("图像识别"),      3};
    s_actionTypes << ActionTypeDef{"yoloDetect",    QString::fromUtf8("目标检测"),      3};
    s_actionTypes << ActionTypeDef{"audioDetect",   QString::fromUtf8("音频识别"),      3};
    s_actionTypes << ActionTypeDef{"screenshot",    QString::fromUtf8("截图"),          3};

    // Category 4: 流程控制
    s_actionTypes << ActionTypeDef{"if",          QString::fromUtf8("如果"),        4};
    s_actionTypes << ActionTypeDef{"else",        QString::fromUtf8("否则"),        4};
    s_actionTypes << ActionTypeDef{"endif",       QString::fromUtf8("结束如果"),    4};
    s_actionTypes << ActionTypeDef{"while",       QString::fromUtf8("当循环"),      4};
    s_actionTypes << ActionTypeDef{"endwhile",    QString::fromUtf8("结束循环"),    4};
    s_actionTypes << ActionTypeDef{"break",       QString::fromUtf8("跳出循环"),    4};
    s_actionTypes << ActionTypeDef{"continue",    QString::fromUtf8("继续循环"),    4};
    s_actionTypes << ActionTypeDef{"switch",      QString::fromUtf8("分支"),        4};
    s_actionTypes << ActionTypeDef{"switchCase",  QString::fromUtf8("情况"),        4};
    s_actionTypes << ActionTypeDef{"switchDefault",QString::fromUtf8("默认"),       4};
    s_actionTypes << ActionTypeDef{"endswitch",   QString::fromUtf8("结束分支"),    4};
    s_actionTypes << ActionTypeDef{"loop",        QString::fromUtf8("循环N次"),     4};
    s_actionTypes << ActionTypeDef{"endloop",     QString::fromUtf8("结束固定循环"), 4};

    // Category 5: 窗口管理
    s_actionTypes << ActionTypeDef{"bringToFront", QString::fromUtf8("切换目标窗口"), 5};

    // Category 6: 脚本/提醒
    s_actionTypes << ActionTypeDef{"runScript",       QString::fromUtf8("运行脚本"),      6};
    s_actionTypes << ActionTypeDef{"stopScript",      QString::fromUtf8("停止脚本"),      6};
    s_actionTypes << ActionTypeDef{"randomRunScript", QString::fromUtf8("随机运行脚本"),  6};
    s_actionTypes << ActionTypeDef{"notify",          QString::fromUtf8("提醒"),          6};
}

// ============================================================
// Constructor
// ============================================================

ActionEditorWindow::ActionEditorWindow(QWidget *parent)
    : QDialog(parent)
{
    initActionTypes();

    setWindowTitle(QString::fromUtf8("动作序列编辑器"));
    resize(1175, 730);
    setMinimumSize(900, 500);

    // Dark title bar style
    setStyleSheet(
        "ActionEditorWindow { background: #EBEBEB; }"
        "QLabel { color: #212126; background: transparent; }"
    );

    setupUi();
}

// ============================================================
// Setup
// ============================================================

void ActionEditorWindow::loadScript(const QString &scriptName,
                                    std::vector<ScriptAction> *actions,
                                    int *triggerMode, int *randRange, int *loopCount,
                                    int *recordW, int *recordH,
                                    int scriptIndex)
{
    if (!actions || !triggerMode || !randRange || !loopCount || !recordW || !recordH) {
        WriteLog("[ActionEditor] loadScript: null pointer detected!");
        return;
    }

    m_scriptName = scriptName;
    m_actions = actions;
    m_triggerMode = triggerMode;
    m_randRange = randRange;
    m_loopCount = loopCount;
    m_recordW = recordW;
    m_recordH = recordH;
    m_scriptIndex = scriptIndex;

    setWindowTitle(QString::fromUtf8("动作序列编辑器 - %1").arg(scriptName));
    refreshList();

    // Update settings controls
    if (m_triggerCombo && m_triggerMode) m_triggerCombo->setCurrentIndex(*m_triggerMode);
    if (m_randDelaySpin && m_randRange) m_randDelaySpin->setValue(*m_randRange);
    if (m_loopCountSpin && m_loopCount) m_loopCountSpin->setValue(*m_loopCount);
    if (m_recordWSpin && m_recordW) m_recordWSpin->setValue(*m_recordW);
    if (m_recordHSpin && m_recordH) m_recordHSpin->setValue(*m_recordH);

    // 更新变量管理按钮文本
    if (m_varManagerBtn && m_actions) {
        // 获取脚本变量数量
        auto *script = reinterpret_cast<ScriptConfig*>(
            reinterpret_cast<char*>(m_actions) - offsetof(ScriptConfig, actions)
        );
        m_varManagerBtn->setText(QString::fromUtf8("管理变量(%1)").arg(script->variables.size()));
    }
}

void ActionEditorWindow::closeEvent(QCloseEvent *event)
{
    // 关闭时保存脚本 JSON + SaveConfig（与 ImGui 一致）
    WriteLog("[ActionEditor] closeEvent fired, emitting actionsChanged");
    emit actionsChanged(); // 触发 ScriptPage 的 lambda 保存脚本 JSON
    QDialog::closeEvent(event);
}

void ActionEditorWindow::setupUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(8);

    // Header: "操作序列 (N 步)" + Edit Code + Record button
    auto *headerLayout = new QHBoxLayout();
    auto *titleLabel = new QLabel(QString::fromUtf8("操作序列 (0 步)"));
    titleLabel->setObjectName("headerLabel");
    titleLabel->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126;");
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();

    // 编辑脚本代码按钮
    auto *codeBtn = new QPushButton(QString::fromUtf8("编辑脚本代码"));
    codeBtn->setFixedWidth(120);
    codeBtn->setStyleSheet(
        "QPushButton { background: #8C8C99; color: white; border: none; "
        "border-radius: 5px; font-size: 14px; padding: 6px 12px; font-weight: 600; }"
        "QPushButton:hover { background: #A0A0AB; }"
    );
    connect(codeBtn, &QPushButton::clicked, this, [this]() {
        openCodeEditor();
    });
    headerLayout->addWidget(codeBtn);

    // 录制筛选按钮
    auto *filterBtn = new QPushButton(QString::fromUtf8("录制筛选"));
    filterBtn->setFixedWidth(100);
    filterBtn->setStyleSheet(
        "QPushButton { background: #F0F0F5; color: #212126; border: 1px solid #C0C0C8; "
        "border-radius: 5px; font-size: 14px; padding: 6px 8px; }"
        "QPushButton:hover { background: #E0E0E8; }"
        "QPushButton::menu-indicator { image: none; }"
    );
    auto *filterMenu = new QMenu(this);
    filterMenu->setStyleSheet(
        "QMenu { background: #FFFFFF; border: 1px solid #C0C0C8; border-radius: 6px; padding: 4px; }"
        "QMenu::item { padding: 6px 24px 6px 8px; }"
        "QMenu::item:selected { background: rgba(77,115,242,0.15); }"
    );
    struct FilterItem { const char* label; int bit; bool defOn; };
    FilterItem filterItems[] = {
        {"键盘",           0, true},
        {"鼠标左键",       1, true},
        {"鼠标右键",       2, true},
        {"鼠标移动",       3, false},  // 默认关闭，太多噪音
        {"鼠标滚轮",       4, true},
        {"延时",           5, true},
    };
    for (auto &fi : filterItems) {
        auto *action = filterMenu->addAction(QString::fromUtf8(fi.label));
        action->setCheckable(true);
        bool on = (g_RecordFilterFlags >> fi.bit) & 1;
        action->setChecked(on);
        connect(action, &QAction::toggled, this, [fi](bool checked) {
            if (checked) g_RecordFilterFlags |= (1 << fi.bit);
            else         g_RecordFilterFlags &= ~(1 << fi.bit);
        });
    }
    filterBtn->setMenu(filterMenu);
    headerLayout->addWidget(filterBtn);

    m_recordBtn = new QPushButton(QString::fromUtf8("录制动作(F12结束)"));
    m_recordBtn->setFixedWidth(220);
    m_recordBtn->setStyleSheet(
        "QPushButton { background: #D97300; color: white; border: none; "
        "border-radius: 5px; font-size: 15px; padding: 6px 12px; font-weight: 600; }"
        "QPushButton:hover { background: #E08020; }"
    );
    headerLayout->addWidget(m_recordBtn);
    mainLayout->addLayout(headerLayout);

    // Settings bar
    setupSettingsBar(mainLayout);

    // Wire settings bar sync back to config pointers
    connect(m_triggerCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (m_triggerMode) *m_triggerMode = idx;
        emit actionsChanged();
    });
    connect(m_randDelaySpin, &CustomSpinBox::valueChanged, this, [this](int v) {
        if (m_randRange) *m_randRange = v;
        emit actionsChanged();
    });
    connect(m_loopCountSpin, &CustomSpinBox::valueChanged, this, [this](int v) {
        if (m_loopCount) *m_loopCount = v;
        emit actionsChanged();
    });

    // Wire record button
    connect(m_recordBtn, &QPushButton::clicked, this, [this]() {
        if (g_Recording) {
            // Stop recording — 只设标志，由监控定时器统一处理停止逻辑
            g_Recording = false;
        } else {
            // Start recording
            QMainWindow *mainWin = nullptr;
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (w->isWindow() && w != this && qobject_cast<QMainWindow*>(w)) {
                    mainWin = qobject_cast<QMainWindow*>(w);
                    break;
                }
            }

            g_RecordedEvents.clear();
            g_Recording = true;
            g_RecordingScriptIdx = m_scriptIndex;
            g_RecordStartTime = GetTickCount();
            m_recordBtn->setText(QString::fromUtf8("录制中... 按F12停止"));
            m_recordBtn->setStyleSheet(
                "QPushButton { background: #C83C3C; color: white; border: none; "
                "border-radius: 5px; font-size: 15px; padding: 6px 12px; font-weight: 600; }"
                "QPushButton:hover { background: #D84848; }"
            );
            // 隐藏主窗口 + 动作编辑器
            if (mainWin) mainWin->showMinimized();
            showMinimized();
            QApplication::processEvents();
            m_recordMonitorTimer->start();
        }
    });

    // 录制状态监控定时器（统一处理停止逻辑：按钮点击和F12都走这里）
    m_recordMonitorTimer = new QTimer(this);
    m_recordMonitorTimer->setInterval(200);
    connect(m_recordMonitorTimer, &QTimer::timeout, this, [this]() {
        if (!g_Recording && m_recordBtn->text().contains(QString::fromUtf8("录制中"))) {
            m_recordMonitorTimer->stop();

            // 更新按钮状态
            m_recordBtn->setText(QString::fromUtf8("录制动作(F12结束)"));
            m_recordBtn->setStyleSheet(
                "QPushButton { background: #D97300; color: white; border: none; "
                "border-radius: 5px; font-size: 15px; padding: 6px 12px; font-weight: 600; }"
                "QPushButton:hover { background: #E08020; }"
            );

            // 转换录制事件并追加到脚本
            auto events = GetRecordedEvents();
            auto newActions = ConvertRecordedEvents(events);
            for (const auto &a : newActions) {
                m_actions->push_back(a);
            }
            g_RecordedEvents.clear();
            refreshList();
            emit actionsChanged();

            // 恢复主窗口 + 动作编辑器
            QMainWindow *mainWin = nullptr;
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (w->isWindow() && w != this && qobject_cast<QMainWindow*>(w)) {
                    mainWin = qobject_cast<QMainWindow*>(w);
                    break;
                }
            }
            if (mainWin) { mainWin->showNormal(); mainWin->raise(); }
            showNormal();
            raise();
            activateWindow();
        }
    });

    // Separator
    auto *sep = new QFrame();
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet("color: #999999;");
    mainLayout->addWidget(sep);

    // Action list
    setupActionList(mainLayout);

    // Add action buttons
    setupAddButtons(mainLayout);
}

void ActionEditorWindow::setupSettingsBar(QVBoxLayout *parentLayout)
{
    // Row 1: Trigger mode + Random delay + Loop count (conditional)
    auto *row1 = new QHBoxLayout();
    row1->setSpacing(12);

    row1->addWidget(new QLabel(QString::fromUtf8("触发方式")));
    m_triggerCombo = new QComboBox();
    m_triggerCombo->addItems({
        QString::fromUtf8("切换"), QString::fromUtf8("按住"),
        QString::fromUtf8("单次"), QString::fromUtf8("循环次数")
    });
    m_triggerCombo->setFixedWidth(100);
    // 标准样式 - 参考CLAUDE.md
    m_triggerCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    QPalette pal = m_triggerCombo->palette();
    pal.setColor(QPalette::Base, QColor("#FFFFFF"));
    pal.setColor(QPalette::Text, QColor("#212126"));
    pal.setColor(QPalette::Highlight, QColor(77, 115, 242, 51));
    pal.setColor(QPalette::HighlightedText, QColor("#212126"));
    m_triggerCombo->setPalette(pal);
    QAbstractItemView *view = m_triggerCombo->view();
    view->setAutoFillBackground(false);
    view->setPalette(pal);
    view->setStyleSheet(
        "QAbstractItemView { background: #FFFFFF; border: 2px solid #C0C0C8; border-radius: 4px; }"
        "QAbstractItemView::item { padding: 5px 8px; min-height: 26px; background: #FFFFFF; color: #212126; }"
        "QAbstractItemView::item:selected { background: rgba(77, 115, 242, 0.20); color: #212126; }"
        "QAbstractItemView::item:hover { background: rgba(77, 115, 242, 0.15); color: #212126; }"
    );
    row1->addWidget(m_triggerCombo);

    row1->addSpacing(8);

    row1->addWidget(new QLabel(QString::fromUtf8("全局随机延迟(ms)")));
    m_randDelaySpin = new CustomSpinBox(0, 0, INT_MAX);
    m_randDelaySpin->setFixedWidth(125);
    row1->addWidget(m_randDelaySpin);

    row1->addSpacing(8);

    // Loop count - only visible when trigger mode is "循环次数"
    m_loopCountLabel = new QLabel(QString::fromUtf8("循环次数"));
    m_loopCountSpin = new CustomSpinBox(1, 1, 99999);
    m_loopCountSpin->setFixedWidth(125);
    row1->addWidget(m_loopCountLabel);
    row1->addWidget(m_loopCountSpin);

    bool showLoop = (m_triggerMode && *m_triggerMode == 3);
    m_loopCountLabel->setVisible(showLoop);
    m_loopCountSpin->setVisible(showLoop);

    row1->addSpacing(8);

    row1->addWidget(new QLabel(QString::fromUtf8("脚本基准编写比例")));

    auto *helpBtn = new QLabel(QString::fromUtf8("(?)"));
    helpBtn->setFixedSize(28, 28);
    helpBtn->setAlignment(Qt::AlignCenter);
    helpBtn->setCursor(Qt::WhatsThisCursor);
    helpBtn->setStyleSheet(
        "QLabel { background: #E8E8ED; color: #666673; border: 1px solid #D0D0D8; "
        "border-radius: 14px; font-size: 14px; font-weight: bold; }"
        "QLabel:hover { background: #4D73F2; color: white; border-color: #4D73F2; }"
    );
    helpBtn->installEventFilter(new ToolTipFilter(helpBtn, QString::fromUtf8(
        "该配置仅供脚本编写者设置，使用脚本无需修改。\n"
        "填写脚本编写时的屏幕分辨率，程序会自动按比例缩放坐标。\n"
        "例如：基于 2560×1440 编写的脚本，在 1920×1080 下会自动缩放。"
    ), this));
    row1->addWidget(helpBtn);

    m_recordWSpin = new CustomSpinBox(m_recordW ? *m_recordW : 1920, 640, 7680);
    m_recordWSpin->setFixedWidth(120);
    connect(m_recordWSpin, &CustomSpinBox::valueChanged, this, [this](int v) {
        if (m_recordW) { *m_recordW = v; emit actionsChanged(); }
    });
    row1->addWidget(m_recordWSpin);

    row1->addWidget(new QLabel(QString::fromUtf8("×")));

    m_recordHSpin = new CustomSpinBox(m_recordH ? *m_recordH : 1080, 480, 4320);
    m_recordHSpin->setFixedWidth(120);
    connect(m_recordHSpin, &CustomSpinBox::valueChanged, this, [this](int v) {
        if (m_recordH) { *m_recordH = v; emit actionsChanged(); }
    });
    row1->addWidget(m_recordHSpin);

    row1->addStretch();
    parentLayout->addLayout(row1);

    // Show/hide loop count when trigger mode changes
    connect(m_triggerCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        bool show = (idx == 3);
        m_loopCountLabel->setVisible(show);
        m_loopCountSpin->setVisible(show);
    });
}

// 鼠标位置 → 动作索引（跳过分隔线，-1表示无效）
static int actionIndexAt(QListWidget *list, const QPoint &pos)
{
    int visualRow = list->row(list->itemAt(pos));
    if (visualRow < 0 || visualRow % 2 != 0) return -1;
    return visualRow / 2;
}

// 鼠标位置 → 插入位置（动作索引，表示插入到该索引之前）
static int insertIndexAt(QListWidget *list, const QPoint &pos)
{
    int visualRow = list->row(list->itemAt(pos));
    int actionCount = (list->count() + 1) / 2;

    if (visualRow < 0) {
        if (actionCount == 0) return 0;
        auto *lastAction = list->item((actionCount - 1) * 2);
        if (lastAction && pos.y() > list->visualRect(list->indexFromItem(lastAction)).bottom())
            return actionCount;
        auto *firstAction = list->item(0);
        if (firstAction && pos.y() < list->visualRect(list->indexFromItem(firstAction)).top())
            return 0;
        for (int i = 0; i < actionCount; i++) {
            auto *item = list->item(i * 2);
            if (item && pos.y() < list->visualRect(list->indexFromItem(item)).bottom()) {
                QRect rc = list->visualRect(list->indexFromItem(item));
                int mid = (rc.top() + rc.bottom()) / 2;
                return (pos.y() < mid) ? i : i + 1;
            }
        }
        return actionCount;
    }

    int mouse_y = pos.y();
    auto *item = list->item(visualRow);
    QRect rc = list->visualRect(list->indexFromItem(item));
    int mid = (rc.top() + rc.bottom()) / 2;

    if (visualRow % 2 != 0) {
        return (mouse_y < mid) ? (visualRow / 2) : ((visualRow + 1) / 2);
    } else {
        int actionIdx = visualRow / 2;
        return (mouse_y < mid) ? actionIdx : actionIdx + 1;
    }
}

void DragDropListWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        m_dragFromAction = actionIndexAt(this, event->pos());
    }
    QListWidget::mousePressEvent(event);
}

void DragDropListWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton) || m_dragFromAction < 0) {
        QListWidget::mouseMoveEvent(event);
        return;
    }
    if (!m_dragging && (event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance())
        return;

    m_dragging = true;
    int newTarget = insertIndexAt(this, event->pos());
    int actionCount = (count() + 1) / 2;
    if (newTarget >= 0 && newTarget <= actionCount) {
        m_dropTargetAction = newTarget;
    }
    viewport()->update();
}

void DragDropListWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging && m_dragFromAction >= 0 && m_dropTargetAction >= 0) {
        int from = m_dragFromAction;
        int to = m_dropTargetAction;
        if (to != from && to != from + 1) {
            if (from < to) to -= 1;
            emit itemMoved(from, to);
        }
    }
    m_dragging = false;
    m_dragFromAction = -1;
    m_dropTargetAction = -1;
    viewport()->update();
    QListWidget::mouseReleaseEvent(event);
}

void DragDropListWidget::wheelEvent(QWheelEvent *event)
{
    int delta = event->angleDelta().y();
    if (delta != 0) {
        int steps = delta / 120;
        verticalScrollBar()->setValue(verticalScrollBar()->value() - steps * 2);
        event->accept();
    } else {
        QListWidget::wheelEvent(event);
    }
}

void DragDropListWidget::paintEvent(QPaintEvent *event)
{
    QListWidget::paintEvent(event);
    if (!m_dragging || m_dropTargetAction < 0) return;

    int actionCount = (count() + 1) / 2;
    int lineY = -1;
    if (m_dropTargetAction >= actionCount) {
        int lastActionVisual = (actionCount - 1) * 2;
        auto *lastActionItem = item(lastActionVisual);
        if (lastActionItem) lineY = visualRect(indexFromItem(lastActionItem)).bottom() + 1;
    } else if (m_dropTargetAction == 0) {
        auto *firstItem = item(0);
        if (firstItem) lineY = visualRect(indexFromItem(firstItem)).top();
    } else {
        int visualRow = m_dropTargetAction * 2;
        auto *targetItem = item(visualRow);
        if (targetItem) lineY = visualRect(indexFromItem(targetItem)).top();
    }
    if (lineY >= 0) {
        QPainter painter(viewport());
        painter.setPen(QPen(QColor("#4D73F2"), 2));
        painter.drawLine(0, lineY, viewport()->width(), lineY);
    }
}

// ============================================================
// Settings bar
// ============================================================

void ActionEditorWindow::setupActionList(QVBoxLayout *parentLayout)
{
    m_actionList = new DragDropListWidget();
    m_actionList->setDragDropMode(QAbstractItemView::NoDragDrop); // 自己处理拖拽
    m_actionList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_actionList->setStyleSheet(
        "QListWidget { background: #F0F0F0; border: 1px solid #CCCCCC; border-radius: 6px; }"
        "QListWidget::item { padding: 2px; }"
        "QListWidget::item:selected { background: rgba(77,115,242,0.08); }"
    );
    m_actionList->setSpacing(2);
    m_actionList->setContextMenuPolicy(Qt::CustomContextMenu);

    // 拖拽排序 → 同步数据并保存
    connect(m_actionList, &DragDropListWidget::itemMoved, this, &ActionEditorWindow::moveAction);

    // 右键菜单 (与ImGui版本的"在此步前插入"/"在此步后插入"一致)
    connect(m_actionList, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        int row = m_actionList->row(m_actionList->itemAt(pos));
        if (row < 0) return;

        QMenu menu(this);
        QAction *insertBefore = menu.addAction(QString::fromUtf8("在此步前插入"));
        QAction *insertAfter = menu.addAction(QString::fromUtf8("在此步后插入"));
        menu.addSeparator();
        QAction *duplicate = menu.addAction(QString::fromUtf8("复制此步"));
        QAction *remove = menu.addAction(QString::fromUtf8("删除此步"));

        QAction *selected = menu.exec(m_actionList->mapToGlobal(pos));
        if (!selected) return;

        if (selected == insertBefore) {
            insertActionAt(row, "delay");
        } else if (selected == insertAfter) {
            insertActionAt(row + 1, "delay");
        } else if (selected == duplicate) {
            duplicateAction(row);
        } else if (selected == remove) {
            removeAction(row);
        }
    });

    parentLayout->addWidget(m_actionList, 1);
}

void ActionEditorWindow::setupAddButtons(QVBoxLayout *parentLayout)
{
    struct BtnDef { QString label; QColor color; QString type; };
    QVector<BtnDef> buttons = {
        { QString::fromUtf8("+ 键盘"),     QColor(77, 115, 242),  "keyTap" },
        { QString::fromUtf8("+ 鼠标"),     QColor(51, 153, 204),  "mouseClick" },
        { QString::fromUtf8("+ 延时"),     QColor(140, 140, 153), "delay" },
        { QString::fromUtf8("+ 变量"),     QColor(153, 102, 204), "varSet" },
        { QString::fromUtf8("+ 图像识别"), QColor(242, 115, 38),  "varImage" },
        { QString::fromUtf8("+ 目标检测"), QColor(217, 89, 64),   "yoloDetect" },
        { QString::fromUtf8("+ 音频识别"), QColor(242, 140, 64),  "audioDetect" },
        { QString::fromUtf8("+ 条件"),     QColor(40, 179, 102),  "if" },
        { QString::fromUtf8("+ 循环"),     QColor(26, 140, 166),  "while" },
        { QString::fromUtf8("+ 分支"),     QColor(179, 140, 51),  "switch" },
        { QString::fromUtf8("+ 窗口切换"), QColor(102, 140, 217), "bringToFront" },
        { QString::fromUtf8("+ 脚本"),     QColor(128, 128, 140), "runScript" },
        { QString::fromUtf8("+ 提醒"),     QColor(115, 89, 166),  "notify" },
    };

    // Split into two rows
    int mid = (buttons.size() + 1) / 2;
    auto makeRow = [&](int start, int end) {
        auto *row = new QHBoxLayout();
        row->setSpacing(6);
        for (int i = start; i < end && i < buttons.size(); i++) {
            const auto &btn = buttons[i];
            auto *b = new QPushButton(btn.label);
            b->setCursor(Qt::PointingHandCursor);
            b->setFixedHeight(30);
            b->setStyleSheet(QString(
                "QPushButton { background: rgba(%1,%2,%3,0.70); color: white; border: none; "
                "border-radius: 5px; font-size: 13px; padding: 4px 8px; font-weight: 600; }"
                "QPushButton:hover { background: rgba(%4,%5,%6,0.85); }"
            ).arg(btn.color.red()).arg(btn.color.green()).arg(btn.color.blue())
             .arg(qMin(255, btn.color.red() + 25)).arg(qMin(255, btn.color.green() + 25))
             .arg(qMin(255, btn.color.blue() + 25)));
            connect(b, &QPushButton::clicked, this, [this, type = btn.type]() {
                addAction(type);
            });
            row->addWidget(b);
        }
        row->addStretch();
        return row;
    };

    parentLayout->addLayout(makeRow(0, mid));
    parentLayout->addLayout(makeRow(mid, buttons.size()));

    // 管理变量按钮 (与ImGui版本一致)
    auto *varRow = new QHBoxLayout();
    varRow->setSpacing(6);
    m_varManagerBtn = new QPushButton(QString::fromUtf8("管理变量(0)"));
    m_varManagerBtn->setCursor(Qt::PointingHandCursor);
    m_varManagerBtn->setFixedHeight(30);
    m_varManagerBtn->setStyleSheet(
        "QPushButton { background: rgba(115,77,179,0.70); color: white; border: none; "
        "border-radius: 5px; font-size: 13px; padding: 4px 12px; font-weight: 600; }"
        "QPushButton:hover { background: rgba(140,102,204,0.85); }"
    );
    connect(m_varManagerBtn, &QPushButton::clicked, this, &ActionEditorWindow::showVariableManager);
    varRow->addWidget(m_varManagerBtn);
    varRow->addStretch();
    parentLayout->addLayout(varRow);
}

// ============================================================
// Action list management
// ============================================================

void ActionEditorWindow::addAction(const QString &type)
{
    if (!m_actions) return;
    ScriptAction action;
    action.type = type.toStdString();
    action.holdMs = 40;
    action.delay = 40; // 与 ImGui 一致：默认 delay=40

    // 设置类型特定的默认值（与 ImGui 一致）
    if (type == "keyTap" || type == "keyDown" || type == "keyUp") { action.key = "A"; }
    else if (type == "comboKey") { action.key = "A"; }
    else if (type == "mouseClick") { action.mouseFlags = 0x0002; } // MOUSEEVENTF_LEFTDOWN
    else if (type == "mouseDblClick") { action.mouseFlags = 0x0002; }
    else if (type == "mouseDown") { action.mouseFlags = 0x0002; }
    else if (type == "mouseUp") { action.mouseFlags = 0x0004; } // MOUSEEVENTF_LEFTUP
    else if (type == "mouseWheel") { action.wheelDelta = 120; }
    else if (type == "mouseMove" || type == "mouseMoveTo") { action.moveMode = 2; action.jitterAmplitude = 2; action.pixelJitter = 10; }
    else if (type == "mouseClickAt") { action.mouseFlags = 0x0002; action.moveMode = 2; action.jitterAmplitude = 2; action.pixelJitter = 10; }
    else if (type == "varSet") { action.varName = "var1"; action.varValue = "0"; }
    else if (type == "varCalc") { action.varName = "var1"; action.varOp = "+"; action.varValue = "1"; }
    else if (type == "varInc" || type == "varDec") { action.varName = "var1"; action.varValue = "1"; }
    else if (type == "varRandom") { action.varName = "var1"; action.varMin = 0; action.varMax = 100; }
    else if (type == "varInput") { action.varName = "var1"; }
    else if (type == "setDetectArea") { action.detectAreaMode = 0; action.varName = "area"; }
    else if (type == "varImage") { action.varName = "img1"; action.matchThreshold = 0.80f; }
    else if (type == "yoloDetect") { action.varName = "pkm"; action.yoloConfThreshold = 0.5f; action.yoloNmsThreshold = 0.4f; }
    else if (type == "audioDetect") { action.audioThreshold = 0.60f; action.audioListenMs = 3000; action.audioVar = "audioResult"; }
    else if (type == "screenshot") { action.savePath = "output"; action.captureMode = 0; }
    else if (type == "if") { action.condition.left = "var1"; action.condition.op = "=="; action.condition.right = "0"; }
    else if (type == "while") { action.condition.left = "var1"; action.condition.op = "<"; action.condition.right = "10"; }
    else if (type == "loop") { action.loopCount = 10; }
    else if (type == "switch") { action.varName = "var1"; }
    else if (type == "switchCase") { action.caseValue = "0"; }
    else if (type == "notify") { action.notifyType = 0; action.msgContent = ""; }
    else if (type == "typeText") { action.text = ""; action.holdMs = 50; }
    else if (type == "clipboard") { action.varOp = "copy"; action.varName = "clipData"; }
    else if (type == "randomRunScript") { action.syncMode = 0; }
    else if (type == "mouseDrag") { action.dragEndX = "0"; action.dragEndY = "0"; action.moveDuration = 50; }

    m_actions->push_back(action);

    // 流程控制块成对添加（与 ImGui 一致）
    if (type == "if") {
        ScriptAction endif; endif.type = "endif";
        m_actions->push_back(endif);
    } else if (type == "while") {
        ScriptAction endwhile; endwhile.type = "endwhile";
        m_actions->push_back(endwhile);
    } else if (type == "loop") {
        ScriptAction endloop; endloop.type = "endloop";
        m_actions->push_back(endloop);
    } else if (type == "switch") {
        ScriptAction sc; sc.type = "switchCase"; sc.caseValue = "0";
        m_actions->push_back(sc);
        ScriptAction sd; sd.type = "switchDefault";
        m_actions->push_back(sd);
        ScriptAction es; es.type = "endswitch";
        m_actions->push_back(es);
    }

    // 添加后自动展开编辑最后一个动作
    m_editingIdx = (int)m_actions->size() - 1;
    refreshList();
    emit actionsChanged();
}

void ActionEditorWindow::insertActionAt(int index, const QString &type)
{
    if (!m_actions) return;
    if (index < 0 || index > (int)m_actions->size()) return;
    ScriptAction action;
    action.type = type.toStdString();
    action.holdMs = 40;
    action.delay = 40;   // 与 ImGui 一致：默认 delay=40
    m_actions->insert(m_actions->begin() + index, action);
    m_editingIdx = index;
    refreshList();
    emit actionsChanged();
}

void ActionEditorWindow::removeAction(int index)
{
    if (!m_actions || index < 0 || index >= (int)m_actions->size()) return;
    m_actions->erase(m_actions->begin() + index);
    if (m_editingIdx == index) m_editingIdx = -1;
    else if (m_editingIdx > index) m_editingIdx--;
    refreshList();
    emit actionsChanged();
}

void ActionEditorWindow::duplicateAction(int index)
{
    if (!m_actions || index < 0 || index >= (int)m_actions->size()) return;
    m_actions->insert(m_actions->begin() + index + 1, (*m_actions)[index]);
    refreshList();
    emit actionsChanged();
}

void ActionEditorWindow::moveAction(int from, int to)
{
    if (!m_actions || from < 0 || from >= (int)m_actions->size()) return;
    if (to < 0 || to >= (int)m_actions->size()) return;
    if (from == to) return;
    ScriptAction tmp = (*m_actions)[from];
    m_actions->erase(m_actions->begin() + from);
    m_actions->insert(m_actions->begin() + to, tmp);
    if (m_editingIdx == from) m_editingIdx = to;
    refreshList();
    emit actionsChanged();
}

void ActionEditorWindow::showVariableManager()
{
    // 创建变量管理对话框 (与ImGui版本一致)
    QDialog dialog(this);
    dialog.setWindowTitle(QString::fromUtf8("脚本变量管理"));
    dialog.setMinimumWidth(500);
    dialog.setStyleSheet("QDialog { background: white; }");

    auto *mainLayout = new QVBoxLayout(&dialog);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // 标题
    auto *titleLabel = new QLabel(QString::fromUtf8("脚本变量管理"));
    titleLabel->setStyleSheet("font-size: 18px; font-weight: 600; color: #212126;");
    mainLayout->addWidget(titleLabel);

    // 变量列表区域
    auto *varListWidget = new QWidget();
    auto *varListLayout = new QVBoxLayout(varListWidget);
    varListLayout->setContentsMargins(0, 0, 0, 0);
    varListLayout->setSpacing(8);

    // 获取当前脚本的变量
    auto *script = const_cast<ScriptConfig*>(
        reinterpret_cast<const ScriptConfig*>(
            reinterpret_cast<const char*>(m_actions) - offsetof(ScriptConfig, actions)
        )
    );

    // 刷新变量列表的 lambda (使用 std::function 支持递归)
    std::function<void()> refreshVarList;
    refreshVarList = [&]() {
        // 清空现有控件
        while (varListLayout->count() > 0) {
            auto *item = varListLayout->takeAt(0);
            if (item->widget()) delete item->widget();
            delete item;
        }

        // 重新创建变量行
        for (int v = 0; v < (int)script->variables.size(); v++) {
            auto& var = script->variables[v];

            auto *row = new QHBoxLayout();
            row->setSpacing(8);

            // 变量名
            auto *nameEdit = new QLineEdit(QString::fromStdString(var.name));
            nameEdit->setFixedWidth(120);
            nameEdit->setPlaceholderText(QString::fromUtf8("变量名"));
            QObject::connect(nameEdit, &QLineEdit::textChanged, [&var, nameEdit]() {
                var.name = nameEdit->text().toStdString();
            });
            row->addWidget(nameEdit);

            // 类型选择
            auto *typeCombo = new QComboBox();
            typeCombo->addItems({"int", "string"});
            typeCombo->setCurrentIndex(var.type == ScriptVariable::Int ? 0 : 1);
            typeCombo->setFixedWidth(80);
            QObject::connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [&var](int idx) {
                var.type = (idx == 0) ? ScriptVariable::Int : ScriptVariable::String;
            });
            row->addWidget(typeCombo);

            // 默认值
            auto *defEdit = new QLineEdit(QString::fromStdString(var.defaultVal));
            defEdit->setFixedWidth(120);
            defEdit->setPlaceholderText(QString::fromUtf8("默认值"));
            QObject::connect(defEdit, &QLineEdit::textChanged, [&var, defEdit]() {
                var.defaultVal = defEdit->text().toStdString();
            });
            row->addWidget(defEdit);

            // 删除按钮
            auto *delBtn = new QPushButton(QString::fromUtf8("删除"));
            delBtn->setFixedSize(50, 28);
            delBtn->setStyleSheet(
                "QPushButton { background: #E64040; color: white; border: none; "
                "border-radius: 4px; font-size: 12px; }"
                "QPushButton:hover { background: #FF5050; }"
            );
            int idx = v;
            QObject::connect(delBtn, &QPushButton::clicked, [&, idx]() {
                script->variables.erase(script->variables.begin() + idx);
                // 更新按钮文本
                m_varManagerBtn->setText(QString::fromUtf8("管理变量(%1)").arg(script->variables.size()));
                // 延迟刷新，避免删除发送信号的控件导致崩溃
                QTimer::singleShot(0, [&]() { refreshVarList(); });
            });
            row->addWidget(delBtn);

            row->addStretch();
            varListLayout->addLayout(row);
        }
    };

    refreshVarList();
    mainLayout->addWidget(varListWidget);

    // 添加变量按钮
    auto *addBtn = new QPushButton(QString::fromUtf8("+ 添加变量"));
    addBtn->setCursor(Qt::PointingHandCursor);
    addBtn->setFixedSize(120, 32);
    addBtn->setStyleSheet(
        "QPushButton { background: #4D73F2; color: white; border: none; "
        "border-radius: 5px; font-size: 13px; font-weight: 600; }"
        "QPushButton:hover { background: #5A80FF; }"
    );
    QObject::connect(addBtn, &QPushButton::clicked, [&]() {
        ScriptVariable newVar;
        newVar.name = "var" + std::to_string(script->variables.size() + 1);
        newVar.type = ScriptVariable::Int;
        newVar.defaultVal = "0";
        script->variables.push_back(newVar);
        m_varManagerBtn->setText(QString::fromUtf8("管理变量(%1)").arg(script->variables.size()));
        refreshVarList();
    });
    mainLayout->addWidget(addBtn, 0, Qt::AlignLeft);

    // 确定按钮
    auto *okBtn = new QPushButton(QString::fromUtf8("确定"));
    okBtn->setFixedSize(80, 32);
    okBtn->setStyleSheet(
        "QPushButton { background: #4D73F2; color: white; border: none; "
        "border-radius: 5px; font-size: 14px; font-weight: 600; }"
        "QPushButton:hover { background: #5A80FF; }"
    );
    QObject::connect(okBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    mainLayout->addWidget(okBtn, 0, Qt::AlignRight);

    dialog.exec();

    // 更新按钮文本
    if (m_varManagerBtn) {
        m_varManagerBtn->setText(QString::fromUtf8("管理变量(%1)").arg(script->variables.size()));
    }
    emit actionsChanged();
}

void ActionEditorWindow::openCodeEditor()
{
    if (!m_actions || m_scriptIndex < 0 || m_scriptIndex >= (int)g_Config.scripts.size()) return;

    // 先保存当前动作到文件
    auto &sc = g_Config.scripts[m_scriptIndex];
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
    SaveConfig(g_Config);

    // 获取脚本文件路径
    std::string scriptsDir = GetScriptsPath();
    QString filePath = QString::fromStdString(scriptsDir + sc.filename);

    if (!m_codeEditor) {
        m_codeEditor = new ScriptCodeEditor(this);
        connect(m_codeEditor, &ScriptCodeEditor::saved, this, [this]() {
            // 重新加载脚本
            if (m_scriptIndex >= 0 && m_scriptIndex < (int)g_Config.scripts.size()) {
                LoadScripts(g_Config);
                auto &sc = g_Config.scripts[m_scriptIndex];
                m_actions = &sc.actions;
                refreshList();
                emit actionsChanged();
            }
        });
    }

    m_codeEditor->loadScript(filePath, m_scriptName);
    m_codeEditor->show();
    m_codeEditor->raise();
    m_codeEditor->activateWindow();
}

void ActionEditorWindow::refreshList()
{
    // 禁用重绘，避免每添加一个item就触发布局计算
    setUpdatesEnabled(false);
    m_actionList->setUpdatesEnabled(false);
    m_actionList->blockSignals(true);

    // 保存滚动位置
    int scrollPos = m_actionList->verticalScrollBar() ? m_actionList->verticalScrollBar()->value() : 0;

    m_actionList->clear();

    int count = m_actions ? (int)m_actions->size() : 0;

    // Update header label
    auto *headerLabel = findChild<QLabel*>("headerLabel");
    if (headerLabel) headerLabel->setText(QString::fromUtf8("操作序列 (%1 步)").arg(count));

    for (int i = 0; i < count; i++) {
        // Action row
        auto *item = new QListWidgetItem();
        item->setSizeHint(QSize(0, 36));
        item->setData(Qt::UserRole, i);
        m_actionList->addItem(item);
        m_actionList->setItemWidget(item, createActionRow(i));

        // Edit panel (if this action is being edited)
        if (m_editingIdx == i) {
            auto *editItem = new QListWidgetItem();
            editItem->setSizeHint(QSize(0, 200)); // will be adjusted
            editItem->setFlags(editItem->flags() & ~Qt::ItemIsSelectable);
            m_actionList->addItem(editItem);

            auto *panel = createEditPanel(i);
            panel->setMinimumWidth(0);
            m_actionList->setItemWidget(editItem, panel);
            panel->adjustSize();
            editItem->setSizeHint(panel->sizeHint());
        }

        // 步骤间分隔线（与 ImGui 一致）
        if (i < count - 1) {
            auto *sepItem = new QListWidgetItem();
            sepItem->setSizeHint(QSize(0, 2));
            sepItem->setFlags(sepItem->flags() & ~Qt::ItemIsSelectable);
            m_actionList->addItem(sepItem);
            auto *sepWidget = new QWidget();
            sepWidget->setStyleSheet("background: #E8E8ED;");
            sepWidget->setFixedHeight(1);
            m_actionList->setItemWidget(sepItem, sepWidget);
        }
    }

    // 恢复滚动位置
    if (m_actionList->verticalScrollBar()) {
        m_actionList->verticalScrollBar()->setValue(scrollPos);
    }

    // 恢复重绘
    m_actionList->blockSignals(false);
    m_actionList->setUpdatesEnabled(true);
    setUpdatesEnabled(true);
}

// ============================================================
// Key name lists
// ============================================================

static QStringList getKeyList() {
    return {
        "A","B","C","D","E","F","G","H","I","J","K","L","M",
        "N","O","P","Q","R","S","T","U","V","W","X","Y","Z",
        "0","1","2","3","4","5","6","7","8","9",
        "F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12",
        "Esc","Tab","Space","Enter","Backspace","Delete","Insert",
        "Home","End","PgUp","PgDn","Up","Down","Left","Right",
        "Shift","Ctrl","Alt","LWin","RWin",
        "LShift","RShift","LCtrl","RCtrl","LAlt","RAlt",
        "=","[","]","\\",";","'",",",".","/",
        "-",
        "NumLock","CapsLock","PrintScreen","ScrollLock","Pause","Apps",
        "Num0","Num1","Num2","Num3","Num4","Num5","Num6","Num7","Num8","Num9",
        "Num*","Num+","Num-","Num.","Num/","NumEnter"
    };
}

static QStringList getMouseButtonList() {
    return {"左键", "右键", "中键", "侧键1", "侧键2"};
}

// ============================================================
// Helper: create a labeled row
// ============================================================

// 自定义委托：支持分类标题颜色显示
class CategoryDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        QSize hint = QStyledItemDelegate::sizeHint(option, index);
        hint.setHeight(qMax(hint.height(), 28));  // 确保最小高度28px
        return hint;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        // 检查是否是分类标题（通过检查 ForegroundRole）
        QVariant fgData = index.data(Qt::ForegroundRole);
        QVariant fontData = index.data(Qt::FontRole);

        if (fgData.isValid() && fontData.isValid()) {
            // 分类标题：用自定义颜色绘制
            painter->save();

            // 背景
            if (option.state & QStyle::State_Selected) {
                painter->fillRect(option.rect, QColor(77, 115, 242, 51));
            }

            // 文字
            QFont font = fontData.value<QFont>();
            painter->setFont(font);
            painter->setPen(fgData.value<QBrush>().color());
            painter->drawText(option.rect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                             index.data(Qt::DisplayRole).toString());

            painter->restore();
        } else {
            // 普通项目：使用默认绘制
            QStyledItemDelegate::paint(painter, option, index);
        }
    }
};

// 修复下拉菜单样式 (与自动化页面一致)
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

static QHBoxLayout *makeRow(const QString &label, QWidget *widget) {
    auto *row = new QHBoxLayout();
    row->setSpacing(12);
    row->setContentsMargins(0, 0, 0, 0);
    auto *lbl = new QLabel(label);
    lbl->setStyleSheet("font-size: 13px; color: #666673; background: transparent;");
    lbl->setFixedWidth(85);
    row->addWidget(lbl);
    row->addWidget(widget);
    row->addStretch();
    return row;
}

// ============================================================
// createEditPanel
// ============================================================

QWidget *ActionEditorWindow::createEditPanel(int index)
{
    if (!m_actions || index < 0 || index >= (int)m_actions->size())
        return new QWidget();

    auto &action = (*m_actions)[index];
    QString type = QString::fromStdString(action.type);

    auto *panel = new QWidget();
    panel->setStyleSheet(
        "QWidget { background: rgba(77,115,242,0.06); border-radius: 4px; }"
        "QLabel { font-size: 13px; color: #666673; background: transparent; }"
        "QLineEdit { background: #FFFFFF; border: 1px solid #D0D0D8; border-radius: 4px; "
        "padding: 3px 6px; font-size: 13px; color: #212126; }"
        "QLineEdit:focus { border-color: #4D73F2; }"
        "QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; "
        "background: #F0F0F5; border: 2px solid #C0C0C8; color: #212126; }"
        "QComboBox:hover { border-color: #4D73F2; }"
    );

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 8, 12, 8);
    layout->setSpacing(6);
    layout->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    // Helper lambda to save changes
    auto save = [this]() { emit actionsChanged(); };

    // ---- 类型选择器 (与ImGui版本一致) ----
    auto *typeCombo = new ScrollToSelectedCombo();
    typeCombo->setFixedWidth(150);
    typeCombo->setItemDelegate(new CategoryDelegate(typeCombo));
    fixComboPopup(typeCombo);

    // 按分类添加类型 (与ImGui版本一致，用颜色区分)
    struct TypeEntry { QString type; QString label; int category; };
    QVector<TypeEntry> typeEntries;
    for (const auto &def : s_actionTypes) {
        typeEntries.append({def.type, def.label, def.category});
    }

    // 分类颜色
    static const QColor catColors[] = {
        QColor(77, 115, 242),   // 键盘输入 - 蓝色
        QColor(153, 102, 204),  // 鼠标输入 - 紫色
        QColor(40, 179, 102),   // 变量 - 绿色
        QColor(242, 115, 38),   // 视觉识别 - 橙色
        QColor(102, 140, 217),  // 流程控制 - 浅蓝
        QColor(128, 128, 140),  // 窗口管理 - 灰色
        QColor(204, 102, 102)   // 脚本/提醒 - 红灰
    };
    static const char* catNames[] = {"键盘输入", "鼠标输入", "变量", "视觉识别", "流程控制", "窗口管理", "脚本/提醒"};

    // 获取model用于设置分类项不可选
    QStandardItemModel* comboModel = qobject_cast<QStandardItemModel*>(typeCombo->model());

    // 添加分类标题和类型
    for (int c = 0; c < 7; c++) {
        typeCombo->addItem(QString::fromUtf8("── %1 ──").arg(QString::fromUtf8(catNames[c])));
        int catIdx = typeCombo->count() - 1;
        // 分类标题：设为不可选
        if (comboModel) {
            QStandardItem* item = comboModel->item(catIdx);
            item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        }
        QModelIndex idx = typeCombo->model()->index(catIdx, 0);
        typeCombo->model()->setData(idx, QBrush(catColors[c].darker(150)), Qt::ForegroundRole);
        typeCombo->model()->setData(idx, QFont("Microsoft YaHei", 13, QFont::Bold), Qt::FontRole);

        for (const auto &entry : typeEntries) {
            if (entry.category == c) {
                typeCombo->addItem(entry.label, entry.type);
            }
        }
    }

    // 选中当前类型
    for (int i = 0; i < typeCombo->count(); i++) {
        if (typeCombo->itemData(i).toString() == type) {
            typeCombo->setCurrentIndex(i);
            break;
        }
    }

    connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, &action, typeCombo, index](int idx) {
        QString newType = typeCombo->itemData(idx).toString();
        if (newType.isEmpty() || newType == QString::fromStdString(action.type)) return;

        // 创建新的默认动作 (与ImGui版本一致)
        ScriptAction fresh;
        fresh.type = newType.toStdString();
        if (newType == "keyTap" || newType == "keyDown" || newType == "keyUp") { fresh.key = "A"; fresh.holdMs = 40; }
        else if (newType == "comboKey") { fresh.key = "A"; fresh.holdMs = 40; }
        else if (newType == "mouseClick") { fresh.mouseFlags = 0x0002; fresh.holdMs = 40; } // MOUSEEVENTF_LEFTDOWN
        else if (newType == "mouseDblClick") { fresh.mouseFlags = 0x0002; }
        else if (newType == "mouseDown") { fresh.mouseFlags = 0x0002; }
        else if (newType == "mouseUp") { fresh.mouseFlags = 0x0004; } // MOUSEEVENTF_LEFTUP
        else if (newType == "mouseWheel") { fresh.wheelDelta = 120; }
        else if (newType == "mouseMove" || newType == "mouseMoveTo") { fresh.moveMode = 2; fresh.jitterAmplitude = 2; fresh.pixelJitter = 10; }
        else if (newType == "mouseClickAt") { fresh.mouseFlags = 0x0002; fresh.holdMs = 40; fresh.moveMode = 2; fresh.jitterAmplitude = 2; fresh.pixelJitter = 10; }
        else if (newType == "delay") { fresh.delay = 40; fresh.holdMs = 0; }
        else if (newType == "varSet") { fresh.varName = "var1"; fresh.varValue = "0"; }
        else if (newType == "varCalc") { fresh.varName = "var1"; fresh.varOp = "+"; fresh.varValue = "1"; }
        else if (newType == "varInc" || newType == "varDec") { fresh.varName = "var1"; fresh.varValue = "1"; }
        else if (newType == "varRandom") { fresh.varName = "var1"; fresh.varMin = 0; fresh.varMax = 100; }
        else if (newType == "varInput") { fresh.varName = "var1"; }
        else if (newType == "setDetectArea") { fresh.detectAreaMode = 0; fresh.varName = "area"; }
        else if (newType == "varImage") { fresh.varName = "img1"; fresh.matchThreshold = 0.80f; }
        else if (newType == "yoloDetect") { fresh.varName = "pkm"; fresh.yoloConfThreshold = 0.5f; fresh.yoloNmsThreshold = 0.4f; }
        else if (newType == "audioDetect") { fresh.audioThreshold = 0.60f; fresh.audioListenMs = 3000; fresh.audioVar = "audioResult"; }
        else if (newType == "if") { fresh.condition.left = "var1"; fresh.condition.op = "=="; fresh.condition.right = "0"; }
        else if (newType == "while") { fresh.condition.left = "var1"; fresh.condition.op = "<"; fresh.condition.right = "10"; }
        else if (newType == "switch") { fresh.varName = "var1"; }
        else if (newType == "switchCase" || newType == "switchDefault") { fresh.caseValue = "0"; }
        else if (newType == "runScript" || newType == "stopScript") { fresh.targetScript = ""; }
        else if (newType == "randomRunScript") { fresh.syncMode = 0; }
        else if (newType == "mouseDrag") { fresh.dragEndX = "0"; fresh.dragEndY = "0"; fresh.moveDuration = 50; }
        else if (newType == "typeText") { fresh.text = ""; fresh.holdMs = 50; }
        else if (newType == "clipboard") { fresh.varOp = "copy"; fresh.varName = "clipData"; }
        else if (newType == "notify") { fresh.notifyType = 0; fresh.msgContent = ""; }
        else if (newType == "bringToFront") { fresh.windowTitle = ""; }

        action = fresh;
        m_editingIdx = index;
        refreshList();
        emit actionsChanged();
    });
    layout->addLayout(makeRow(QString::fromUtf8("类型"), typeCombo));

    // ---- 注释 ----
    auto *commentEdit = new QLineEdit(QString::fromStdString(action.comment));
    commentEdit->setFixedWidth(300);
    commentEdit->setPlaceholderText(QString::fromUtf8("可选：为这个动作添加注释说明"));
    connect(commentEdit, &QLineEdit::editingFinished, this, [this, &action, commentEdit, save, index]() {
        action.comment = commentEdit->text().toStdString();
        save();
        // 只更新该动作行的注释标签，避免重建整个列表导致滚动跳动
        int visualRow = index * 2;
        auto *item = (visualRow >= 0 && visualRow < m_actionList->count()) ? m_actionList->item(visualRow) : nullptr;
        if (item) {
            if (auto *widget = m_actionList->itemWidget(item)) {
                if (auto *cl = widget->findChild<QLabel*>("commentLabel")) {
                    if (!action.comment.empty()) {
                        cl->setText(QString::fromStdString(action.comment));
                        cl->show();
                    } else {
                        cl->hide();
                    }
                }
            }
        }
    });
    layout->addLayout(makeRow(QString::fromUtf8("注释"), commentEdit));

    // 概率触发（所有动作通用）
    auto *probSpin = new CustomSpinBox(action.probability, 0, 100);
    probSpin->setFixedWidth(100);
    connect(probSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
        action.probability = v; save();
    });
    layout->addLayout(makeRow(QString::fromUtf8("触发概率(%)"), probSpin));

    // ---- INPUT ACTIONS ----
    if (type == "keyTap" || type == "keyDown" || type == "keyUp") {
        auto *keyCombo = new QComboBox();
        keyCombo->addItems(getKeyList());
        keyCombo->setEditable(true);
        keyCombo->setFixedWidth(120);
        keyCombo->setCurrentText(QString::fromStdString(action.key));
        fixComboPopup(keyCombo);
        connect(keyCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
            action.key = t.toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("按键"), keyCombo));

        if (type == "keyTap") {
            auto *holdSpin = new CustomSpinBox(action.holdMs, 0, 10000);
            holdSpin->setFixedWidth(125);
            connect(holdSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
                action.holdMs = v; save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("按住(ms)"), holdSpin));
        }
    }
    else if (type == "comboKey") {
        // Modifiers
        auto *modRow = new QHBoxLayout();
        modRow->setSpacing(8);
        modRow->addWidget(new QLabel(QString::fromUtf8("修饰键:")));
        for (const auto &mod : QStringList{"Ctrl", "Alt", "Shift", "LWin"}) {
            auto *cb = new QCheckBox(mod);
            cb->setChecked(std::find(action.comboKeys.begin(), action.comboKeys.end(),
                                     mod.toStdString()) != action.comboKeys.end());
            connect(cb, &QCheckBox::toggled, this, [&, mod, save](bool checked) {
                auto &keys = action.comboKeys;
                auto it = std::find(keys.begin(), keys.end(), mod.toStdString());
                if (checked && it == keys.end()) keys.push_back(mod.toStdString());
                if (!checked && it != keys.end()) keys.erase(it);
                save();
            });
            modRow->addWidget(cb);
        }
        modRow->addStretch();
        layout->addLayout(modRow);

        auto *keyCombo = new QComboBox();
        keyCombo->addItems(getKeyList());
        keyCombo->setEditable(true);
        keyCombo->setFixedWidth(120);
        keyCombo->setCurrentText(QString::fromStdString(action.key));
        fixComboPopup(keyCombo);
        connect(keyCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
            action.key = t.toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("主键"), keyCombo));

        auto *holdSpin = new CustomSpinBox(action.holdMs, 0, 10000);
        holdSpin->setFixedWidth(125);
        connect(holdSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.holdMs = v; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("按住(ms)"), holdSpin));
    }
    else if (type == "mouseClick" || type == "mouseDblClick" ||
             type == "mouseDown" || type == "mouseUp") {
        // 根据 mouseFlags 判断当前按钮（与 ImGui 一致）
        static const unsigned long downFlags[] = {0x0002, 0x0008, 0x0020, 0x0080, 0x0080}; // LEFTDOWN, RIGHTDOWN, MIDDLEDOWN, XDOWN, XDOWN
        static const unsigned long upFlags[]   = {0x0004, 0x0010, 0x0040, 0x0100, 0x0100}; // LEFTUP, RIGHTUP, MIDDLEUP, XUP, XUP
        static const unsigned long mouseDatas[] = {0, 0, 0, 1, 2}; // XBUTTON1, XBUTTON2

        int btnIdx = 0;
        if (type == "mouseUp") {
            // mouseUp 用 UP 标志判断
            if (action.mouseFlags & 0x0020) btnIdx = 2;      // MIDDLEUP
            else if (action.mouseFlags & 0x0010) btnIdx = 1;  // RIGHTUP
            else if ((action.mouseFlags & 0x0100) && action.mouseData == 2) btnIdx = 4; // XBUTTON2
            else if ((action.mouseFlags & 0x0100) && action.mouseData == 1) btnIdx = 3; // XBUTTON1
        } else {
            // mouseClick/DblClick/Down 用 DOWN 标志判断
            if (action.mouseFlags & 0x0020) btnIdx = 2;      // MIDDLEDOWN
            else if (action.mouseFlags & 0x0008) btnIdx = 1;  // RIGHTDOWN
            else if ((action.mouseFlags & 0x0080) && action.mouseData == 2) btnIdx = 4; // XBUTTON2
            else if ((action.mouseFlags & 0x0080) && action.mouseData == 1) btnIdx = 3; // XBUTTON1
        }

        auto *btnCombo = new QComboBox();
        btnCombo->addItems(getMouseButtonList());
        btnCombo->setFixedWidth(100);
        fixComboPopup(btnCombo);
        btnCombo->setCurrentIndex(btnIdx);
        connect(btnCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save, type](int idx) {
            if (type == "mouseUp") {
                action.mouseFlags = upFlags[idx];
            } else {
                action.mouseFlags = downFlags[idx];
            }
            action.mouseData = mouseDatas[idx];
            save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("按钮"), btnCombo));

        if (type == "mouseClick" || type == "mouseDown") {
            auto *holdSpin = new CustomSpinBox(action.holdMs, 0, 10000);
            holdSpin->setFixedWidth(125);
            connect(holdSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
                action.holdMs = v; save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("按住(ms)"), holdSpin));
        }
    }
    else if (type == "mouseWheel") {
        // 从 wheelDelta 解析方向和格数（与 ImGui 一致：wheelDelta = 方向 × 格数 × 120）
        bool isUp = (action.wheelDelta >= 0);
        int notches = abs(action.wheelDelta) / 120;
        if (notches < 1) notches = 1;

        auto *dirCombo = new QComboBox();
        dirCombo->addItems({QString::fromUtf8("向上"), QString::fromUtf8("向下")});
        dirCombo->setFixedWidth(80);
        fixComboPopup(dirCombo);
        dirCombo->setCurrentIndex(isUp ? 0 : 1);
        connect(dirCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save](int idx) {
            int notches = abs(action.wheelDelta) / 120;
            if (notches < 1) notches = 1;
            action.wheelDelta = (idx == 0 ? 1 : -1) * notches * 120;
            save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("方向"), dirCombo));

        auto *deltaSpin = new CustomSpinBox(notches, 1, 100);
        deltaSpin->setFixedWidth(125);
        connect(deltaSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            bool up = (action.wheelDelta >= 0);
            action.wheelDelta = (up ? 1 : -1) * v * 120;
            save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("格数"), deltaSpin));
    }
    else if (type == "mouseMove" || type == "mouseMoveTo" || type == "mouseClickAt") {
        auto *xEdit = new QLineEdit(QString::fromStdString(action.x));
        xEdit->setFixedWidth(80);
        connect(xEdit, &QLineEdit::editingFinished, this, [&action, xEdit, save]() {
            action.x = xEdit->text().toStdString(); save();
        });
        auto *yEdit = new QLineEdit(QString::fromStdString(action.y));
        yEdit->setFixedWidth(80);
        connect(yEdit, &QLineEdit::editingFinished, this, [&action, yEdit, save]() {
            action.y = yEdit->text().toStdString(); save();
        });
        auto *xyRow = new QHBoxLayout();
        xyRow->setSpacing(6);
        auto *lbl = new QLabel(QString::fromUtf8("坐标"));
        lbl->setFixedWidth(80);
        lbl->setStyleSheet("font-size: 16px; color: #666673;");
        xyRow->addWidget(lbl);
        xyRow->addWidget(new QLabel("X:"));
        xyRow->addWidget(xEdit);
        xyRow->addWidget(new QLabel("Y:"));
        xyRow->addWidget(yEdit);
        if (type == "mouseMoveTo" || type == "mouseClickAt") {
            auto *pickBtn = new QPushButton(QString::fromUtf8("拾取坐标"));
            pickBtn->setStyleSheet("font-size: 13px; padding: 3px 8px;");
            connect(pickBtn, &QPushButton::clicked, this, [this, &action, xEdit, yEdit]() {
                auto *overlay = new CoordPickOverlay(this);
                // 查找主窗口
                QWidget *mainWin = nullptr;
                for (QWidget *w : QApplication::topLevelWidgets()) {
                    if (w->objectName() == "MainWindow") { mainWin = w; break; }
                }
                overlay->setMainWindow(mainWin);
                overlay->setEditorWindow(this);
                connect(overlay, &CoordPickOverlay::positionPicked, this,
                    [this, overlay, &action, xEdit, yEdit](int x, int y) {
                        // 物理屏幕坐标 → 脚本录制分辨率坐标
                        // 执行时 scaleCoordX/Y 会再缩放回物理坐标，这样录制和运行分辨率不同时也能正确适配
                        int screenW = GetSystemMetrics(SM_CXSCREEN);
                        int screenH = GetSystemMetrics(SM_CYSCREEN);
                        int rw = (m_recordW && *m_recordW > 0) ? *m_recordW : screenW;
                        int rh = (m_recordH && *m_recordH > 0) ? *m_recordH : screenH;
                        int baseX = (screenW > 0) ? (int)((long long)x * rw / screenW) : x;
                        int baseY = (screenH > 0) ? (int)((long long)y * rh / screenH) : y;
                        action.x = std::to_string(baseX);
                        action.y = std::to_string(baseY);
                        xEdit->setText(QString::number(baseX));
                        yEdit->setText(QString::number(baseY));
                        emit actionsChanged();
                        overlay->deleteLater();
                    });
                connect(overlay, &CoordPickOverlay::pickCancelled, overlay, &QObject::deleteLater);
                overlay->startPick();
            });
            xyRow->addWidget(pickBtn);
        }
        xyRow->addStretch();
        layout->addLayout(xyRow);

        auto *trajCombo = new QComboBox();
        trajCombo->addItems({
            QString::fromUtf8("平滑"), QString::fromUtf8("平滑+抖动")
        });
        fixComboPopup(trajCombo);
        trajCombo->setFixedWidth(120);
        // moveMode: 2=平滑, 3=平滑+抖动（与 ImGui 一致）
        trajCombo->setCurrentIndex((action.moveMode == 3 || action.moveMode == 1) ? 1 : 0);
        connect(trajCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save](int i) {
            action.moveMode = (i == 1) ? 3 : 2;
            save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("轨迹"), trajCombo));

        // 幅度：仅 moveMode==3（平滑+抖动）时显示
        if (action.moveMode == 3 || action.moveMode == 1) {
            auto *ampSpin = new CustomSpinBox(action.jitterAmplitude, 1, 100);
            ampSpin->setFixedWidth(125);
            connect(ampSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
                action.jitterAmplitude = v; save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("幅度"), ampSpin));
        }

        // 耗时：仅 moveMode>=2（平滑/平滑+抖动）时显示
        if (action.moveMode >= 2) {
            auto *durSpin = new CustomSpinBox(action.moveDuration, 1, 10000);
            durSpin->setFixedWidth(125);
            connect(durSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
                action.moveDuration = v; save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("耗时(ms)"), durSpin));
        }

        // 像素抖动：仅 mouseMoveTo/mouseClickAt 时显示
        if (type == "mouseMoveTo" || type == "mouseClickAt") {
            auto *pjSpin = new CustomSpinBox(action.pixelJitter, 0, 100);
            pjSpin->setFixedWidth(125);
            connect(pjSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
                action.pixelJitter = v; save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("坐标偏移(px)"), pjSpin));
        }

        if (type == "mouseClickAt") {
            // 根据 mouseFlags 判断当前按钮（与 ImGui 一致）
            static const unsigned long downFlags[] = {0x0002, 0x0008, 0x0020, 0x0080, 0x0080};
            static const unsigned long mouseDatas[] = {0, 0, 0, 1, 2};
            int btnIdx = 0;
            if (action.mouseFlags & 0x0020) btnIdx = 2;
            else if (action.mouseFlags & 0x0008) btnIdx = 1;
            else if ((action.mouseFlags & 0x0080) && action.mouseData == 2) btnIdx = 4;
            else if ((action.mouseFlags & 0x0080) && action.mouseData == 1) btnIdx = 3;

            auto *btnCombo = new QComboBox();
            btnCombo->addItems(getMouseButtonList());
            btnCombo->setFixedWidth(100);
            fixComboPopup(btnCombo);
            btnCombo->setCurrentIndex(btnIdx);
            connect(btnCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save](int idx) {
                action.mouseFlags = downFlags[idx];
                action.mouseData = mouseDatas[idx];
                save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("按钮"), btnCombo));
        }
    }
    else if (type == "mouseDrag") {
        auto *exEdit = new QLineEdit(QString::fromStdString(action.dragEndX));
        exEdit->setFixedWidth(100);
        exEdit->setPlaceholderText("终点X");
        connect(exEdit, &QLineEdit::editingFinished, this, [&action, exEdit, save]() {
            action.dragEndX = exEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("终点X"), exEdit));

        auto *eyEdit = new QLineEdit(QString::fromStdString(action.dragEndY));
        eyEdit->setFixedWidth(100);
        eyEdit->setPlaceholderText("终点Y");
        connect(eyEdit, &QLineEdit::editingFinished, this, [&action, eyEdit, save]() {
            action.dragEndY = eyEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("终点Y"), eyEdit));

        auto *modeCombo = new QComboBox();
        modeCombo->addItems({QString::fromUtf8("平滑"), QString::fromUtf8("抖动"), QString::fromUtf8("平滑+抖动")});
        modeCombo->setFixedWidth(100);
        fixComboPopup(modeCombo);
        modeCombo->setCurrentIndex(action.moveMode >= 2 ? 0 : action.moveMode);
        connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save](int idx) {
            action.moveMode = (idx == 0) ? 2 : idx; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("移动模式"), modeCombo));

        auto *durSpin = new CustomSpinBox(action.moveDuration, 1, 10000);
        durSpin->setFixedWidth(100);
        connect(durSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.moveDuration = v; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("耗时(ms)"), durSpin));
    }
    else if (type == "delay") {
        auto *delaySpin = new CustomSpinBox(action.delay, 0, 60000);
        delaySpin->setFixedWidth(100);
        connect(delaySpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.delay = v; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("延时(ms)"), delaySpin));
    }
    else if (type == "typeText") {
        auto *textEdit = new QLineEdit(QString::fromStdString(action.text));
        textEdit->setFixedWidth(300);
        textEdit->setPlaceholderText(QString::fromUtf8("要输入的文本（支持中文）"));
        connect(textEdit, &QLineEdit::editingFinished, this, [&action, textEdit, save]() {
            action.text = textEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("文本内容"), textEdit));

        auto *charDelaySpin = new CustomSpinBox(action.holdMs, 10, 5000);
        charDelaySpin->setFixedWidth(100);
        connect(charDelaySpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.holdMs = v; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("字符间隔(ms)"), charDelaySpin));
    }

    // ---- VARIABLE ACTIONS ----
    else if (type == "varSet" || type == "varCalc" || type == "varInc" ||
             type == "varDec" || type == "varRandom") {
        auto *nameEdit = new QLineEdit(QString::fromStdString(action.varName));
        nameEdit->setFixedWidth(120);
        nameEdit->setPlaceholderText("$varName");
        connect(nameEdit, &QLineEdit::editingFinished, this, [&action, nameEdit, save]() {
            action.varName = nameEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("变量名"), nameEdit));

        if (type == "varCalc") {
            auto *opCombo = new QComboBox();
            opCombo->addItems({"+", "-", "*", "/", "%", "="});
            opCombo->setFixedWidth(60);
            fixComboPopup(opCombo);
            connect(opCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
                action.varOp = t.toStdString(); save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("运算"), opCombo));
        }

        if (type != "varRandom") {
            auto *valEdit = new QLineEdit(QString::fromStdString(action.varValue));
            valEdit->setFixedWidth(120);
            connect(valEdit, &QLineEdit::editingFinished, this, [&action, valEdit, save]() {
                action.varValue = valEdit->text().toStdString(); save();
            });
            layout->addLayout(makeRow(
                type == "varSet" ? QString::fromUtf8("值") :
                type == "varCalc" ? QString::fromUtf8("值") :
                QString::fromUtf8("步长"), valEdit));
        }

        if (type == "varRandom") {
            auto *minSpin = new CustomSpinBox(action.varMin, -99999, 99999);
            minSpin->setFixedWidth(125);
            connect(minSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
                action.varMin = v; save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("最小"), minSpin));

            auto *maxSpin = new CustomSpinBox(action.varMax, -99999, 99999);
            maxSpin->setFixedWidth(125);
            connect(maxSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
                action.varMax = v; save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("最大"), maxSpin));
        }
    }
    else if (type == "varInput") {
        auto *nameEdit = new QLineEdit(QString::fromStdString(action.varName));
        nameEdit->setFixedWidth(120);
        nameEdit->setPlaceholderText("$varName");
        connect(nameEdit, &QLineEdit::editingFinished, this, [&action, nameEdit, save]() {
            action.varName = nameEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("变量名"), nameEdit));

        auto *promptEdit = new QLineEdit(QString::fromStdString(action.varPrompt));
        promptEdit->setFixedWidth(200);
        connect(promptEdit, &QLineEdit::editingFinished, this, [&action, promptEdit, save]() {
            action.varPrompt = promptEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("提示"), promptEdit));
    }
    else if (type == "clipboard") {
        auto *opCombo = new QComboBox();
        opCombo->addItems({QString::fromUtf8("读取到变量(copy)"), QString::fromUtf8("写入到剪贴板(paste)")});
        opCombo->setFixedWidth(180);
        opCombo->setCurrentIndex(action.varOp == "paste" ? 1 : 0);
        fixComboPopup(opCombo);
        connect(opCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save](int idx) {
            action.varOp = (idx == 1) ? "paste" : "copy"; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("操作"), opCombo));

        auto *nameEdit = new QLineEdit(QString::fromStdString(action.varName));
        nameEdit->setFixedWidth(150);
        nameEdit->setPlaceholderText("$varName");
        connect(nameEdit, &QLineEdit::editingFinished, this, [&action, nameEdit, save]() {
            action.varName = nameEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("变量名(copy用)"), nameEdit));

        auto *valEdit = new QLineEdit(QString::fromStdString(action.varValue));
        valEdit->setFixedWidth(250);
        valEdit->setPlaceholderText(QString::fromUtf8("写入内容(paste用, 支持$变量)"));
        connect(valEdit, &QLineEdit::editingFinished, this, [&action, valEdit, save]() {
            action.varValue = valEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("写入内容(paste用)"), valEdit));
    }

    // ---- FLOW ACTIONS ----
    else if (type == "if" || type == "while") {
        // 主条件行：条件 正常/取反 $var op value
        auto *mainCondRow = new QHBoxLayout();
        mainCondRow->setSpacing(6);

        auto *condLbl = new QLabel(QString::fromUtf8("条件"));
        condLbl->setStyleSheet("color: #666673; font-size: 13px;");
        mainCondRow->addWidget(condLbl);

        // 正常/取反按钮
        auto *normalBtn = new QPushButton(QString::fromUtf8("正常"));
        auto *invertBtn = new QPushButton(QString::fromUtf8("取反"));
        normalBtn->setFixedSize(50, 26);
        invertBtn->setFixedSize(50, 26);
        auto updateNotBtns = [&action, normalBtn, invertBtn]() {
            if (action.condition.not_) {
                normalBtn->setStyleSheet("QPushButton { background: #E8E8ED; border: none; border-radius: 3px; font-size: 11px; padding: 0px; margin: 0px; }");
                invertBtn->setStyleSheet("QPushButton { background: #C83C3C; color: white; border: none; border-radius: 3px; font-size: 11px; font-weight: 600; padding: 0px; margin: 0px; }");
            } else {
                normalBtn->setStyleSheet("QPushButton { background: #4D73F2; color: white; border: none; border-radius: 3px; font-size: 11px; font-weight: 600; padding: 0px; margin: 0px; }");
                invertBtn->setStyleSheet("QPushButton { background: #E8E8ED; border: none; border-radius: 3px; font-size: 11px; padding: 0px; margin: 0px; }");
            }
        };
        updateNotBtns();
        connect(normalBtn, &QPushButton::clicked, this, [&action, updateNotBtns, this]() {
            action.condition.not_ = false;
            updateNotBtns();
            emit actionsChanged();
        });
        connect(invertBtn, &QPushButton::clicked, this, [&action, updateNotBtns, this]() {
            action.condition.not_ = true;
            updateNotBtns();
            emit actionsChanged();
        });
        mainCondRow->addWidget(normalBtn);
        mainCondRow->addWidget(invertBtn);

        // left input
        auto *leftEdit = new QLineEdit(QString::fromStdString(action.condition.left));
        leftEdit->setFixedWidth(100);
        leftEdit->setPlaceholderText("$var");
        connect(leftEdit, &QLineEdit::editingFinished, this, [&action, leftEdit, save]() {
            action.condition.left = leftEdit->text().toStdString(); save();
        });
        mainCondRow->addWidget(leftEdit);

        // op combo
        auto *opCombo = new QComboBox();
        opCombo->addItems({"==", "!=", ">", "<", ">=", "<="});
        opCombo->setFixedWidth(60);
        fixComboPopup(opCombo);
        opCombo->setCurrentText(QString::fromStdString(action.condition.op));
        connect(opCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
            action.condition.op = t.toStdString(); save();
        });
        mainCondRow->addWidget(opCombo);

        // right input
        auto *rightEdit = new QLineEdit(QString::fromStdString(action.condition.right));
        rightEdit->setFixedWidth(100);
        connect(rightEdit, &QLineEdit::editingFinished, this, [&action, rightEdit, save]() {
            action.condition.right = rightEdit->text().toStdString(); save();
        });
        mainCondRow->addWidget(rightEdit);

        mainCondRow->addStretch();
        layout->addLayout(mainCondRow);

        // 子条件容器
        auto *subCondContainer = new QWidget();
        subCondContainer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
        subCondContainer->setContentsMargins(16, 0, 0, 0); // 缩进
        auto *subCondLayout = new QVBoxLayout(subCondContainer);
        subCondLayout->setContentsMargins(0, 4, 0, 4);
        subCondLayout->setSpacing(4);

        // 渲染子条件
        auto renderSubConditions = std::make_shared<std::function<void()>>();
        *renderSubConditions = [this, &action, subCondLayout, save, subCondContainer, renderSubConditions]() {
            // 清除旧的
            while (subCondLayout->count() > 0) {
                QLayoutItem *item = subCondLayout->takeAt(0);
                if (item->widget()) delete item->widget();
                delete item;
            }

            // 每个子条件
            for (int si = 0; si < (int)action.condition.conditions.size(); si++) {
                auto &sub = action.condition.conditions[si];
                auto *subRow = new QHBoxLayout();
                subRow->setContentsMargins(0, 0, 0, 0);
                subRow->setSpacing(4);

                // JOIN 操作符 + 文字（第一个用全局 combineOp，后续用自己的 joinOp）
                std::string curJoin;
                if (si == 0) {
                    curJoin = action.condition.combineOp.empty() ? "AND" : action.condition.combineOp;
                } else {
                    curJoin = sub.joinOp.empty() ? action.condition.combineOp : sub.joinOp;
                }
                bool isOr = (curJoin == "OR");

                // 文字标签
                auto *joinLbl = new QLabel(isOr ? QString::fromUtf8("─ 或者 ─") : QString::fromUtf8("─ 并且 ─"));
                joinLbl->setStyleSheet("color: #666673; font-size: 12px;");
                subRow->addWidget(joinLbl);

                // 下拉框
                auto *joinCombo = new QComboBox();
                joinCombo->addItems({"AND", "OR"});
                joinCombo->setFixedWidth(65);
                joinCombo->setCurrentText(QString::fromStdString(isOr ? "OR" : "AND"));
                joinCombo->setStyleSheet("font-size: 12px; min-height: 22px;");
                fixComboPopup(joinCombo);
                if (si == 0) {
                    // 第一个子条件：修改全局 combineOp
                    connect(joinCombo, &QComboBox::currentTextChanged, this, [&action, save, joinLbl](const QString &t) {
                        action.condition.combineOp = t.toStdString();
                        joinLbl->setText((t == "OR") ? QString::fromUtf8("─ 或者 ─") : QString::fromUtf8("─ 并且 ─"));
                        save();
                    });
                } else {
                    // 后续子条件：修改自己的 joinOp
                    connect(joinCombo, &QComboBox::currentTextChanged, this, [&sub, save, joinLbl](const QString &t) {
                        sub.joinOp = t.toStdString();
                        joinLbl->setText((t == "OR") ? QString::fromUtf8("─ 或者 ─") : QString::fromUtf8("─ 并且 ─"));
                        save();
                    });
                }
                subRow->addWidget(joinCombo);

                // 正常/取反
                auto *subNotBtn = new QPushButton(sub.not_ ? QString::fromUtf8("取反") : QString::fromUtf8("正常"));
                subNotBtn->setFixedSize(50, 26);
                subNotBtn->setStyleSheet(sub.not_ ?
                    "QPushButton { background: #C83C3C; color: white; border: none; border-radius: 3px; font-size: 11px; font-weight: 600; padding: 0px; margin: 0px; }" :
                    "QPushButton { background: #4D73F2; color: white; border: none; border-radius: 3px; font-size: 11px; font-weight: 600; padding: 0px; margin: 0px; }");
                connect(subNotBtn, &QPushButton::clicked, this, [subNotBtn, &sub, save]() {
                    sub.not_ = !sub.not_;
                    subNotBtn->setText(sub.not_ ? QString::fromUtf8("取反") : QString::fromUtf8("正常"));
                    subNotBtn->setStyleSheet(sub.not_ ?
                        "QPushButton { background: #C83C3C; color: white; border: none; border-radius: 3px; font-size: 11px; font-weight: 600; padding: 0px; margin: 0px; }" :
                        "QPushButton { background: #4D73F2; color: white; border: none; border-radius: 3px; font-size: 11px; font-weight: 600; padding: 0px; margin: 0px; }");
                    save();
                });
                subRow->addWidget(subNotBtn);

                // left
                auto *subLeftEdit = new QLineEdit(QString::fromStdString(sub.left));
                subLeftEdit->setFixedWidth(100);
                subLeftEdit->setPlaceholderText("$var");
                connect(subLeftEdit, &QLineEdit::editingFinished, this, [&sub, subLeftEdit, save]() {
                    sub.left = subLeftEdit->text().toStdString(); save();
                });
                subRow->addWidget(subLeftEdit);

                // op
                auto *subOpCombo = new QComboBox();
                subOpCombo->addItems({"==", "!=", ">", "<", ">=", "<="});
                subOpCombo->setFixedWidth(60);
                subOpCombo->setCurrentText(QString::fromStdString(sub.op));
                subOpCombo->setStyleSheet("font-size: 12px; min-height: 22px;");
                fixComboPopup(subOpCombo);
                connect(subOpCombo, &QComboBox::currentTextChanged, this, [&sub, save](const QString &t) {
                    sub.op = t.toStdString(); save();
                });
                subRow->addWidget(subOpCombo);

                // right
                auto *subRightEdit = new QLineEdit(QString::fromStdString(sub.right));
                subRightEdit->setFixedWidth(100);
                connect(subRightEdit, &QLineEdit::editingFinished, this, [&sub, subRightEdit, save]() {
                    sub.right = subRightEdit->text().toStdString(); save();
                });
                subRow->addWidget(subRightEdit);

                // 删除
                auto *delBtn = new QPushButton("×");
                delBtn->setFixedSize(22, 22);
                delBtn->setStyleSheet("QPushButton { background: #E64040; color: white; border: none; border-radius: 3px; font-size: 14px; } QPushButton:hover { background: #F05050; }");
                int idx = si;
                connect(delBtn, &QPushButton::clicked, this, [this, &action, idx, save, renderSubConditions]() {
                    if (idx >= 0 && idx < (int)action.condition.conditions.size()) {
                        action.condition.conditions.erase(action.condition.conditions.begin() + idx);
                        save();
                        (*renderSubConditions)();
                    }
                });
                subRow->addWidget(delBtn);

                subRow->addStretch();

                auto *subRowWidget = new QWidget();
                subRowWidget->setLayout(subRow);
                subRowWidget->setFixedHeight(28);
                subCondLayout->addWidget(subRowWidget);
            }

            // 更新容器大小
            subCondContainer->adjustSize();
            QTimer::singleShot(0, this, [this, subCondContainer]() {
                subCondContainer->adjustSize();
                for (int i = 0; i < m_actionList->count(); i++) {
                    QWidget *w = m_actionList->itemWidget(m_actionList->item(i));
                    if (w && w->isAncestorOf(subCondContainer)) {
                        QListWidgetItem *item = m_actionList->item(i);
                        w->adjustSize();
                        item->setSizeHint(w->sizeHint());
                        break;
                    }
                }
            });
        };
        (*renderSubConditions)();
        layout->addWidget(subCondContainer);

        // 添加子条件按钮
        auto *addSubBtn = new QPushButton(QString::fromUtf8("+ 添加子条件"));
        addSubBtn->setStyleSheet("QPushButton { background: #4D73F2; color: white; border: none; border-radius: 4px; font-size: 12px; padding: 4px 8px; } QPushButton:hover { background: #7394FF; }");
        connect(addSubBtn, &QPushButton::clicked, this, [this, &action, save, renderSubConditions]() {
            ScriptCondition sub;
            sub.left = "var1";
            sub.op = "==";
            sub.right = "0";
            sub.joinOp = action.condition.conditions.empty() ? "" : "AND";
            action.condition.conditions.push_back(sub);
            save();
            (*renderSubConditions)();
        });
        layout->addWidget(addSubBtn);
    }
    else if (type == "switch") {
        auto *nameEdit = new QLineEdit(QString::fromStdString(action.varName));
        nameEdit->setFixedWidth(120);
        nameEdit->setPlaceholderText("$varName");
        connect(nameEdit, &QLineEdit::editingFinished, this, [&action, nameEdit, save]() {
            action.varName = nameEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("变量名"), nameEdit));
    }
    else if (type == "switchCase") {
        auto *valEdit = new QLineEdit(QString::fromStdString(action.caseValue));
        valEdit->setFixedWidth(120);
        connect(valEdit, &QLineEdit::editingFinished, this, [&action, valEdit, save]() {
            action.caseValue = valEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("匹配值"), valEdit));
    }
    else if (type == "loop") {
        auto *lcSpin = new CustomSpinBox(action.loopCount, 1, 999999);
        lcSpin->setFixedWidth(125);
        connect(lcSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.loopCount = v; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("循环次数"), lcSpin));
    }

    // ---- VISION ACTIONS ----
    else if (type == "varImage") {
        // 模板预览缩略图（紧凑型，嵌在路径行内）
        auto *previewLabel = new QLabel;
        previewLabel->setFixedSize(80, 60);
        previewLabel->setStyleSheet("border: 1px solid #ddd; border-radius: 4px; background: #f8f8f8; font-size: 11px; color: #999;");
        previewLabel->setAlignment(Qt::AlignCenter);
        previewLabel->setScaledContents(false);
        auto refreshPreview = [previewLabel](const QString &tplName) {
            if (tplName.isEmpty()) {
                previewLabel->clear(); previewLabel->setText(QString::fromUtf8("无"));
                previewLabel->setToolTip(QString::fromUtf8("未选择模板"));
                return;
            }
            QString fullPath = QCoreApplication::applicationDirPath() + "/scripts/templates/" + tplName;
            QPixmap pix(fullPath);
            if (!pix.isNull()) {
                previewLabel->setPixmap(pix.scaled(previewLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                previewLabel->setToolTip(fullPath + QString(" (%1x%2)").arg(pix.width()).arg(pix.height()));
            } else {
                previewLabel->clear(); previewLabel->setText(QString::fromUtf8("失败"));
                previewLabel->setToolTip(QString::fromUtf8("加载失败: ") + fullPath);
            }
        };
        refreshPreview(QString::fromStdString(action.templatePath));

        // 模板下拉（扫描 scripts/templates/ 目录）
        auto *tplCombo = new QComboBox();
        tplCombo->setFixedWidth(200);
        tplCombo->setEditable(true);
        auto templates = ListTemplateFiles();
        for (const auto &f : templates) {
            tplCombo->addItem(QString::fromStdString(f));
        }
        tplCombo->setCurrentText(QString::fromStdString(action.templatePath));
        fixComboPopup(tplCombo);
        connect(tplCombo, &QComboBox::currentTextChanged, this, [&action, save, refreshPreview](const QString &t) {
            action.templatePath = t.toStdString();
            refreshPreview(t);
            save();
        });
        auto *tplRow = new QHBoxLayout();
        tplRow->addWidget(new QLabel(QString::fromUtf8("模板")));
        tplRow->addWidget(previewLabel);
        tplRow->addWidget(tplCombo);
        auto *capBtn = new QPushButton(QString::fromUtf8("截图"));
        capBtn->setStyleSheet("font-size: 13px; padding: 3px 8px;");
        connect(capBtn, &QPushButton::clicked, this, [this, &action, tplCombo, refreshPreview]() {
            // Store main window reference (MainWindow inherits QMainWindow)
            QMainWindow *mainWin = nullptr;
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (w->isWindow() && w != this && qobject_cast<QMainWindow*>(w)) {
                    mainWin = qobject_cast<QMainWindow*>(w);
                    break;
                }
            }

            auto *overlay = new OverlayWidget(OverlayWidget::RegionCapture, nullptr);
            connect(overlay, &OverlayWidget::finished, this,
                [this, overlay, &action, tplCombo, mainWin, refreshPreview](bool confirmed) {
                    if (confirmed) {
                        QRect region = overlay->selectedRegion();
                        // Close overlay completely
                        overlay->close();
                        overlay->hide();
                        QApplication::processEvents();
                        // Wait for screen to be ready
                        QTimer::singleShot(200, this, [this, region, &action, tplCombo, overlay, mainWin, refreshPreview]() {
                            QString templatesDir = QCoreApplication::applicationDirPath() + "/scripts/templates/";
                            QDir().mkpath(templatesDir);
                            QString filename = QString("cap_%1.png").arg(QDateTime::currentMSecsSinceEpoch());
                            QString savePath = templatesDir + filename;
                            QScreen *screen = QApplication::primaryScreen();
                            if (screen) {
                                QPixmap pixmap = screen->grabWindow(0, region.x(), region.y(),
                                                                    region.width(), region.height());
                                pixmap.save(savePath, "PNG");
                                action.templatePath = filename.toStdString();
                                tplCombo->setCurrentText(filename);
                                refreshPreview(filename);
                                emit actionsChanged();
                            }
                            // Restore main window and action editor
                            if (mainWin) {
                                mainWin->showNormal();
                                mainWin->raise();
                            }
                            showNormal();
                            raise();
                            activateWindow();
                            delete overlay;
                        });
                    } else {
                        overlay->close();
                        overlay->hide();
                        QApplication::processEvents();
                        // Restore main window and action editor
                        if (mainWin) {
                            mainWin->showNormal();
                            mainWin->raise();
                        }
                        showNormal();
                        raise();
                        activateWindow();
                        delete overlay;
                    }
                });

            // Minimize both windows
            if (mainWin) mainWin->showMinimized();
            showMinimized();
            QApplication::processEvents();
        });
        tplRow->addWidget(capBtn);
        tplRow->addStretch();
        layout->addLayout(tplRow);

        // 匹配模式（放在阈值前面，切换时调整阈值范围和标签）
        auto *modeCombo = new QComboBox();
        modeCombo->addItems({QString::fromUtf8("模板匹配 (NCC)"), QString::fromUtf8("特征点匹配 (ORB)")});
        modeCombo->setFixedWidth(180);
        modeCombo->setCurrentIndex(action.matchMode);
        fixComboPopup(modeCombo);
        layout->addLayout(makeRow(QString::fromUtf8("匹配模式"), modeCombo));

        // 阈值（NCC: 50~100 表示百分比; ORB: 5~100 表示匹配点数）
        int initThr = (action.matchMode == 1) ? (int)action.matchThreshold : (int)(action.matchThreshold * 100);
        int thrMin = (action.matchMode == 1) ? 1 : 50;
        auto *thrSpin = new CustomSpinBox(initThr, thrMin, 100);
        thrSpin->setFixedWidth(125);
        connect(thrSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.matchThreshold = (action.matchMode == 1) ? (float)v : (v / 100.0f);
            save();
        });
        layout->addLayout(makeRow(action.matchMode == 1 ? QString::fromUtf8("匹配点数") : QString::fromUtf8("阈值(%)"), thrSpin));

        connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save, thrSpin](int idx) {
            action.matchMode = idx;
            if (idx == 1) {
                // 切到ORB: 阈值改为匹配点数
                thrSpin->setRange(1, 100);
                action.matchThreshold = 10.0f;
                thrSpin->setValue(10);
            } else {
                // 切到NCC: 阈值改为百分比
                thrSpin->setRange(50, 100);
                action.matchThreshold = 0.80f;
                thrSpin->setValue(80);
            }
            save();
        });

        auto *outEdit = new QLineEdit(QString::fromStdString(action.varName));
        outEdit->setFixedWidth(120);
        outEdit->setPlaceholderText("$result");
        connect(outEdit, &QLineEdit::editingFinished, this, [&action, outEdit, save]() {
            action.varName = outEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("输出到"), outEdit));
        // 输出变量说明
        auto *outHint = new QLabel(QString::fromUtf8("→ $name_found / $name_x / $name_y / $name_w / $name_h / $name_score"));
        outHint->setStyleSheet("font-size: 12px; color: #A6A6B3;");
        layout->addWidget(outHint);
        // 检测区域模式
        auto *daModeCombo = new QComboBox();
        daModeCombo->addItems({QString::fromUtf8("全屏"), QString::fromUtf8("窗口"), QString::fromUtf8("框选区域"), QString::fromUtf8("多区域")});
        daModeCombo->setFixedWidth(100);
        daModeCombo->setCurrentIndex(qBound(0, action.detectAreaMode, 3));
        fixComboPopup(daModeCombo);
        connect(daModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save, this](int i) {
            action.detectAreaMode = i; save();
            QTimer::singleShot(0, this, &ActionEditorWindow::refreshList);
        });
        layout->addLayout(makeRow(QString::fromUtf8("检测区域"), daModeCombo));

        // 窗口模式：进程选择
        if (action.detectAreaMode == 1) {
            auto *procCombo = new QComboBox();
            procCombo->setFixedWidth(200);
            procCombo->setEditable(true);
            procCombo->setPlaceholderText(QString::fromUtf8("选择进程..."));
            std::vector<std::string> procNames;
            EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                if (!IsWindowVisible(hwnd)) return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                if (hp) {
                    wchar_t wpname[MAX_PATH] = {};
                    DWORD sz = MAX_PATH;
                    if (QueryFullProcessImageNameW(hp, 0, wpname, &sz)) {
                        const wchar_t* bn = wcsrchr(wpname, L'\\');
                        if (!bn) bn = wpname; else bn++;
                        if (bn[0]) {
                            // 转UTF-8存入vector
                            int len = WideCharToMultiByte(CP_UTF8, 0, bn, -1, nullptr, 0, nullptr, nullptr);
                            std::string name(len - 1, '\0');
                            WideCharToMultiByte(CP_UTF8, 0, bn, -1, &name[0], len, nullptr, nullptr);
                            reinterpret_cast<std::vector<std::string>*>(lp)->push_back(name);
                        }
                    }
                    CloseHandle(hp);
                }
                return TRUE;
            }, reinterpret_cast<LPARAM>(&procNames));
            std::sort(procNames.begin(), procNames.end());
            procNames.erase(std::unique(procNames.begin(), procNames.end()), procNames.end());
            for (const auto &pn : procNames) procCombo->addItem(QString::fromStdString(pn));
            procCombo->setCurrentText(QString::fromStdString(action.windowTitle));
            fixComboPopup(procCombo);
            connect(procCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
                action.windowTitle = t.toStdString(); save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("进程"), procCombo));
        }

        // 框选模式：框选按钮 + 坐标输入
        if (action.detectAreaMode == 2) {
            auto *regionRow = new QHBoxLayout();
            regionRow->setSpacing(6);
            auto *pickBtn = new QPushButton(QString::fromUtf8("框选"));
            pickBtn->setStyleSheet("font-size: 13px; padding: 3px 8px; background: #4D73F2; color: white; border-radius: 4px;");
            auto *sxSpin = new CustomSpinBox(action.searchX, 0, 9999);
            auto *sySpin = new CustomSpinBox(action.searchY, 0, 9999);
            auto *swSpin = new CustomSpinBox(action.searchW, 0, 9999);
            auto *shSpin = new CustomSpinBox(action.searchH, 0, 9999);
            sxSpin->setFixedWidth(125); sySpin->setFixedWidth(125);
            swSpin->setFixedWidth(125); shSpin->setFixedWidth(125);
            connect(sxSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchX = v; save(); });
            connect(sySpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchY = v; save(); });
            connect(swSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchW = v; save(); });
            connect(shSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchH = v; save(); });
            connect(pickBtn, &QPushButton::clicked, this, [this, &action, sxSpin, sySpin, swSpin, shSpin, save]() {
                auto *overlay = new OverlayWidget(OverlayWidget::RegionCapture, this);
                QWidget *mainWin = nullptr;
                for (QWidget *w : QApplication::topLevelWidgets()) {
                    if (w->objectName() == "MainWindow") { mainWin = w; break; }
                }
                connect(overlay, &OverlayWidget::finished, this,
                    [this, overlay, &action, sxSpin, sySpin, swSpin, shSpin, save, mainWin](bool confirmed) {
                        if (confirmed) {
                            QRect r = overlay->selectedRegion();
                            action.searchX = r.x(); action.searchY = r.y();
                            action.searchW = r.width(); action.searchH = r.height();
                            sxSpin->setValue(r.x()); sySpin->setValue(r.y());
                            swSpin->setValue(r.width()); shSpin->setValue(r.height());
                            save();
                        }
                        overlay->deleteLater();
                        if (mainWin) { mainWin->showNormal(); mainWin->raise(); }
                        showNormal();
                        raise();
                    });
                if (mainWin) mainWin->showMinimized();
                showMinimized();
                QTimer::singleShot(300, overlay, [overlay]() { overlay->showFullScreen(); });
            });
            regionRow->addWidget(pickBtn);
            regionRow->addWidget(new QLabel("X:")); regionRow->addWidget(sxSpin);
            regionRow->addWidget(new QLabel("Y:")); regionRow->addWidget(sySpin);
            regionRow->addWidget(new QLabel("W:")); regionRow->addWidget(swSpin);
            regionRow->addWidget(new QLabel("H:")); regionRow->addWidget(shSpin);
            regionRow->addStretch();
            layout->addLayout(regionRow);
        }

        // ============ 多区域模式 (detectAreaMode == 3) ============
        if (action.detectAreaMode == 3) {
            auto *multiHdr = new QHBoxLayout();
            auto *multiLbl = new QLabel(QString::fromUtf8("多区域列表"));
            multiLbl->setStyleSheet("color:#666673;");
            multiHdr->addWidget(multiLbl);
            auto *addBtn = new QPushButton(QString::fromUtf8("+ 添加区域"));
            addBtn->setStyleSheet("QPushButton{background:#4D73F2;color:white;padding:4px 12px;border-radius:4px;}"
                                  "QPushButton:hover{background:#7394FF;}");
            multiHdr->addWidget(addBtn);
            multiHdr->addStretch();
            layout->addLayout(multiHdr);

            // 用容器 widget 持有所有区域行，便于整体重建
            auto *regionsContainer = new QWidget();
            regionsContainer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
            auto *regionsLayout = new QVBoxLayout(regionsContainer);
            regionsLayout->setContentsMargins(0,0,0,0);
            regionsLayout->setSpacing(4);
            regionsLayout->setAlignment(Qt::AlignLeft);
            layout->addWidget(regionsContainer, 0, Qt::AlignLeft);

            // 用 shared_ptr 包装，以便嵌套 lambda 可以按值捕获
            auto rebuildFn = std::make_shared<std::function<void()>>();
            *rebuildFn = [&action, regionsLayout, regionsContainer, save, rebuildFn, this]() {
                // 清空旧的
                QLayoutItem *child;
                while ((child = regionsLayout->takeAt(0)) != nullptr) {
                    if (child->widget()) child->widget()->deleteLater();
                    delete child;
                }
                // 逐区域渲染
                for (int ri = 0; ri < (int)action.regions.size(); ri++) {
                    auto &r = action.regions[ri];
                    auto *row = new QHBoxLayout();
                    row->setContentsMargins(0, 0, 0, 0);
                    row->setSpacing(2);

                    // 选区N
                    auto *regionLbl = new QLabel(QString::fromUtf8("选区%1").arg(ri + 1));
                    regionLbl->setStyleSheet("color:#666673;");
                    row->addWidget(regionLbl);

                    int rxCap = ri;

                    // X
                    auto *xLbl = new QLabel("X");
                    xLbl->setStyleSheet("color:#999;");
                    row->addWidget(xLbl);
                    auto *xSpin = new CustomSpinBox(r.x, 0, 9999);
                    xSpin->setFixedWidth(125);
                    connect(xSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].x = v; save(); }
                    });
                    row->addWidget(xSpin);

                    // Y
                    auto *yLbl = new QLabel("Y");
                    yLbl->setStyleSheet("color:#999;");
                    row->addWidget(yLbl);
                    auto *ySpin = new CustomSpinBox(r.y, 0, 9999);
                    ySpin->setFixedWidth(125);
                    connect(ySpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].y = v; save(); }
                    });
                    row->addWidget(ySpin);

                    // W
                    auto *wLbl = new QLabel("W");
                    wLbl->setStyleSheet("color:#999;");
                    row->addWidget(wLbl);
                    auto *wSpin = new CustomSpinBox(r.w, 0, 9999);
                    wSpin->setFixedWidth(125);
                    connect(wSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].w = v; save(); }
                    });
                    row->addWidget(wSpin);

                    // H
                    auto *hLbl = new QLabel("H");
                    hLbl->setStyleSheet("color:#999;");
                    row->addWidget(hLbl);
                    auto *hSpin = new CustomSpinBox(r.h, 0, 9999);
                    hSpin->setFixedWidth(125);
                    connect(hSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].h = v; save(); }
                    });
                    row->addWidget(hSpin);

                    // 框选按钮（每个区域都可单独框选）
                    auto *pickBtn = new QPushButton(QString::fromUtf8("框选"));
                    pickBtn->setStyleSheet("QPushButton{background:#E8E8ED;color:#212126;padding:4px 10px;border-radius:4px;}"
                                           "QPushButton:hover{background:#D8D8DD;}");
                    connect(pickBtn, &QPushButton::clicked, this, [&action, rxCap, rebuildFn, save, this]() {
                        auto *overlay = new OverlayWidget(OverlayWidget::RegionCapture, this);
                        QWidget *mainWin = nullptr;
                        for (QWidget *w : QApplication::topLevelWidgets()) {
                            if (w->objectName() == "MainWindow") { mainWin = w; break; }
                        }
                        connect(overlay, &OverlayWidget::finished, this,
                            [this, overlay, &action, rxCap, rebuildFn, save, mainWin](bool confirmed) {
                                if (confirmed && rxCap < (int)action.regions.size()) {
                                    QRect rect = overlay->selectedRegion();
                                    action.regions[rxCap].x = rect.x();
                                    action.regions[rxCap].y = rect.y();
                                    action.regions[rxCap].w = rect.width();
                                    action.regions[rxCap].h = rect.height();
                                    save();
                                    (*rebuildFn)();
                                }
                                overlay->deleteLater();
                                if (mainWin) { mainWin->showNormal(); mainWin->raise(); }
                                showNormal();
                                raise();
                            });
                        if (mainWin) mainWin->showMinimized();
                        showMinimized();
                        QTimer::singleShot(300, overlay, [overlay]() { overlay->showFullScreen(); });
                    });
                    row->addWidget(pickBtn);

                    // 排除/检测切换按钮
                    auto *modeBtn = new QPushButton(r.exclude ? QString::fromUtf8("排除")
                                                               : QString::fromUtf8("检测"));
                    modeBtn->setFixedWidth(55);
                    modeBtn->setStyleSheet(r.exclude
                        ? "QPushButton{background:#B33333;color:white;padding:4px;border-radius:4px;}"
                        : "QPushButton{background:#3380CC;color:white;padding:4px;border-radius:4px;}");
                    connect(modeBtn, &QPushButton::clicked, this, [&action, rxCap, modeBtn, save]() {
                        if (rxCap < (int)action.regions.size()) {
                            action.regions[rxCap].exclude = !action.regions[rxCap].exclude;
                            modeBtn->setText(action.regions[rxCap].exclude ? QString::fromUtf8("排除")
                                                                            : QString::fromUtf8("检测"));
                            modeBtn->setStyleSheet(action.regions[rxCap].exclude
                                ? "QPushButton{background:#B33333;color:white;padding:4px;border-radius:4px;}"
                                : "QPushButton{background:#3380CC;color:white;padding:4px;border-radius:4px;}");
                            save();
                        }
                    });
                    row->addWidget(modeBtn);

                    // 删除按钮
                    auto *delBtn = new QPushButton(QString::fromUtf8("×"));
                    delBtn->setFixedWidth(30);
                    delBtn->setStyleSheet("QPushButton{background:#8C2626;color:white;padding:4px;border-radius:4px;}"
                                          "QPushButton:hover{background:#A63030;}");
                    connect(delBtn, &QPushButton::clicked, this, [&action, rxCap, rebuildFn, save]() {
                        if (rxCap < (int)action.regions.size()) {
                            action.regions.erase(action.regions.begin() + rxCap);
                            save();
                            (*rebuildFn)();
                        }
                    });
                    row->addWidget(delBtn);

                    auto *rowWidget = new QWidget();
                    rowWidget->setLayout(row);
                    rowWidget->setFixedHeight(36);
                    regionsLayout->addWidget(rowWidget);
                }
                // 更新容器和列表项高度
                regionsContainer->adjustSize();
                regionsContainer->updateGeometry();
                // 强制更新整个 panel 布局
                if (QWidget *panel = regionsContainer->parentWidget()) {
                    if (panel->layout()) panel->layout()->invalidate();
                }
                // 延迟更新 QListWidgetItem 的 sizeHint，让布局系统先完成计算
                QTimer::singleShot(0, this, [this, regionsContainer]() {
                    regionsContainer->adjustSize();
                    for (int i = 0; i < m_actionList->count(); i++) {
                        QWidget *w = m_actionList->itemWidget(m_actionList->item(i));
                        if (w && w->isAncestorOf(regionsContainer)) {
                            QListWidgetItem *item = m_actionList->item(i);
                            w->adjustSize();
                            item->setSizeHint(w->sizeHint());
                            break;
                        }
                    }
                });
            };

            // "+ 添加区域" 按钮
            connect(addBtn, &QPushButton::clicked, this, [&action, rebuildFn, save]() {
                action.regions.push_back(DetectRegion());
                save();
                (*rebuildFn)();
            });

            // 首次渲染
            (*rebuildFn)();
        }
    }
    else if (type == "yoloDetect") {
        // 模型下拉（扫描 scripts/models/ 目录）
        auto *modelCombo = new QComboBox();
        modelCombo->setFixedWidth(200);
        modelCombo->setEditable(true);
        auto models = YoloScanModelsFromDir(QCoreApplication::applicationDirPath().toStdString() + "/scripts/models/");
        for (const auto &m : models) {
            modelCombo->addItem(QString::fromStdString(m.name));
        }
        modelCombo->setCurrentText(QString::fromStdString(action.yoloModel));
        fixComboPopup(modelCombo);
        connect(modelCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
            action.yoloModel = t.toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("模型"), modelCombo));

        auto *targetEdit = new QLineEdit(QString::fromStdString(action.yoloTargetClass));
        targetEdit->setFixedWidth(150);
        connect(targetEdit, &QLineEdit::editingFinished, this, [&action, targetEdit, save]() {
            action.yoloTargetClass = targetEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("目标"), targetEdit));

        auto *confSpin = new CustomSpinBox((int)(action.yoloConfThreshold * 100), 10, 100);
        confSpin->setFixedWidth(125);
        connect(confSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.yoloConfThreshold = v / 100.0f; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("置信度(%)"), confSpin));

        auto *nmsSpin = new CustomSpinBox((int)(action.yoloNmsThreshold * 100), 10, 100);
        nmsSpin->setFixedWidth(125);
        connect(nmsSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.yoloNmsThreshold = v / 100.0f; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("重叠过滤(%)"), nmsSpin));

        auto *strategyCombo = new QComboBox();
        strategyCombo->addItems({
            QString::fromUtf8("距离最近"), QString::fromUtf8("距离最远"),
            QString::fromUtf8("面积最大"), QString::fromUtf8("面积最小"),
            QString::fromUtf8("最高置信度")
        });
        strategyCombo->setFixedWidth(125);
        strategyCombo->setCurrentIndex(qBound(0, action.targetStrategy, 4));
        fixComboPopup(strategyCombo);
        connect(strategyCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save](int i) {
            action.targetStrategy = i; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("目标策略"), strategyCombo));

        auto *prefixEdit = new QLineEdit(QString::fromStdString(action.varName));
        prefixEdit->setFixedWidth(120);
        prefixEdit->setPlaceholderText("$prefix");
        connect(prefixEdit, &QLineEdit::editingFinished, this, [&action, prefixEdit, save]() {
            action.varName = prefixEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("前缀"), prefixEdit));
        // 输出变量说明
        auto *prefixHint = new QLabel(QString::fromUtf8("→ $p_found / $p_x/y/w/h / $p_near_x/y/w/h / $p_count / $p_conf"));
        prefixHint->setStyleSheet("font-size: 12px; color: #A6A6B3;");
        layout->addWidget(prefixHint);

        // 检测区域模式
        auto *daModeCombo = new QComboBox();
        daModeCombo->addItems({QString::fromUtf8("全屏"), QString::fromUtf8("窗口"), QString::fromUtf8("框选区域"), QString::fromUtf8("多区域")});
        daModeCombo->setFixedWidth(100);
        daModeCombo->setCurrentIndex(qBound(0, action.detectAreaMode, 3));
        fixComboPopup(daModeCombo);
        connect(daModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save, this](int i) {
            action.detectAreaMode = i; save();
            QTimer::singleShot(0, this, &ActionEditorWindow::refreshList);
        });
        layout->addLayout(makeRow(QString::fromUtf8("检测区域"), daModeCombo));

        // 窗口模式：进程选择
        if (action.detectAreaMode == 1) {
            auto *procCombo = new QComboBox();
            procCombo->setFixedWidth(200);
            procCombo->setEditable(true);
            procCombo->setPlaceholderText(QString::fromUtf8("选择进程..."));
            std::vector<std::string> procNames;
            EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                if (!IsWindowVisible(hwnd)) return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                if (hp) {
                    wchar_t wpname[MAX_PATH] = {};
                    DWORD sz = MAX_PATH;
                    if (QueryFullProcessImageNameW(hp, 0, wpname, &sz)) {
                        const wchar_t* bn = wcsrchr(wpname, L'\\');
                        if (!bn) bn = wpname; else bn++;
                        if (bn[0]) {
                            // 转UTF-8存入vector
                            int len = WideCharToMultiByte(CP_UTF8, 0, bn, -1, nullptr, 0, nullptr, nullptr);
                            std::string name(len - 1, '\0');
                            WideCharToMultiByte(CP_UTF8, 0, bn, -1, &name[0], len, nullptr, nullptr);
                            reinterpret_cast<std::vector<std::string>*>(lp)->push_back(name);
                        }
                    }
                    CloseHandle(hp);
                }
                return TRUE;
            }, reinterpret_cast<LPARAM>(&procNames));
            std::sort(procNames.begin(), procNames.end());
            procNames.erase(std::unique(procNames.begin(), procNames.end()), procNames.end());
            for (const auto &pn : procNames) procCombo->addItem(QString::fromStdString(pn));
            procCombo->setCurrentText(QString::fromStdString(action.windowTitle));
            fixComboPopup(procCombo);
            connect(procCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
                action.windowTitle = t.toStdString(); save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("进程"), procCombo));
        }

        // 框选模式：框选按钮 + 坐标输入
        if (action.detectAreaMode == 2) {
            auto *regionRow = new QHBoxLayout();
            regionRow->setSpacing(6);
            auto *pickBtn = new QPushButton(QString::fromUtf8("框选"));
            pickBtn->setStyleSheet("font-size: 13px; padding: 3px 8px; background: #4D73F2; color: white; border-radius: 4px;");
            auto *sxSpin = new CustomSpinBox(action.searchX, 0, 9999);
            auto *sySpin = new CustomSpinBox(action.searchY, 0, 9999);
            auto *swSpin = new CustomSpinBox(action.searchW, 0, 9999);
            auto *shSpin = new CustomSpinBox(action.searchH, 0, 9999);
            sxSpin->setFixedWidth(125); sySpin->setFixedWidth(125);
            swSpin->setFixedWidth(125); shSpin->setFixedWidth(125);
            connect(sxSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchX = v; save(); });
            connect(sySpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchY = v; save(); });
            connect(swSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchW = v; save(); });
            connect(shSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchH = v; save(); });
            connect(pickBtn, &QPushButton::clicked, this, [this, &action, sxSpin, sySpin, swSpin, shSpin, save]() {
                auto *overlay = new OverlayWidget(OverlayWidget::RegionCapture, this);
                QWidget *mainWin = nullptr;
                for (QWidget *w : QApplication::topLevelWidgets()) {
                    if (w->objectName() == "MainWindow") { mainWin = w; break; }
                }
                connect(overlay, &OverlayWidget::finished, this,
                    [this, overlay, &action, sxSpin, sySpin, swSpin, shSpin, save, mainWin](bool confirmed) {
                        if (confirmed) {
                            QRect r = overlay->selectedRegion();
                            action.searchX = r.x(); action.searchY = r.y();
                            action.searchW = r.width(); action.searchH = r.height();
                            sxSpin->setValue(r.x()); sySpin->setValue(r.y());
                            swSpin->setValue(r.width()); shSpin->setValue(r.height());
                            save();
                        }
                        overlay->deleteLater();
                        if (mainWin) { mainWin->showNormal(); mainWin->raise(); }
                        showNormal();
                        raise();
                    });
                if (mainWin) mainWin->showMinimized();
                showMinimized();
                QTimer::singleShot(300, overlay, [overlay]() { overlay->showFullScreen(); });
            });
            regionRow->addWidget(pickBtn);
            regionRow->addWidget(new QLabel("X:")); regionRow->addWidget(sxSpin);
            regionRow->addWidget(new QLabel("Y:")); regionRow->addWidget(sySpin);
            regionRow->addWidget(new QLabel("W:")); regionRow->addWidget(swSpin);
            regionRow->addWidget(new QLabel("H:")); regionRow->addWidget(shSpin);
            regionRow->addStretch();
            layout->addLayout(regionRow);
        }

        // ============ 多区域模式 (detectAreaMode == 3) ============
        if (action.detectAreaMode == 3) {
            auto *multiHdr = new QHBoxLayout();
            auto *multiLbl = new QLabel(QString::fromUtf8("多区域列表"));
            multiLbl->setStyleSheet("color:#666673;");
            multiHdr->addWidget(multiLbl);
            auto *addBtn = new QPushButton(QString::fromUtf8("+ 添加区域"));
            addBtn->setStyleSheet("QPushButton{background:#4D73F2;color:white;padding:4px 12px;border-radius:4px;}"
                                  "QPushButton:hover{background:#7394FF;}");
            multiHdr->addWidget(addBtn);
            multiHdr->addStretch();
            layout->addLayout(multiHdr);

            // 用容器 widget 持有所有区域行，便于整体重建
            auto *regionsContainer = new QWidget();
            regionsContainer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
            auto *regionsLayout = new QVBoxLayout(regionsContainer);
            regionsLayout->setContentsMargins(0,0,0,0);
            regionsLayout->setSpacing(4);
            regionsLayout->setAlignment(Qt::AlignLeft);
            layout->addWidget(regionsContainer, 0, Qt::AlignLeft);

            // 用 shared_ptr 包装，以便嵌套 lambda 可以按值捕获
            auto rebuildFn = std::make_shared<std::function<void()>>();
            *rebuildFn = [&action, regionsLayout, regionsContainer, save, rebuildFn, this]() {
                // 清空旧的
                QLayoutItem *child;
                while ((child = regionsLayout->takeAt(0)) != nullptr) {
                    if (child->widget()) child->widget()->deleteLater();
                    delete child;
                }
                // 逐区域渲染
                for (int ri = 0; ri < (int)action.regions.size(); ri++) {
                    auto &r = action.regions[ri];
                    auto *row = new QHBoxLayout();
                    row->setContentsMargins(0, 0, 0, 0);
                    row->setSpacing(2);

                    // 选区N
                    auto *regionLbl = new QLabel(QString::fromUtf8("选区%1").arg(ri + 1));
                    regionLbl->setStyleSheet("color:#666673;");
                    row->addWidget(regionLbl);

                    int rxCap = ri;

                    // X
                    auto *xLbl = new QLabel("X");
                    xLbl->setStyleSheet("color:#999;");
                    row->addWidget(xLbl);
                    auto *xSpin = new CustomSpinBox(r.x, 0, 9999);
                    xSpin->setFixedWidth(125);
                    connect(xSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].x = v; save(); }
                    });
                    row->addWidget(xSpin);

                    // Y
                    auto *yLbl = new QLabel("Y");
                    yLbl->setStyleSheet("color:#999;");
                    row->addWidget(yLbl);
                    auto *ySpin = new CustomSpinBox(r.y, 0, 9999);
                    ySpin->setFixedWidth(125);
                    connect(ySpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].y = v; save(); }
                    });
                    row->addWidget(ySpin);

                    // W
                    auto *wLbl = new QLabel("W");
                    wLbl->setStyleSheet("color:#999;");
                    row->addWidget(wLbl);
                    auto *wSpin = new CustomSpinBox(r.w, 0, 9999);
                    wSpin->setFixedWidth(125);
                    connect(wSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].w = v; save(); }
                    });
                    row->addWidget(wSpin);

                    // H
                    auto *hLbl = new QLabel("H");
                    hLbl->setStyleSheet("color:#999;");
                    row->addWidget(hLbl);
                    auto *hSpin = new CustomSpinBox(r.h, 0, 9999);
                    hSpin->setFixedWidth(125);
                    connect(hSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].h = v; save(); }
                    });
                    row->addWidget(hSpin);

                    // 框选按钮（每个区域都可单独框选）
                    auto *pickBtn = new QPushButton(QString::fromUtf8("框选"));
                    pickBtn->setStyleSheet("QPushButton{background:#E8E8ED;color:#212126;padding:4px 10px;border-radius:4px;}"
                                           "QPushButton:hover{background:#D8D8DD;}");
                    connect(pickBtn, &QPushButton::clicked, this, [&action, rxCap, rebuildFn, save, this]() {
                        auto *overlay = new OverlayWidget(OverlayWidget::RegionCapture, this);
                        QWidget *mainWin = nullptr;
                        for (QWidget *w : QApplication::topLevelWidgets()) {
                            if (w->objectName() == "MainWindow") { mainWin = w; break; }
                        }
                        connect(overlay, &OverlayWidget::finished, this,
                            [this, overlay, &action, rxCap, rebuildFn, save, mainWin](bool confirmed) {
                                if (confirmed && rxCap < (int)action.regions.size()) {
                                    QRect rect = overlay->selectedRegion();
                                    action.regions[rxCap].x = rect.x();
                                    action.regions[rxCap].y = rect.y();
                                    action.regions[rxCap].w = rect.width();
                                    action.regions[rxCap].h = rect.height();
                                    save();
                                    (*rebuildFn)();
                                }
                                overlay->deleteLater();
                                if (mainWin) { mainWin->showNormal(); mainWin->raise(); }
                                showNormal();
                                raise();
                            });
                        if (mainWin) mainWin->showMinimized();
                        showMinimized();
                        QTimer::singleShot(300, overlay, [overlay]() { overlay->showFullScreen(); });
                    });
                    row->addWidget(pickBtn);

                    // 排除/检测切换按钮
                    auto *modeBtn = new QPushButton(r.exclude ? QString::fromUtf8("排除")
                                                               : QString::fromUtf8("检测"));
                    modeBtn->setFixedWidth(55);
                    modeBtn->setStyleSheet(r.exclude
                        ? "QPushButton{background:#B33333;color:white;padding:4px;border-radius:4px;}"
                        : "QPushButton{background:#3380CC;color:white;padding:4px;border-radius:4px;}");
                    connect(modeBtn, &QPushButton::clicked, this, [&action, rxCap, modeBtn, save]() {
                        if (rxCap < (int)action.regions.size()) {
                            action.regions[rxCap].exclude = !action.regions[rxCap].exclude;
                            modeBtn->setText(action.regions[rxCap].exclude ? QString::fromUtf8("排除")
                                                                            : QString::fromUtf8("检测"));
                            modeBtn->setStyleSheet(action.regions[rxCap].exclude
                                ? "QPushButton{background:#B33333;color:white;padding:4px;border-radius:4px;}"
                                : "QPushButton{background:#3380CC;color:white;padding:4px;border-radius:4px;}");
                            save();
                        }
                    });
                    row->addWidget(modeBtn);

                    // 删除按钮
                    auto *delBtn = new QPushButton(QString::fromUtf8("×"));
                    delBtn->setFixedWidth(30);
                    delBtn->setStyleSheet("QPushButton{background:#8C2626;color:white;padding:4px;border-radius:4px;}"
                                          "QPushButton:hover{background:#A63030;}");
                    connect(delBtn, &QPushButton::clicked, this, [&action, rxCap, rebuildFn, save]() {
                        if (rxCap < (int)action.regions.size()) {
                            action.regions.erase(action.regions.begin() + rxCap);
                            save();
                            (*rebuildFn)();
                        }
                    });
                    row->addWidget(delBtn);

                    auto *rowWidget = new QWidget();
                    rowWidget->setLayout(row);
                    rowWidget->setFixedHeight(36);
                    regionsLayout->addWidget(rowWidget);
                }
                // 更新容器和列表项高度
                regionsContainer->adjustSize();
                regionsContainer->updateGeometry();
                // 强制更新整个 panel 布局
                if (QWidget *panel = regionsContainer->parentWidget()) {
                    if (panel->layout()) panel->layout()->invalidate();
                }
                // 延迟更新 QListWidgetItem 的 sizeHint，让布局系统先完成计算
                QTimer::singleShot(0, this, [this, regionsContainer]() {
                    regionsContainer->adjustSize();
                    for (int i = 0; i < m_actionList->count(); i++) {
                        QWidget *w = m_actionList->itemWidget(m_actionList->item(i));
                        if (w && w->isAncestorOf(regionsContainer)) {
                            QListWidgetItem *item = m_actionList->item(i);
                            w->adjustSize();
                            item->setSizeHint(w->sizeHint());
                            break;
                        }
                    }
                });
            };

            // "+ 添加区域" 按钮
            connect(addBtn, &QPushButton::clicked, this, [&action, rebuildFn, save]() {
                action.regions.push_back(DetectRegion());
                save();
                (*rebuildFn)();
            });

            // 首次渲染
            (*rebuildFn)();
        }
    }
    else if (type == "audioDetect") {
        // 音频文件下拉（扫描 scripts/audios/ 目录）
        auto *fileCombo = new QComboBox();
        fileCombo->setFixedWidth(200);
        fileCombo->setEditable(true);
        auto audioFiles = ListAudioFiles();
        for (const auto &f : audioFiles) {
            fileCombo->addItem(QString::fromStdString(f));
        }
        fileCombo->setCurrentText(QString::fromStdString(action.audioFile));
        fixComboPopup(fileCombo);
        connect(fileCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
            action.audioFile = t.toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("音频文件"), fileCombo));

        auto *thrSpin = new CustomSpinBox((int)(action.audioThreshold * 100), 1, 100);
        thrSpin->setFixedWidth(125);
        connect(thrSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.audioThreshold = v / 100.0f; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("阈值(%)"), thrSpin));

        auto *listenSpin = new CustomSpinBox(action.audioListenMs, 100, 30000);
        listenSpin->setFixedWidth(125);
        connect(listenSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
            action.audioListenMs = v; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("监听(ms)"), listenSpin));

        auto *varEdit = new QLineEdit(QString::fromStdString(action.audioVar));
        varEdit->setFixedWidth(120);
        varEdit->setPlaceholderText("$result");
        connect(varEdit, &QLineEdit::editingFinished, this, [&action, varEdit, save]() {
            action.audioVar = varEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("结果变量"), varEdit));
    }
    else if (type == "screenshot") {
        // 截屏范围
        auto *modeCombo = new QComboBox();
        modeCombo->addItems({QString::fromUtf8("游戏窗口"), QString::fromUtf8("全屏")});
        modeCombo->setFixedWidth(120);
        modeCombo->setCurrentIndex(action.captureMode);
        fixComboPopup(modeCombo);
        connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save](int i) {
            action.captureMode = i; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("截屏范围"), modeCombo));

        // 保存目录
        auto *dirEdit = new QLineEdit(QString::fromStdString(action.savePath));
        dirEdit->setFixedWidth(250);
        dirEdit->setPlaceholderText("output/$scriptName_$timestamp");
        connect(dirEdit, &QLineEdit::editingFinished, this, [&action, dirEdit, save]() {
            action.savePath = dirEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("保存目录"), dirEdit));

        // 文件名
        auto *nameEdit = new QLineEdit(QString::fromStdString(action.filename));
        nameEdit->setFixedWidth(200);
        nameEdit->setPlaceholderText(QString::fromUtf8("自动序号(1,2,3...)"));
        connect(nameEdit, &QLineEdit::editingFinished, this, [&action, nameEdit, save]() {
            action.filename = nameEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("文件名"), nameEdit));

        // 提示
        auto *hint = new QLabel(QString::fromUtf8("支持变量: $idx $fileIdx $timestamp $scriptName"));
        hint->setStyleSheet("font-size: 13px; color: #8C8C99; background: transparent;");
        layout->addWidget(hint);
    }
    else if (type == "setDetectArea") {
        // 检测区域模式
        auto *modeCombo = new QComboBox();
        modeCombo->addItems({
            QString::fromUtf8("全屏"), QString::fromUtf8("窗口"),
            QString::fromUtf8("框选区域"), QString::fromUtf8("多区域")
        });
        modeCombo->setFixedWidth(100);
        modeCombo->setCurrentIndex(qBound(0, action.detectAreaMode, 3));
        fixComboPopup(modeCombo);
        connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, &action, save](int i) {
            action.detectAreaMode = i; save();
            // Rebuild edit panel to show mode-specific controls
            QTimer::singleShot(0, this, &ActionEditorWindow::refreshList);
        });
        layout->addLayout(makeRow(QString::fromUtf8("检测区域"), modeCombo));

        // 窗口模式：进程选择
        if (action.detectAreaMode == 1) {
            auto *procCombo = new QComboBox();
            procCombo->setFixedWidth(200);
            procCombo->setEditable(true);
            procCombo->setPlaceholderText(QString::fromUtf8("选择进程..."));
            // 枚举可见窗口进程名
            std::vector<std::string> procNames;
            EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                if (!IsWindowVisible(hwnd)) return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                if (hp) {
                    wchar_t wpname[MAX_PATH] = {};
                    DWORD sz = MAX_PATH;
                    if (QueryFullProcessImageNameW(hp, 0, wpname, &sz)) {
                        const wchar_t* bn = wcsrchr(wpname, L'\\');
                        if (!bn) bn = wpname; else bn++;
                        if (bn[0]) {
                            int len = WideCharToMultiByte(CP_UTF8, 0, bn, -1, nullptr, 0, nullptr, nullptr);
                            std::string name(len - 1, '\0');
                            WideCharToMultiByte(CP_UTF8, 0, bn, -1, &name[0], len, nullptr, nullptr);
                            auto *names = reinterpret_cast<std::vector<std::string>*>(lp);
                            names->push_back(name);
                        }
                    }
                    CloseHandle(hp);
                }
                return TRUE;
            }, reinterpret_cast<LPARAM>(&procNames));
            std::sort(procNames.begin(), procNames.end());
            procNames.erase(std::unique(procNames.begin(), procNames.end()), procNames.end());
            for (const auto &pn : procNames) {
                procCombo->addItem(QString::fromStdString(pn));
            }
            procCombo->setCurrentText(QString::fromStdString(action.windowTitle));
            fixComboPopup(procCombo);
            connect(procCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
                action.windowTitle = t.toStdString(); save();
            });
            layout->addLayout(makeRow(QString::fromUtf8("进程"), procCombo));
        }

        // 框选模式：框选按钮 + 坐标输入
        if (action.detectAreaMode == 2) {
            auto *regionRow = new QHBoxLayout();
            regionRow->setSpacing(6);
            auto *pickBtn = new QPushButton(QString::fromUtf8("框选"));
            pickBtn->setStyleSheet("font-size: 13px; padding: 3px 8px; background: #4D73F2; color: white; border-radius: 4px;");
            auto *sxSpin = new CustomSpinBox(action.searchX, 0, 9999);
            auto *sySpin = new CustomSpinBox(action.searchY, 0, 9999);
            auto *swSpin = new CustomSpinBox(action.searchW, 0, 9999);
            auto *shSpin = new CustomSpinBox(action.searchH, 0, 9999);
            sxSpin->setFixedWidth(125); sySpin->setFixedWidth(125);
            swSpin->setFixedWidth(125); shSpin->setFixedWidth(125);
            connect(sxSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchX = v; save(); });
            connect(sySpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchY = v; save(); });
            connect(swSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchW = v; save(); });
            connect(shSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) { action.searchH = v; save(); });
            connect(pickBtn, &QPushButton::clicked, this, [this, &action, sxSpin, sySpin, swSpin, shSpin, save]() {
                auto *overlay = new OverlayWidget(OverlayWidget::RegionCapture, this);
                QWidget *mainWin = nullptr;
                for (QWidget *w : QApplication::topLevelWidgets()) {
                    if (w->objectName() == "MainWindow") { mainWin = w; break; }
                }
                connect(overlay, &OverlayWidget::finished, this,
                    [this, overlay, &action, sxSpin, sySpin, swSpin, shSpin, save, mainWin](bool confirmed) {
                        if (confirmed) {
                            QRect r = overlay->selectedRegion();
                            action.searchX = r.x(); action.searchY = r.y();
                            action.searchW = r.width(); action.searchH = r.height();
                            sxSpin->setValue(r.x()); sySpin->setValue(r.y());
                            swSpin->setValue(r.width()); shSpin->setValue(r.height());
                            save();
                        }
                        overlay->deleteLater();
                        if (mainWin) { mainWin->showNormal(); mainWin->raise(); }
                        showNormal();
                        raise();
                    });
                if (mainWin) mainWin->showMinimized();
                showMinimized();
                QTimer::singleShot(300, overlay, [overlay]() { overlay->showFullScreen(); });
            });
            regionRow->addWidget(pickBtn);
            regionRow->addWidget(new QLabel("X:")); regionRow->addWidget(sxSpin);
            regionRow->addWidget(new QLabel("Y:")); regionRow->addWidget(sySpin);
            regionRow->addWidget(new QLabel("W:")); regionRow->addWidget(swSpin);
            regionRow->addWidget(new QLabel("H:")); regionRow->addWidget(shSpin);
            regionRow->addStretch();
            layout->addLayout(regionRow);
        }

        // ============ 多区域模式 (detectAreaMode == 3) ============
        if (action.detectAreaMode == 3) {
            auto *multiHdr = new QHBoxLayout();
            auto *multiLbl = new QLabel(QString::fromUtf8("多区域列表"));
            multiLbl->setStyleSheet("color:#666673;");
            multiHdr->addWidget(multiLbl);
            auto *addBtn = new QPushButton(QString::fromUtf8("+ 添加区域"));
            addBtn->setStyleSheet("QPushButton{background:#4D73F2;color:white;padding:4px 12px;border-radius:4px;}"
                                  "QPushButton:hover{background:#7394FF;}");
            multiHdr->addWidget(addBtn);
            multiHdr->addStretch();
            layout->addLayout(multiHdr);

            // 用容器 widget 持有所有区域行，便于整体重建
            auto *regionsContainer = new QWidget();
            regionsContainer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
            auto *regionsLayout = new QVBoxLayout(regionsContainer);
            regionsLayout->setContentsMargins(0,0,0,0);
            regionsLayout->setSpacing(4);
            regionsLayout->setAlignment(Qt::AlignLeft);
            layout->addWidget(regionsContainer, 0, Qt::AlignLeft);

            // 用 shared_ptr 包装，以便嵌套 lambda 可以按值捕获
            auto rebuildFn = std::make_shared<std::function<void()>>();
            *rebuildFn = [&action, regionsLayout, regionsContainer, save, rebuildFn, this]() {
                // 清空旧的
                QLayoutItem *child;
                while ((child = regionsLayout->takeAt(0)) != nullptr) {
                    if (child->widget()) child->widget()->deleteLater();
                    delete child;
                }
                // 逐区域渲染
                for (int ri = 0; ri < (int)action.regions.size(); ri++) {
                    auto &r = action.regions[ri];
                    auto *row = new QHBoxLayout();
                    row->setContentsMargins(0, 0, 0, 0);
                    row->setSpacing(2);

                    // 选区N
                    auto *regionLbl = new QLabel(QString::fromUtf8("选区%1").arg(ri + 1));
                    regionLbl->setStyleSheet("color:#666673;");
                    row->addWidget(regionLbl);

                    int rxCap = ri;

                    // X
                    auto *xLbl = new QLabel("X");
                    xLbl->setStyleSheet("color:#999;");
                    row->addWidget(xLbl);
                    auto *xSpin = new CustomSpinBox(r.x, 0, 9999);
                    xSpin->setFixedWidth(125);
                    connect(xSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].x = v; save(); }
                    });
                    row->addWidget(xSpin);

                    // Y
                    auto *yLbl = new QLabel("Y");
                    yLbl->setStyleSheet("color:#999;");
                    row->addWidget(yLbl);
                    auto *ySpin = new CustomSpinBox(r.y, 0, 9999);
                    ySpin->setFixedWidth(125);
                    connect(ySpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].y = v; save(); }
                    });
                    row->addWidget(ySpin);

                    // W
                    auto *wLbl = new QLabel("W");
                    wLbl->setStyleSheet("color:#999;");
                    row->addWidget(wLbl);
                    auto *wSpin = new CustomSpinBox(r.w, 0, 9999);
                    wSpin->setFixedWidth(125);
                    connect(wSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].w = v; save(); }
                    });
                    row->addWidget(wSpin);

                    // H
                    auto *hLbl = new QLabel("H");
                    hLbl->setStyleSheet("color:#999;");
                    row->addWidget(hLbl);
                    auto *hSpin = new CustomSpinBox(r.h, 0, 9999);
                    hSpin->setFixedWidth(125);
                    connect(hSpin, &CustomSpinBox::valueChanged, this, [&action, rxCap, save](int v) {
                        if (rxCap < (int)action.regions.size()) { action.regions[rxCap].h = v; save(); }
                    });
                    row->addWidget(hSpin);

                    // 框选按钮（每个区域都可单独框选）
                    auto *pickBtn = new QPushButton(QString::fromUtf8("框选"));
                    pickBtn->setStyleSheet("QPushButton{background:#E8E8ED;color:#212126;padding:4px 10px;border-radius:4px;}"
                                           "QPushButton:hover{background:#D8D8DD;}");
                    connect(pickBtn, &QPushButton::clicked, this, [&action, rxCap, rebuildFn, save, this]() {
                        auto *overlay = new OverlayWidget(OverlayWidget::RegionCapture, this);
                        QWidget *mainWin = nullptr;
                        for (QWidget *w : QApplication::topLevelWidgets()) {
                            if (w->objectName() == "MainWindow") { mainWin = w; break; }
                        }
                        connect(overlay, &OverlayWidget::finished, this,
                            [this, overlay, &action, rxCap, rebuildFn, save, mainWin](bool confirmed) {
                                if (confirmed && rxCap < (int)action.regions.size()) {
                                    QRect rect = overlay->selectedRegion();
                                    action.regions[rxCap].x = rect.x();
                                    action.regions[rxCap].y = rect.y();
                                    action.regions[rxCap].w = rect.width();
                                    action.regions[rxCap].h = rect.height();
                                    save();
                                    (*rebuildFn)();
                                }
                                overlay->deleteLater();
                                if (mainWin) { mainWin->showNormal(); mainWin->raise(); }
                                showNormal();
                                raise();
                            });
                        if (mainWin) mainWin->showMinimized();
                        showMinimized();
                        QTimer::singleShot(300, overlay, [overlay]() { overlay->showFullScreen(); });
                    });
                    row->addWidget(pickBtn);

                    // 排除/检测切换按钮
                    auto *modeBtn = new QPushButton(r.exclude ? QString::fromUtf8("排除")
                                                               : QString::fromUtf8("检测"));
                    modeBtn->setFixedWidth(55);
                    modeBtn->setStyleSheet(r.exclude
                        ? "QPushButton{background:#B33333;color:white;padding:4px;border-radius:4px;}"
                        : "QPushButton{background:#3380CC;color:white;padding:4px;border-radius:4px;}");
                    connect(modeBtn, &QPushButton::clicked, this, [&action, rxCap, modeBtn, save]() {
                        if (rxCap < (int)action.regions.size()) {
                            action.regions[rxCap].exclude = !action.regions[rxCap].exclude;
                            modeBtn->setText(action.regions[rxCap].exclude ? QString::fromUtf8("排除")
                                                                            : QString::fromUtf8("检测"));
                            modeBtn->setStyleSheet(action.regions[rxCap].exclude
                                ? "QPushButton{background:#B33333;color:white;padding:4px;border-radius:4px;}"
                                : "QPushButton{background:#3380CC;color:white;padding:4px;border-radius:4px;}");
                            save();
                        }
                    });
                    row->addWidget(modeBtn);

                    // 删除按钮
                    auto *delBtn = new QPushButton(QString::fromUtf8("×"));
                    delBtn->setFixedWidth(30);
                    delBtn->setStyleSheet("QPushButton{background:#8C2626;color:white;padding:4px;border-radius:4px;}"
                                          "QPushButton:hover{background:#A63030;}");
                    connect(delBtn, &QPushButton::clicked, this, [&action, rxCap, rebuildFn, save]() {
                        if (rxCap < (int)action.regions.size()) {
                            action.regions.erase(action.regions.begin() + rxCap);
                            save();
                            (*rebuildFn)();
                        }
                    });
                    row->addWidget(delBtn);

                    auto *rowWidget = new QWidget();
                    rowWidget->setLayout(row);
                    rowWidget->setFixedHeight(36);
                    regionsLayout->addWidget(rowWidget);
                }
                // 更新容器和列表项高度
                regionsContainer->adjustSize();
                regionsContainer->updateGeometry();
                // 强制更新整个 panel 布局
                if (QWidget *panel = regionsContainer->parentWidget()) {
                    if (panel->layout()) panel->layout()->invalidate();
                }
                // 延迟更新 QListWidgetItem 的 sizeHint，让布局系统先完成计算
                QTimer::singleShot(0, this, [this, regionsContainer]() {
                    regionsContainer->adjustSize();
                    for (int i = 0; i < m_actionList->count(); i++) {
                        QWidget *w = m_actionList->itemWidget(m_actionList->item(i));
                        if (w && w->isAncestorOf(regionsContainer)) {
                            QListWidgetItem *item = m_actionList->item(i);
                            w->adjustSize();
                            item->setSizeHint(w->sizeHint());
                            break;
                        }
                    }
                });
            };

            // "+ 添加区域" 按钮
            connect(addBtn, &QPushButton::clicked, this, [&action, rebuildFn, save]() {
                action.regions.push_back(DetectRegion());
                save();
                (*rebuildFn)();
            });

            // 首次渲染
            (*rebuildFn)();
        }

        // 输出前缀
        auto *varEdit = new QLineEdit(QString::fromStdString(action.varName));
        varEdit->setFixedWidth(120);
        varEdit->setPlaceholderText("$area");
        connect(varEdit, &QLineEdit::editingFinished, this, [&action, varEdit, save]() {
            action.varName = varEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("输出前缀"), varEdit));
        auto *varHint = new QLabel(QString::fromUtf8("→ $areaX / $areaY / $areaW / $areaH"));
        varHint->setStyleSheet("font-size: 12px; color: #A6A6B3;");
        layout->addWidget(varHint);
    }

    // ---- WINDOW ----
    else if (type == "bringToFront") {
        // 窗口列表下拉（EnumWindows 枚举可见窗口）
        auto *winCombo = new QComboBox();
        winCombo->setFixedWidth(500);
        winCombo->setEditable(true);
        winCombo->setPlaceholderText(QString::fromUtf8("选择窗口或输入进程名"));
        // 枚举可见窗口
        EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
            if (!IsWindowVisible(hwnd)) return TRUE;
            wchar_t title[256] = {0};
            GetWindowTextW(hwnd, title, sizeof(title) / sizeof(title[0]));
            if (wcslen(title) == 0) return TRUE;
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            wchar_t procName[256] = {0};
            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (hProc) {
                DWORD size = sizeof(procName) / sizeof(procName[0]);
                QueryFullProcessImageNameW(hProc, 0, procName, &size);
                CloseHandle(hProc);
            }
            QString exeName = QString::fromWCharArray(procName);
            int pos = exeName.lastIndexOf('\\');
            if (pos >= 0) exeName = exeName.mid(pos + 1);
            RECT rc; GetWindowRect(hwnd, &rc);
            QString display = QString::fromWCharArray(title) + " (" + exeName + ") [" +
                QString::number(rc.left) + "," + QString::number(rc.top) + "]";
            auto *combo = reinterpret_cast<QComboBox*>(lParam);
            combo->addItem(display);
            return TRUE;
        }, reinterpret_cast<LPARAM>(winCombo));
        winCombo->setCurrentText(QString::fromStdString(action.windowTitle));
        fixComboPopup(winCombo);
        connect(winCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
            action.windowTitle = t.toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("目标窗口"), winCombo));
    }

    // ---- SCRIPT/NOTIFY ----
    else if (type == "runScript" || type == "stopScript") {
        auto *scriptCombo = new QComboBox();
        scriptCombo->setFixedWidth(200);
        scriptCombo->setEditable(true);
        // stopScript 添加"停止自身"选项
        if (type == "stopScript") {
            scriptCombo->addItem(QString::fromUtf8("停止自身"), "_self_");
        }
        // 列出所有脚本（排除自身）
        for (const auto &sc : g_Config.scripts) {
            QString name = sc.displayName.empty() ? QString::fromStdString(sc.filename) : QString::fromStdString(sc.displayName);
            if (name != m_scriptName) {
                scriptCombo->addItem(name);
            }
        }
        // 设置当前值
        if (type == "stopScript" && (action.targetScript == "_self_" || action.targetScript.empty())) {
            scriptCombo->setCurrentIndex(0); // "停止自身"
        } else {
            scriptCombo->setCurrentText(QString::fromStdString(action.targetScript));
        }
        fixComboPopup(scriptCombo);
        connect(scriptCombo, &QComboBox::currentTextChanged, this, [&action, save](const QString &t) {
            action.targetScript = t.toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("目标脚本"), scriptCombo));
    }
    else if (type == "randomRunScript") {
        // 多行文本编辑框，每行一个脚本名
        auto *scriptsEdit = new QPlainTextEdit();
        scriptsEdit->setFixedHeight(120);
        scriptsEdit->setPlaceholderText(QString::fromUtf8("每行一个脚本名，路径相对于 scripts/ 目录\n例如：\n无效干扰操作/微动.json\n无效干扰操作/骑乘.json\n自动丢球.json"));
        QString scriptsText;
        for (const auto &s : action.scripts) {
            if (!scriptsText.isEmpty()) scriptsText += "\n";
            scriptsText += QString::fromStdString(s);
        }
        scriptsEdit->setPlainText(scriptsText);
        connect(scriptsEdit, &QPlainTextEdit::textChanged, this, [&action, scriptsEdit, save]() {
            action.scripts.clear();
            QStringList lines = scriptsEdit->toPlainText().split("\n", Qt::SkipEmptyParts);
            for (const auto &line : lines) {
                std::string s = line.trimmed().toStdString();
                if (!s.empty()) action.scripts.push_back(s);
            }
            save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("脚本列表"), scriptsEdit));

        // 同步模式
        auto *syncCombo = new QComboBox();
        syncCombo->addItems({QString::fromUtf8("同步等待"), QString::fromUtf8("并行执行")});
        syncCombo->setFixedWidth(120);
        syncCombo->setCurrentIndex(action.syncMode);
        fixComboPopup(syncCombo);
        connect(syncCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [&action, save](int idx) {
            action.syncMode = idx; save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("执行模式"), syncCombo));
    }
    else if (type == "notify") {
        // 提醒类型选择
        auto *typeCombo = new QComboBox();
        typeCombo->addItems({QString::fromUtf8("弹窗提醒"), QString::fromUtf8("QQ提醒")});
        typeCombo->setFixedWidth(120);
        typeCombo->setCurrentIndex(action.notifyType);
        fixComboPopup(typeCombo);
        layout->addLayout(makeRow(QString::fromUtf8("提醒类型"), typeCombo));

        // QQ提醒配置容器
        auto *qqContainer = new QWidget();
        qqContainer->setVisible(action.notifyType == 1);
        qqContainer->setContentsMargins(0, 6, 0, 0);  // 添加上边距避免重叠
        auto *qqLayout = new QVBoxLayout(qqContainer);
        qqLayout->setContentsMargins(0, 0, 0, 0);
        qqLayout->setSpacing(6);

        // 本地 NapCat 服务地址与消息目标
        auto *serverEdit = new QLineEdit(QString::fromStdString(action.notifyServer));
        serverEdit->setPlaceholderText("http://127.0.0.1:3000");
        serverEdit->setFixedWidth(260);
        connect(serverEdit, &QLineEdit::editingFinished, this, [&action, serverEdit, save]() {
            action.notifyServer = serverEdit->text().trimmed().toStdString(); save();
        });
        qqLayout->addLayout(makeRow(QString::fromUtf8("服务地址"), serverEdit));

        // 群号 + @QQ 同行
        auto *notifyRow = new QHBoxLayout();
        notifyRow->setSpacing(6);

        auto *groupLbl = new QLabel(QString::fromUtf8("群号"));
        groupLbl->setStyleSheet("font-size: 13px; color: #666673;");
        notifyRow->addWidget(groupLbl);
        auto *groupEdit = new QLineEdit(QString::fromStdString(action.notifyGroupId));
        groupEdit->setFixedWidth(120);
        connect(groupEdit, &QLineEdit::editingFinished, this, [&action, groupEdit, save]() {
            action.notifyGroupId = groupEdit->text().toStdString(); save();
        });
        notifyRow->addWidget(groupEdit);

        auto *atLbl = new QLabel("@QQ");
        atLbl->setStyleSheet("font-size: 13px; color: #666673; margin-left: 8px;");
        notifyRow->addWidget(atLbl);
        auto *atEdit = new QLineEdit(QString::fromStdString(action.notifyAtUser));
        atEdit->setFixedWidth(120);
        connect(atEdit, &QLineEdit::editingFinished, this, [&action, atEdit, save]() {
            action.notifyAtUser = atEdit->text().toStdString(); save();
        });
        notifyRow->addWidget(atEdit);
        notifyRow->addStretch();
        qqLayout->addLayout(notifyRow);

        layout->addWidget(qqContainer);

        // 消息内容（两种类型都需要）
        auto *contentEdit = new QLineEdit(QString::fromStdString(action.msgContent));
        contentEdit->setFixedWidth(400);
        connect(contentEdit, &QLineEdit::editingFinished, this, [&action, contentEdit, save]() {
            action.msgContent = contentEdit->text().toStdString(); save();
        });
        layout->addLayout(makeRow(QString::fromUtf8("消息内容"), contentEdit));

        // 切换类型时显示/隐藏QQ配置，并更新卡片高度
        connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, &action, qqContainer, save](int idx) {
            action.notifyType = idx;
            qqContainer->setVisible(idx == 1);
            save();
            // 刷新整个列表以更新卡片高度
            refreshList();
        });
    }

    // ---- Random delay (all types) ----
    auto *randSpin = new CustomSpinBox(action.randDelay, 0, 999999);
    randSpin->setFixedWidth(125);
    connect(randSpin, &CustomSpinBox::valueChanged, this, [&action, save](int v) {
        action.randDelay = v; save();
    });
    layout->addLayout(makeRow(QString::fromUtf8("随机延迟(ms)"), randSpin));

    // Insert buttons
    auto *insertRow = new QHBoxLayout();
    insertRow->setSpacing(8);
    auto *insertBefore = new QPushButton(QString::fromUtf8("在此步前插入"));
    insertBefore->setStyleSheet(
        "QPushButton { background: rgba(51,153,77,0.8); color: white; border: none; "
        "border-radius: 3px; font-size: 13px; padding: 3px 8px; }"
    );
    connect(insertBefore, &QPushButton::clicked, this, [this, index]() {
        if (!m_actions) return;
        ScriptAction blank;
        blank.type = "delay";
        blank.delay = 40;   // 与 ImGui 一致：默认 delay=40
        m_actions->insert(m_actions->begin() + index, blank);
        refreshList();
        emit actionsChanged();
    });
    insertRow->addWidget(insertBefore);

    auto *insertAfter = new QPushButton(QString::fromUtf8("在此步后插入"));
    insertAfter->setStyleSheet(insertBefore->styleSheet());
    connect(insertAfter, &QPushButton::clicked, this, [this, index]() {
        if (!m_actions) return;
        ScriptAction blank;
        blank.type = "delay";
        blank.delay = 40;   // 与 ImGui 一致：默认 delay=40
        m_actions->insert(m_actions->begin() + index + 1, blank);
        refreshList();
        emit actionsChanged();
    });
    insertRow->addWidget(insertAfter);
    insertRow->addStretch();
    layout->addLayout(insertRow);

    // No config for: else, endif, endwhile, break, continue, switchDefault, endswitch
    // They just show the random delay + insert buttons

    return panel;
}

QWidget *ActionEditorWindow::createActionRow(int index)
{
    if (!m_actions || index < 0 || index >= (int)m_actions->size())
        return new QWidget();

    const auto &action = (*m_actions)[index];
    QString type = QString::fromStdString(action.type);
    QString label = getActionTypeLabel(type);
    QColor color = getCategoryColor(type);
    QString desc = getActionDescription(index);

    // Compute indent level
    int indent = 0;
    for (int i = 0; i < index; i++) {
        const std::string &t = (*m_actions)[i].type;
        if (t == "if" || t == "while" || t == "switch") indent++;
        if (t == "endif" || t == "endwhile" || t == "endswitch") indent = qMax(0, indent - 1);
    }
    // Adjust for current action being an end-block
    {
        const std::string &t = action.type;
        if (t == "endif" || t == "endwhile" || t == "endswitch" || t == "else" ||
            t == "switchCase" || t == "switchDefault")
            indent = qMax(0, indent - 1);
    }

    auto *row = new QWidget();
    row->setStyleSheet(QString(
        "QWidget { background: rgba(153,153,179,%1); border-radius: 4px; }"
    ).arg(8 + indent * 5));
    row->setFixedHeight(32);

    // 禁用状态降低透明度
    if (!action.enabled) {
        row->setStyleSheet(QString(
            "QWidget { background: rgba(153,153,179,%1); border-radius: 4px; opacity: 0.5; }"
        ).arg(8 + indent * 5));
    }

    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(8, 2, 8, 2);
    layout->setSpacing(6);

    // Enable/Disable checkbox
    auto *enableCheck = new QCheckBox();
    enableCheck->setChecked(action.enabled);
    enableCheck->setToolTip(action.enabled ? QString::fromUtf8("点击禁用此步骤") : QString::fromUtf8("点击启用此步骤"));
    connect(enableCheck, &QCheckBox::toggled, this, [this, index, enableCheck](bool checked) {
        if (m_actions && index >= 0 && index < (int)m_actions->size()) {
            (*m_actions)[index].enabled = checked;
            enableCheck->setToolTip(checked ? QString::fromUtf8("点击禁用此步骤") : QString::fromUtf8("点击启用此步骤"));
            emit actionsChanged();
            refreshList();
        }
    });
    layout->addWidget(enableCheck);

    // Drag handle
    auto *handle = new QLabel(QString::fromUtf8("≡"));
    handle->setStyleSheet("font-size: 13px; color: #999; padding: 0 2px;");
    handle->setCursor(Qt::SizeAllCursor);
    handle->setFixedWidth(16);
    layout->addWidget(handle);

    // Indent bars
    for (int j = 0; j < indent; j++) {
        auto *bar = new QLabel(QString::fromUtf8("┃ "));
        bar->setStyleSheet("color: #BBBBBB; font-size: 16px;");
        bar->setFixedWidth(10);
        layout->addWidget(bar);
    }

    // Step number
    auto *stepNum = new QLabel(QString("%1.").arg(index + 1));
    stepNum->setStyleSheet(QString("font-size: 16px; color: %1; font-weight: 600;")
        .arg(action.enabled ? "#666673" : "#AAAAAA"));
    stepNum->setFixedWidth(28);
    layout->addWidget(stepNum);

    // Type badge
    auto *badge = new QLabel(QString("[%1]").arg(label));
    if (action.enabled) {
        badge->setStyleSheet(QString(
            "background: rgba(%1,%2,%3,0.15); color: rgb(%1,%2,%3); "
            "border-radius: 3px; padding: 1px 6px; font-size: 13px; font-weight: 600;"
        ).arg(color.red()).arg(color.green()).arg(color.blue()));
    } else {
        badge->setStyleSheet(
            "background: rgba(180,180,190,0.15); color: #AAAAAA; "
            "border-radius: 3px; padding: 1px 6px; font-size: 13px; font-weight: 600;"
        );
    }
    badge->setFixedWidth(80);
    layout->addWidget(badge);

    // Description
    auto *descLabel = new QLabel(desc);
    descLabel->setStyleSheet(QString("font-size: 16px; color: %1;")
        .arg(action.enabled ? "#212126" : "#AAAAAA"));
    descLabel->setTextInteractionFlags(Qt::NoTextInteraction);
    layout->addWidget(descLabel, 1);

    // Comment (only create when non-empty, avoid unnecessary QLabel windows)
    if (!action.comment.empty()) {
        auto *commentLabel = new QLabel(QString::fromStdString(action.comment));
        commentLabel->setObjectName("commentLabel");
        commentLabel->setStyleSheet(
            "background: #E8E8ED; color: #666673; "
            "border-radius: 3px; padding: 1px 6px; font-size: 13px;"
        );
        commentLabel->setTextInteractionFlags(Qt::NoTextInteraction);
        layout->addWidget(commentLabel);
    }

    // Edit button
    bool isEditing = (m_editingIdx == index);
    auto *editBtn = new QPushButton(isEditing
        ? QString::fromUtf8("收起")
        : QString::fromUtf8("编辑"));
    editBtn->setFixedSize(50, 24);
    editBtn->setStyleSheet(QString(
        "QPushButton { background: %1; color: white; border: none; "
        "border-radius: 3px; font-size: 13px; }"
        "QPushButton:hover { opacity: 0.85; }"
    ).arg(isEditing ? "rgba(51,179,102,0.85)" : "rgba(77,77,89,0.5)"));
    connect(editBtn, &QPushButton::clicked, this, [this, index]() {
        m_editingIdx = (m_editingIdx == index) ? -1 : index;
        refreshList();
    });
    layout->addWidget(editBtn);

    // Copy button
    auto *copyBtn = new QPushButton(QString::fromUtf8("复制"));
    copyBtn->setFixedSize(50, 24);
    copyBtn->setStyleSheet(
        "QPushButton { background: rgba(230,140,26,0.8); color: white; border: none; "
        "border-radius: 3px; font-size: 13px; }"
    );
    connect(copyBtn, &QPushButton::clicked, this, [this, index]() { duplicateAction(index); });
    layout->addWidget(copyBtn);

    // Delete button
    auto *delBtn = new QPushButton(QString::fromUtf8("删除"));
    delBtn->setFixedSize(50, 24);
    delBtn->setStyleSheet(
        "QPushButton { background: rgba(204,51,51,0.7); color: white; border: none; "
        "border-radius: 3px; font-size: 13px; }"
    );
    connect(delBtn, &QPushButton::clicked, this, [this, index]() { removeAction(index); });
    layout->addWidget(delBtn);

    return row;
}

// ============================================================
// Action type helpers
// ============================================================

QString ActionEditorWindow::getActionTypeLabel(const QString &type)
{
    for (const auto &def : s_actionTypes) {
        if (def.type == type) return def.label;
    }
    return type;
}

QColor ActionEditorWindow::getCategoryColor(const QString &type)
{
    int cat = getCategoryIndex(type);
    if (cat >= 0 && cat < s_categories.size())
        return s_categories[cat].color;
    return QColor(128, 128, 140);
}

int ActionEditorWindow::getCategoryIndex(const QString &type)
{
    for (const auto &def : s_actionTypes) {
        if (def.type == type) return def.category;
    }
    return 0;
}

QString ActionEditorWindow::getActionDescription(int index)
{
    if (!m_actions || index < 0 || index >= (int)m_actions->size())
        return QString();

    const auto &a = (*m_actions)[index];
    QString type = QString::fromStdString(a.type);
    QString key = QString::fromStdString(a.key);

    // ---- 辅助：根据 mouseFlags 获取按钮名 ----
    auto getMouseBtnName = [](unsigned long flags, unsigned long data) -> QString {
        if (flags & 0x0020 || flags & 0x0040) return QString::fromUtf8("中键");  // MIDDLEDOWN/UP
        if (flags & 0x0008 || flags & 0x0010) return QString::fromUtf8("右键");  // RIGHTDOWN/UP
        if (flags & 0x0080 || flags & 0x0100) {
            if (data == 2) return QString::fromUtf8("侧键2");
            return QString::fromUtf8("侧键1");
        }
        return QString::fromUtf8("左键"); // LEFTDOWN/UP or default
    };

    if (type == "keyTap")       return QString::fromUtf8("%1 (%2ms)").arg(key).arg(a.holdMs);
    if (type == "keyDown")      return QString::fromUtf8("[%1 ↓]").arg(key);
    if (type == "keyUp")        return QString::fromUtf8("[%1 ↑]").arg(key);
    if (type == "comboKey") {
        QString mods;
        for (const auto &m : a.comboKeys) {
            if (!mods.isEmpty()) mods += "+";
            mods += QString::fromStdString(m);
        }
        return QString::fromUtf8("%1+%2%3").arg(mods).arg(key).arg(a.holdMs > 0 ? QString::fromUtf8(" (%1ms)").arg(a.holdMs) : "");
    }
    if (type == "mouseClick")   return QString::fromUtf8("%1 点击%2").arg(getMouseBtnName(a.mouseFlags, a.mouseData)).arg(a.holdMs > 0 ? QString::fromUtf8(" (%1ms)").arg(a.holdMs) : "");
    if (type == "mouseDblClick")return QString::fromUtf8("%1 双击").arg(getMouseBtnName(a.mouseFlags, a.mouseData));
    if (type == "mouseDown")    return QString::fromUtf8("%1 按下").arg(getMouseBtnName(a.mouseFlags, a.mouseData));
    if (type == "mouseUp")      return QString::fromUtf8("%1 释放").arg(getMouseBtnName(a.mouseFlags, a.mouseData));
    if (type == "mouseWheel") {
        if (a.wheelDelta == 0 && !a.varValue.empty()) {
            return QString::fromUtf8("滚轮(%1)").arg(QString::fromStdString(a.varValue));
        }
        int n = abs(a.wheelDelta) / 120; if (n < 1) n = 1;
        return (a.wheelDelta >= 0 ? QString::fromUtf8("滚轮上") : QString::fromUtf8("滚轮下")) + QString::number(n) + QString::fromUtf8("格");
    }
    if (type == "mouseMove")    return QString::fromUtf8("移动(%1,%2)").arg(QString::fromStdString(a.x)).arg(QString::fromStdString(a.y)) + (a.moveMode == 3 || a.moveMode == 1 ? QString::fromUtf8(" ~平滑+抖动") : QString::fromUtf8(" ~平滑"));
    if (type == "mouseMoveTo")  return QString::fromUtf8("移动到(%1,%2)").arg(QString::fromStdString(a.x)).arg(QString::fromStdString(a.y)) + (a.moveMode == 3 || a.moveMode == 1 ? QString::fromUtf8(" ~平滑+抖动") : QString::fromUtf8(" ~平滑"));
    if (type == "mouseClickAt") {
        QString clickSuffix = (a.moveMode == 3 || a.moveMode == 1 ? QString::fromUtf8(" ~平滑+抖动") : QString::fromUtf8(" ~平滑"));
        return QString::fromUtf8("%1 点击(%2,%3)").arg(getMouseBtnName(a.mouseFlags, a.mouseData)).arg(QString::fromStdString(a.x)).arg(QString::fromStdString(a.y)) + clickSuffix;
    }
    if (type == "delay")        return QString::fromUtf8("%1ms").arg(a.delay);
    if (type == "varSet")       return QString::fromUtf8("%1 = %2").arg(QString::fromStdString(a.varName)).arg(QString::fromStdString(a.varValue));
    if (type == "varCalc")      return QString::fromUtf8("%1 %2= %3").arg(QString::fromStdString(a.varName)).arg(QString::fromStdString(a.varOp)).arg(QString::fromStdString(a.varValue));
    if (type == "varInc")       return QString::fromUtf8("%1 += %2").arg(QString::fromStdString(a.varName)).arg(QString::fromStdString(a.varValue).isEmpty() ? "1" : QString::fromStdString(a.varValue));
    if (type == "varDec")       return QString::fromUtf8("%1 -= %2").arg(QString::fromStdString(a.varName)).arg(QString::fromStdString(a.varValue).isEmpty() ? "1" : QString::fromStdString(a.varValue));
    if (type == "varRandom")    return QString::fromUtf8("%1 [%2,%3]").arg(QString::fromStdString(a.varName)).arg(a.varMin).arg(a.varMax);
    if (type == "varInput")     return QString::fromUtf8("%1%2").arg(QString::fromStdString(a.varName)).arg(QString::fromStdString(a.varPrompt).isEmpty() ? "" : QString::fromUtf8(" \"%1\"").arg(QString::fromStdString(a.varPrompt)));
    if (type == "typeText")     return QString::fromUtf8("\"%1\"").arg(QString::fromStdString(a.text).left(30));
    if (type == "clipboard")    return QString::fromUtf8("%1 %2").arg(a.varOp == "paste" ? QString::fromUtf8("写入") : QString::fromUtf8("读取")).arg(QString::fromStdString(a.varName));
    if (type == "if")           return QString::fromUtf8("%1 %2 %3").arg(QString::fromStdString(a.condition.left)).arg(QString::fromStdString(a.condition.op)).arg(QString::fromStdString(a.condition.right));
    if (type == "else")         return QString::fromUtf8("否则");
    if (type == "endif")        return QString::fromUtf8("结束如果");
    if (type == "while")        return QString::fromUtf8("%1 %2 %3").arg(QString::fromStdString(a.condition.left)).arg(QString::fromStdString(a.condition.op)).arg(QString::fromStdString(a.condition.right));
    if (type == "endwhile")     return QString::fromUtf8("结束循环");
    if (type == "break")        return QString::fromUtf8("跳出循环");
    if (type == "continue")     return QString::fromUtf8("继续循环");
    if (type == "switch")       return QString::fromUtf8("%1").arg(QString::fromStdString(a.varName));
    if (type == "switchCase")   return QString::fromUtf8("%1").arg(QString::fromStdString(a.caseValue));
    if (type == "switchDefault")return QString::fromUtf8("默认");
    if (type == "endswitch")    return QString::fromUtf8("结束分支");
    if (type == "loop")         return QString::fromUtf8("循环%1次").arg(a.loopCount);
    if (type == "endloop")      return QString::fromUtf8("结束循环");
    if (type == "mouseDrag")    return QString::fromUtf8("拖拽到(%1,%2)").arg(QString::fromStdString(a.dragEndX)).arg(QString::fromStdString(a.dragEndY));
    if (type == "setDetectArea") {
        QString modeStr;
        if (a.detectAreaMode == 1) modeStr = QString::fromStdString(a.windowTitle);
        else if (a.detectAreaMode == 2) modeStr = QString::fromUtf8("框选");
        else if (a.detectAreaMode == 3) modeStr = QString::fromUtf8("多区域");
        else modeStr = QString::fromUtf8("全屏");
        QString vn = a.varName.empty() ? "area" : QString::fromStdString(a.varName);
        return QString::fromUtf8("区域: %1 %2X/Y/W/H").arg(modeStr).arg(vn);
    }
    if (type == "varImage")     return QString::fromUtf8("%1 %2 [%3]").arg(QString::fromStdString(a.varName)).arg(a.matchMode == 1 ? "ORB" : "NCC").arg(QString::fromStdString(a.templatePath).isEmpty() ? QString::fromUtf8("未选择") : QString::fromStdString(a.templatePath));
    if (type == "yoloDetect")   return QString::fromUtf8("%1 检测 [%2]").arg(QString::fromStdString(a.varName)).arg(QString::fromStdString(a.yoloModel).isEmpty() ? QString::fromUtf8("未选择") : QString::fromStdString(a.yoloModel)) + (a.yoloTargetClass.empty() ? "" : QString::fromUtf8(" %1").arg(QString::fromStdString(a.yoloTargetClass)));
    if (type == "audioDetect")  return QString::fromUtf8("%1 → %2").arg(QString::fromStdString(a.audioFile).isEmpty() ? QString::fromUtf8("未选择音频") : QString::fromStdString(a.audioFile)).arg(QString::fromStdString(a.audioVar).isEmpty() ? "audioResult" : QString::fromStdString(a.audioVar));
    if (type == "screenshot")   return QString::fromUtf8("截图→ %1/%2").arg(QString::fromStdString(a.savePath).isEmpty() ? "output" : QString::fromStdString(a.savePath)).arg(QString::fromStdString(a.filename).isEmpty() ? "自动序号" : QString::fromStdString(a.filename)) + (a.captureMode == 1 ? " [全屏]" : " [窗口]");
    if (type == "bringToFront") return QString::fromUtf8("%1").arg(QString::fromStdString(a.windowTitle).isEmpty() ? QString::fromUtf8("选择窗口") : QString::fromStdString(a.windowTitle));
    if (type == "runScript")    return QString::fromUtf8("%1").arg(QString::fromStdString(a.targetScript));
    if (type == "stopScript")   return QString::fromUtf8("%1").arg(QString::fromStdString(a.targetScript).isEmpty() || a.targetScript == "_self_" ? QString::fromUtf8("停止自身") : QString::fromStdString(a.targetScript));
    if (type == "randomRunScript") {
        QString list;
        for (const auto &s : a.scripts) {
            if (!list.isEmpty()) list += ", ";
            list += QString::fromStdString(s);
        }
        if (list.isEmpty()) list = QString::fromUtf8("未配置");
        return QString::fromUtf8("[%1] %2").arg(a.syncMode == 0 ? QString::fromUtf8("同步") : QString::fromUtf8("并行")).arg(list);
    }
    if (type == "notify") {
        QString prefix = (a.notifyType == 1) ? QString::fromUtf8("[QQ] ") : QString::fromUtf8("[弹窗] ");
        QString content = QString::fromStdString(a.msgContent);
        if (a.notifyType == 1 && !a.notifyAtUser.empty()) {
            prefix += "@" + QString::fromStdString(a.notifyAtUser) + " ";
        }
        return prefix + (content.isEmpty() ? QString::fromUtf8("提示") : content);
    }

    QString desc = type;
    if (a.probability >= 0 && a.probability < 100) {
        desc += QString::fromUtf8(" [%1%概率]").arg(a.probability);
    }
    return desc;
}
