#include "AutoRunMapPage.h"
#include "ToggleSwitch.h"
#include "CustomSpinBox.h"
#include "MapCanvas.h"
#include "globals_qt.h"
#include "auto_run_map.h"
#include "map_position_tracker.h"
#include "route_executor.h"
#include "image_match.h"

#include "minimap_detector.h"
#include "arrow_tracker.h"
#include "loftr_positioner.h"
#include "mining_engine.h"

#include <QtConcurrent>

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QTimer>
#include <QPushButton>
#include <QFrame>
#include <QTextEdit>
#include <QListWidget>
#include <QScrollBar>
#include <QDateTime>
#include <QAbstractItemView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QDialog>
#include <cmath>

static const QString CARD_STYLE   = "QFrame { background: #FFFFFF; border-radius: 8px; border: 1px solid #E8E8ED; }";
static const QString TITLE_STYLE  = "font-size: 14px; font-weight: 600; color: #212126; background: transparent; border: none;";
static const QString LABEL_STYLE  = "font-size: 13px; color: #666673; background: transparent; border: none;";
static const QString VALUE_STYLE  = "font-size: 13px; font-weight: 600; color: #212126; background: transparent; border: none;";
static const QString HINT_STYLE   = "font-size: 12px; color: #8C8C99; background: transparent; border: none;";

static const QString BTN_GREEN = "QPushButton { background: #29B366; color: white; border: none; border-radius: 5px; font-size: 13px; font-weight: 600; padding: 5px 12px; }"
                                 "QPushButton:hover { background: #2BB86A; }"
                                 "QPushButton:disabled { background: #B0B0B0; }";
static const QString BTN_RED   = "QPushButton { background: #E05252; color: white; border: none; border-radius: 5px; font-size: 13px; font-weight: 600; padding: 5px 12px; }"
                                 "QPushButton:hover { background: #E86060; }"
                                 "QPushButton:disabled { background: #B0B0B0; }";
static const QString BTN_GRAY  = "QPushButton { background: #F0F0F5; color: #212126; border: 1px solid #C0C0C8; border-radius: 5px; font-size: 13px; padding: 5px 12px; }"
                                 "QPushButton:hover { background: #E0E0E8; }"
                                 "QPushButton:disabled { background: #F5F5F5; color: #B0B0B0; }";
static const QString BTN_BLUE  = "QPushButton { background: #4D73F2; color: white; border: none; border-radius: 5px; font-size: 13px; font-weight: 600; padding: 5px 14px; }"
                                 "QPushButton:hover { background: #5B80F5; }"
                                 "QPushButton:disabled { background: #B0B0B0; }";

static const QString COMBO_STYLE = "QComboBox { font-size: 13px; padding: 6px 10px; border-radius: 6px; background: #F0F0F5; border: 1px solid #C0C0C8; }"
                                   "QComboBox:hover { border-color: #4D73F2; }";

static QLabel* mkLabel(const QString &text, const QString &style = LABEL_STYLE) {
    auto *l = new QLabel(text);
    l->setStyleSheet(style);
    return l;
}

static QFrame* mkCard() {
    auto *card = new QFrame();
    card->setStyleSheet(CARD_STYLE);
    return card;
}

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
        "QAbstractItemView { background: #FFFFFF; border: 1px solid #C0C0C8; border-radius: 4px; }"
        "QAbstractItemView::item { padding: 5px 8px; min-height: 24px; background: #FFFFFF; color: #212126; }"
        "QAbstractItemView::item:selected { background: rgba(77, 115, 242, 0.20); color: #212126; }"
        "QAbstractItemView::item:hover { background: rgba(77, 115, 242, 0.15); color: #212126; }"
    );
}

// ============================================================
// 构造函数
// ============================================================

AutoRunMapPage::AutoRunMapPage(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet("background: #F7F7FA;");

    m_tracker = new MapPositionTracker();
    m_executor = new RouteExecutor();

    m_minimapDetector = new MinimapDetector();
    m_arrowTracker = new ArrowTracker();
    m_loftrTracker = new LoFtrPositioner();
    m_miningEngine = new MiningEngine();

    m_executor->setMinimapDetector(m_minimapDetector);
    m_executor->setArrowTracker(m_arrowTracker);
    m_executor->setLoftrPositioner(m_loftrTracker);
    m_executor->setOrbTracker(m_tracker);
    m_executor->setMiningEngine(m_miningEngine);

    m_executor->onLog = [this](const std::string& msg) {
        QMetaObject::invokeMethod(this, [this, msg]() {
            addLog(QString::fromStdString(msg));
        }, Qt::QueuedConnection);
    };
    m_miningEngine->onLog = [this](const std::string& msg) {
        QMetaObject::invokeMethod(this, [this, msg]() {
            addLog("[采矿] " + QString::fromStdString(msg));
        }, Qt::QueuedConnection);
    };

    m_miningEngine->onMouseMoveRelative = [](int dx, int dy) {
        INPUT input = {};
        input.type = INPUT_MOUSE;
        input.mi.dx = dx;
        input.mi.dy = dy;
        input.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &input, sizeof(INPUT));
    };
    m_miningEngine->onMouseDown = []() {
        INPUT input = {};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        SendInput(1, &input, sizeof(INPUT));
    };
    m_miningEngine->onMouseUp = []() {
        INPUT input = {};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(1, &input, sizeof(INPUT));
    };
    m_miningEngine->onSleep = [](int ms) { Sleep(ms); };

    setupUi();

    const auto& cfg = g_Config.autoRunMap;
    m_executor->enableBattleEscape(cfg.enableBattleEscape);
    m_executor->enableStuckRecovery(cfg.enableStuckRecovery);
    m_executor->enableWaypointSkip(cfg.enableWaypointSkip);
    m_executor->enableMining(cfg.enableMining);
    m_executor->enableArrowHeading(cfg.enableArrowHeading);
    m_executor->setBattleWaitMs(cfg.battleWaitMs);
    m_executor->setStuckThreshold(cfg.stuckThreshold);
    m_executor->setReachRadius(cfg.waypointReachRadius);
    m_executor->setLoop(cfg.loopRoute);
    m_executor->setMoveInterval(cfg.moveIntervalMs);

    // 异步加载 LoFTR 模型
    if (m_loftrTracker) {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir = exePath;
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);

        std::string modelPath = cfg.loftrModelPath;
        int wlen = MultiByteToWideChar(CP_UTF8, 0, modelPath.c_str(), -1, nullptr, 0);
        std::wstring wmodel(wlen - 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, modelPath.c_str(), -1, &wmodel[0], wlen);
        int m = WideCharToMultiByte(CP_UTF8, 0, (exeDir + wmodel).c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string fullModelPath(m - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, (exeDir + wmodel).c_str(), -1, &fullModelPath[0], m, nullptr, nullptr);

        QtConcurrent::run([this, fullModelPath]() {
            bool ok = m_loftrTracker->loadModel(fullModelPath);
            QMetaObject::invokeMethod(this, [this, ok]() {
                if (ok) addLog("LoFTR 模型已加载");
                else addLog("LoFTR 模型加载失败");
            }, Qt::QueuedConnection);
        });
    }

    auto *refreshTimer = new QTimer(this);
    connect(refreshTimer, &QTimer::timeout, this, &AutoRunMapPage::refreshState);
    refreshTimer->start(200);

    // 执行主循环 — 后台线程
    m_tickTimer = new QTimer(this);
    connect(m_tickTimer, &QTimer::timeout, this, [this]() {
        if (!m_executor->isRunning()) return;
        if (m_workerRunning) return;
        m_workerRunning = true;
        QtConcurrent::run([this]() {
            ImageData screen = CaptureScreen(0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
            if (screen.width <= 0 || screen.height <= 0) {
                m_workerRunning = false;
                return;
            }
            cv::Mat screenMat(screen.height, screen.width, CV_8UC4, screen.pixels.data());
            cv::Mat screenBGR;
            cv::cvtColor(screenMat, screenBGR, cv::COLOR_BGRA2BGR);

            m_executor->tick(screenBGR);

            auto status = m_executor->getStatus();
            float cx = status.currentX, cy = status.currentY;
            QMetaObject::invokeMethod(this, [this, cx, cy]() {
                if (cx > 0 || cy > 0) m_mapCanvas->setCurrentPosition(cx, cy);
            }, Qt::QueuedConnection);
            m_workerRunning = false;
        });
    });

    // 自动加载路线列表
    QTimer::singleShot(300, this, [this]() { loadRouteList(); });

    // 自动加载大地图
    QtConcurrent::run([this]() {
        const auto& cfg = g_Config.autoRunMap;
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir = exePath;
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);

        std::string mapPath = cfg.logicMapPath;
        int wlen = MultiByteToWideChar(CP_UTF8, 0, mapPath.c_str(), -1, nullptr, 0);
        std::wstring wmap(wlen - 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, mapPath.c_str(), -1, &wmap[0], wlen);
        std::wstring fullPath = exeDir + wmap;

        std::string narrowPath(fullPath.begin(), fullPath.end());
        ImageData imgData = LoadPNG(narrowPath);
        if (imgData.width <= 0 || imgData.height <= 0) {
            QMetaObject::invokeMethod(this, [this, fullPath]() {
                addLog("大地图加载失败: " + QString::fromStdWString(fullPath));
            }, Qt::QueuedConnection);
            return;
        }

        QImage img(imgData.pixels.data(), imgData.width, imgData.height,
                   imgData.width * 4, QImage::Format_RGBA8888);
        QPixmap mapPixmap = QPixmap::fromImage(img.copy());

        QMetaObject::invokeMethod(this, [this, mapPixmap]() {
            if (!mapPixmap.isNull()) {
                m_mapCanvas->setMapImage(mapPixmap);
                addLog("大地图已加载 (" + QString::number(mapPixmap.width()) + "x" + QString::number(mapPixmap.height()) + ")");
            }
        }, Qt::QueuedConnection);
    });
}

// ============================================================
// 主布局
// ============================================================

void AutoRunMapPage::setupUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(16);

    auto *titleRow = new QHBoxLayout();
    titleRow->setSpacing(12);
    auto *title = mkLabel(QString::fromUtf8("自动跑图"), "font-size: 25px; font-weight: 600; color: #212126; border: none;");
    titleRow->addWidget(title);
    titleRow->addStretch();
    root->addLayout(titleRow);

    auto *columns = new QHBoxLayout();
    columns->setSpacing(16);

    auto *leftPanel   = new QWidget(); leftPanel->setFixedWidth(280);
    auto *centerPanel = new QWidget();
    auto *rightPanel  = new QWidget(); rightPanel->setFixedWidth(240);

    setupLeftPanel(leftPanel);
    setupCenterPanel(centerPanel);
    setupRightPanel(rightPanel);

    columns->addWidget(leftPanel);
    columns->addWidget(centerPanel, 1);
    columns->addWidget(rightPanel);

    root->addLayout(columns, 1);
}

// ============================================================
// 左侧控制面板
// ============================================================

void AutoRunMapPage::setupLeftPanel(QWidget *parent)
{
    auto *layout = new QVBoxLayout(parent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    // 1. 追踪状态
    auto *card1 = mkCard();
    auto *l1 = new QVBoxLayout(card1);
    l1->setContentsMargins(12, 10, 12, 12);
    l1->setSpacing(6);
    l1->addWidget(mkLabel(QString::fromUtf8("追踪状态"), TITLE_STYLE));
    m_statusLabel = mkLabel(QString::fromUtf8("⚪ 未启动"), VALUE_STYLE);
    l1->addWidget(m_statusLabel);
    auto *coordRow = new QHBoxLayout();
    coordRow->setSpacing(8);
    coordRow->addWidget(mkLabel(QString::fromUtf8("坐标:")));
    m_coordLabel = mkLabel("--", VALUE_STYLE);
    coordRow->addWidget(m_coordLabel);
    coordRow->addStretch();
    l1->addLayout(coordRow);
    auto *orientRow = new QHBoxLayout();
    orientRow->setSpacing(8);
    orientRow->addWidget(mkLabel(QString::fromUtf8("朝向:")));
    m_orientLabel = mkLabel("--", VALUE_STYLE);
    orientRow->addWidget(m_orientLabel);
    orientRow->addStretch();
    l1->addLayout(orientRow);
    layout->addWidget(card1);

    // 2. 路线选择
    auto *card2 = mkCard();
    auto *l2 = new QVBoxLayout(card2);
    l2->setContentsMargins(12, 10, 12, 12);
    l2->setSpacing(6);
    l2->addWidget(mkLabel(QString::fromUtf8("路线导航"), TITLE_STYLE));
    m_routeCombo = new QComboBox();
    m_routeCombo->setMinimumWidth(200);
    m_routeCombo->setStyleSheet(COMBO_STYLE);
    fixComboPopup(m_routeCombo);
    connect(m_routeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (m_refreshing || idx <= 0) return;
        QString filename = m_routeCombo->currentData().toString();
        if (filename.isEmpty()) return;
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir = exePath;
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);
        QString routePath = QString::fromStdWString(exeDir) + "navigate/routes/" + filename;
        QFile file(routePath);
        if (!file.open(QIODevice::ReadOnly)) return;
        QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        file.close();
        if (doc.isObject()) {
            m_currentRoute.name = doc["name"].toString().toStdString();
            m_currentRoute.waypoints.clear();
            QJsonArray wps = doc["waypoints"].toArray();
            for (const auto& v : wps) {
                QJsonObject obj = v.toObject();
                RouteWaypoint wp;
                wp.x = obj["x"].toDouble();
                wp.y = obj["y"].toDouble();
                wp.name = obj["name"].toString().toStdString();
                wp.action = obj["action"].toString("walk").toStdString();
                m_currentRoute.waypoints.push_back(wp);
            }
            updateWaypointList();
            m_mapCanvas->setWaypoints([&]() {
                std::vector<MapCanvas::Waypoint> v;
                for (const auto& w : m_currentRoute.waypoints)
                    v.push_back({w.x, w.y, QString::fromStdString(w.name)});
                return v;
            }());
            addLog(QString::fromUtf8("加载路线: %1 (%2个航点)")
                .arg(QString::fromStdString(m_currentRoute.name))
                .arg(m_currentRoute.waypoints.size()));
            m_startBtn->setEnabled(true);
        }
    });
    l2->addWidget(m_routeCombo);
    m_routeStatusLabel = mkLabel(QString::fromUtf8("未启用"), "font-size: 13px; font-weight: 600; color: #E05252; background: transparent; border: none;");
    l2->addWidget(m_routeStatusLabel);
    layout->addWidget(card2);

    // 3. 运行控制
    auto *card3 = mkCard();
    auto *l3 = new QVBoxLayout(card3);
    l3->setContentsMargins(12, 10, 12, 12);
    l3->setSpacing(6);
    l3->addWidget(mkLabel(QString::fromUtf8("运行控制"), TITLE_STYLE));
    m_startBtn = new QPushButton(QString::fromUtf8("▶ 开始跑图"));
    m_startBtn->setStyleSheet(BTN_GREEN);
    m_startBtn->setFixedHeight(26);
    m_startBtn->setEnabled(false);
    connect(m_startBtn, &QPushButton::clicked, this, &AutoRunMapPage::startExecution);
    l3->addWidget(m_startBtn);
    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(8);
    m_pauseBtn = new QPushButton(QString::fromUtf8("⏸ 暂停"));
    m_pauseBtn->setStyleSheet(BTN_GRAY);
    m_pauseBtn->setFixedHeight(26);
    m_pauseBtn->setEnabled(false);
    connect(m_pauseBtn, &QPushButton::clicked, this, [this]() {
        auto status = m_executor->getStatus();
        if (status.state == ExecState::Running) {
            m_executor->pause();
            m_pauseBtn->setText(QString::fromUtf8("▶ 继续"));
        } else if (status.state == ExecState::Paused) {
            m_executor->resume();
            m_pauseBtn->setText(QString::fromUtf8("⏸ 暂停"));
        }
    });
    btnRow->addWidget(m_pauseBtn);
    m_stopBtn = new QPushButton(QString::fromUtf8("⏹ 停止"));
    m_stopBtn->setStyleSheet(BTN_RED);
    m_stopBtn->setFixedHeight(26);
    m_stopBtn->setEnabled(false);
    connect(m_stopBtn, &QPushButton::clicked, this, &AutoRunMapPage::stopExecution);
    btnRow->addWidget(m_stopBtn);
    l3->addLayout(btnRow);

    auto *multiRow = new QHBoxLayout();
    multiRow->setSpacing(6);
    m_multiStartBtn = new QPushButton(QString::fromUtf8("▶ 多路线跑图"));
    m_multiStartBtn->setStyleSheet(BTN_BLUE);
    m_multiStartBtn->setFixedHeight(24);
    connect(m_multiStartBtn, &QPushButton::clicked, this, &AutoRunMapPage::startMultiRoute);
    multiRow->addWidget(m_multiStartBtn, 1);
    m_multiStopBtn = new QPushButton(QString::fromUtf8("⏹ 停止"));
    m_multiStopBtn->setStyleSheet(BTN_RED);
    m_multiStopBtn->setFixedHeight(24);
    m_multiStopBtn->setEnabled(false);
    connect(m_multiStopBtn, &QPushButton::clicked, this, &AutoRunMapPage::stopMultiRoute);
    multiRow->addWidget(m_multiStopBtn, 1);
    l3->addLayout(multiRow);
    layout->addWidget(card3);

    // 4. 参数设置
    auto *card4 = mkCard();
    auto *l4 = new QVBoxLayout(card4);
    l4->setContentsMargins(12, 10, 12, 12);
    l4->setSpacing(8);
    l4->addWidget(mkLabel(QString::fromUtf8("参数设置"), TITLE_STYLE));
    auto *row1 = new QHBoxLayout();
    row1->setSpacing(8);
    row1->addWidget(mkLabel(QString::fromUtf8("到达半径")));
    m_reachRadiusSpin = new CustomSpinBox();
    m_reachRadiusSpin->setFixedWidth(120);
    m_reachRadiusSpin->setRange(10, 200);
    m_reachRadiusSpin->setValue(g_Config.autoRunMap.waypointReachRadius);
    connect(m_reachRadiusSpin, QOverload<int>::of(&CustomSpinBox::valueChanged), this, [](int v) {
        g_Config.autoRunMap.waypointReachRadius = v; MarkConfigDirty();
    });
    row1->addWidget(m_reachRadiusSpin);
    row1->addWidget(mkLabel("px", HINT_STYLE));
    row1->addStretch();
    l4->addLayout(row1);
    auto *row2 = new QHBoxLayout();
    row2->setSpacing(8);
    row2->addWidget(mkLabel(QString::fromUtf8("移动间隔")));
    m_moveIntervalSpin = new CustomSpinBox();
    m_moveIntervalSpin->setFixedWidth(120);
    m_moveIntervalSpin->setRange(20, 500);
    m_moveIntervalSpin->setValue(g_Config.autoRunMap.moveIntervalMs);
    connect(m_moveIntervalSpin, QOverload<int>::of(&CustomSpinBox::valueChanged), this, [](int v) {
        g_Config.autoRunMap.moveIntervalMs = v; MarkConfigDirty();
    });
    row2->addWidget(m_moveIntervalSpin);
    row2->addWidget(mkLabel("ms", HINT_STYLE));
    row2->addStretch();
    l4->addLayout(row2);
    auto *row3a = new QHBoxLayout();
    row3a->setSpacing(8);
    row3a->addWidget(mkLabel(QString::fromUtf8("循环路线")));
    m_loopToggle = new ToggleSwitch();
    m_loopToggle->setCheckedState(g_Config.autoRunMap.loopRoute);
    connect(m_loopToggle, &ToggleSwitch::toggled, this, [](bool c) { g_Config.autoRunMap.loopRoute = c; MarkConfigDirty(); });
    row3a->addWidget(m_loopToggle);
    row3a->addStretch();
    l4->addLayout(row3a);
    auto *row3b = new QHBoxLayout();
    row3b->setSpacing(8);
    row3b->addWidget(mkLabel(QString::fromUtf8("视角转动")));
    m_mouseRotToggle = new ToggleSwitch();
    m_mouseRotToggle->setCheckedState(g_Config.autoRunMap.enableMouseRotation);
    connect(m_mouseRotToggle, &ToggleSwitch::toggled, this, [](bool c) { g_Config.autoRunMap.enableMouseRotation = c; MarkConfigDirty(); });
    row3b->addWidget(m_mouseRotToggle);
    row3b->addStretch();
    l4->addLayout(row3b);
    layout->addWidget(card4);

    // 5. 路线编辑
    auto *card5 = mkCard();
    auto *l5 = new QVBoxLayout(card5);
    l5->setContentsMargins(12, 10, 12, 12);
    l5->setSpacing(6);
    l5->addWidget(mkLabel(QString::fromUtf8("路线编辑"), TITLE_STYLE));
    auto *toolRow1 = new QHBoxLayout();
    toolRow1->setSpacing(4);
    m_addModeBtn = new QPushButton(QString::fromUtf8("➕ 添加"));
    m_addModeBtn->setStyleSheet(BTN_BLUE);
    m_addModeBtn->setFixedHeight(24);
    m_addModeBtn->setCheckable(true);
    connect(m_addModeBtn, &QPushButton::toggled, this, [this](bool checked) {
        m_addMode = checked;
        if (checked) {
            m_addModeBtn->setText(QString::fromUtf8("🎯 点击添加"));
            m_addModeBtn->setStyleSheet(BTN_RED);
        } else {
            m_addModeBtn->setText(QString::fromUtf8("➕ 添加"));
            m_addModeBtn->setStyleSheet(BTN_BLUE);
        }
    });
    toolRow1->addWidget(m_addModeBtn, 1);
    m_recordBtn = new QPushButton(QString::fromUtf8("🔴 录制"));
    m_recordBtn->setStyleSheet(BTN_RED);
    m_recordBtn->setFixedHeight(24);
    m_recordBtn->setCheckable(true);
    connect(m_recordBtn, &QPushButton::toggled, this, [this](bool checked) {
        if (checked) startRecording(); else stopRecording();
    });
    toolRow1->addWidget(m_recordBtn, 1);
    m_detectBtn = new QPushButton(QString::fromUtf8("📍 检测"));
    m_detectBtn->setStyleSheet(BTN_GRAY);
    m_detectBtn->setFixedHeight(24);
    connect(m_detectBtn, &QPushButton::clicked, this, &AutoRunMapPage::detectPosition);
    toolRow1->addWidget(m_detectBtn, 1);
    l5->addLayout(toolRow1);
    auto *toolRow2 = new QHBoxLayout();
    toolRow2->setSpacing(4);
    m_undoBtn = new QPushButton(QString::fromUtf8("↩ 撤销"));
    m_undoBtn->setStyleSheet(BTN_GRAY);
    m_undoBtn->setFixedHeight(24);
    connect(m_undoBtn, &QPushButton::clicked, this, &AutoRunMapPage::undoWaypoint);
    toolRow2->addWidget(m_undoBtn, 1);
    auto *insertBtn = new QPushButton(QString::fromUtf8("📌 插入"));
    insertBtn->setStyleSheet(BTN_GRAY);
    insertBtn->setFixedHeight(24);
    connect(insertBtn, &QPushButton::clicked, this, [this]() {
        int row = m_waypointList->currentRow();
        if (row < 0) { addLog(QString::fromUtf8("请先选中一个航点")); return; }
        m_addMode = true;
        m_addModeBtn->setChecked(true);
        addLog(QString::fromUtf8("将在航点 %1 后插入新航点，点击地图").arg(row + 1));
    });
    toolRow2->addWidget(insertBtn, 1);
    l5->addLayout(toolRow2);
    m_waypointList = new QListWidget();
    m_waypointList->setMaximumHeight(140);
    m_waypointList->setStyleSheet(
        "QListWidget { background: #FAFAFA; border: 1px solid #E0E0E8; border-radius: 6px; font-size: 13px; color: #333; }"
        "QListWidget::item { padding: 4px 8px; min-height: 22px; }"
        "QListWidget::item:selected { background: rgba(77, 115, 242, 0.20); }");
    l5->addWidget(m_waypointList);
    auto *editBtnRow = new QHBoxLayout();
    editBtnRow->setSpacing(6);
    m_removeWaypointBtn = new QPushButton(QString::fromUtf8("删除选中"));
    m_removeWaypointBtn->setStyleSheet(BTN_GRAY);
    m_removeWaypointBtn->setFixedHeight(24);
    connect(m_removeWaypointBtn, &QPushButton::clicked, this, [this]() {
        int row = m_waypointList->currentRow();
        if (row >= 0) removeWaypoint(row);
    });
    editBtnRow->addWidget(m_removeWaypointBtn, 1);
    m_clearRouteBtn = new QPushButton(QString::fromUtf8("清空路线"));
    m_clearRouteBtn->setStyleSheet(BTN_GRAY);
    m_clearRouteBtn->setFixedHeight(24);
    connect(m_clearRouteBtn, &QPushButton::clicked, this, &AutoRunMapPage::clearRoute);
    editBtnRow->addWidget(m_clearRouteBtn, 1);
    m_saveRouteBtn = new QPushButton(QString::fromUtf8("保存路线"));
    m_saveRouteBtn->setStyleSheet(BTN_GREEN);
    m_saveRouteBtn->setFixedHeight(24);
    m_saveRouteBtn->setMinimumWidth(80);
    connect(m_saveRouteBtn, &QPushButton::clicked, this, &AutoRunMapPage::saveCurrentRoute);
    editBtnRow->addWidget(m_saveRouteBtn, 1);
    l5->addLayout(editBtnRow);
    layout->addWidget(card5);

    // 6. 高级功能
    auto *card6 = mkCard();
    auto *l6 = new QVBoxLayout(card6);
    l6->setContentsMargins(12, 10, 12, 12);
    l6->setSpacing(6);
    l6->addWidget(mkLabel(QString::fromUtf8("高级功能"), TITLE_STYLE));

    auto *row6a = new QHBoxLayout(); row6a->setSpacing(8);
    row6a->addWidget(mkLabel(QString::fromUtf8("自动检测小地图")));
    m_autoDetectToggle = new ToggleSwitch();
    m_autoDetectToggle->setCheckedState(g_Config.autoRunMap.autoDetectMinimap);
    connect(m_autoDetectToggle, &ToggleSwitch::toggled, this, [](bool c) {
        g_Config.autoRunMap.autoDetectMinimap = c; MarkConfigDirty();
    });
    row6a->addWidget(m_autoDetectToggle); row6a->addStretch(); l6->addLayout(row6a);

    auto *row6b = new QHBoxLayout(); row6b->setSpacing(8);
    row6b->addWidget(mkLabel(QString::fromUtf8("箭头朝向辅助")));
    m_arrowHeadingToggle = new ToggleSwitch();
    m_arrowHeadingToggle->setCheckedState(g_Config.autoRunMap.enableArrowHeading);
    connect(m_arrowHeadingToggle, &ToggleSwitch::toggled, this, [this](bool c) {
        g_Config.autoRunMap.enableArrowHeading = c; MarkConfigDirty();
        m_executor->enableArrowHeading(c);
    });
    row6b->addWidget(m_arrowHeadingToggle); row6b->addStretch(); l6->addLayout(row6b);

    auto *row6c = new QHBoxLayout(); row6c->setSpacing(8);
    row6c->addWidget(mkLabel(QString::fromUtf8("自动采矿")));
    m_miningToggle = new ToggleSwitch();
    m_miningToggle->setCheckedState(g_Config.autoRunMap.enableMining);
    connect(m_miningToggle, &ToggleSwitch::toggled, this, [this](bool c) {
        g_Config.autoRunMap.enableMining = c; MarkConfigDirty();
        m_executor->enableMining(c);
    });
    row6c->addWidget(m_miningToggle); row6c->addStretch(); l6->addLayout(row6c);
    m_miningStatusLabel = mkLabel(QString::fromUtf8("采矿: 待开始"), HINT_STYLE);
    l6->addWidget(m_miningStatusLabel);

    auto *row6d = new QHBoxLayout(); row6d->setSpacing(8);
    row6d->addWidget(mkLabel(QString::fromUtf8("战斗逃跑")));
    m_battleEscapeToggle = new ToggleSwitch();
    m_battleEscapeToggle->setCheckedState(g_Config.autoRunMap.enableBattleEscape);
    connect(m_battleEscapeToggle, &ToggleSwitch::toggled, this, [this](bool c) {
        g_Config.autoRunMap.enableBattleEscape = c; MarkConfigDirty();
        m_executor->enableBattleEscape(c);
    });
    row6d->addWidget(m_battleEscapeToggle); row6d->addStretch(); l6->addLayout(row6d);

    auto *row6e = new QHBoxLayout(); row6e->setSpacing(8);
    row6e->addWidget(mkLabel(QString::fromUtf8("卡住恢复")));
    m_stuckRecoveryToggle = new ToggleSwitch();
    m_stuckRecoveryToggle->setCheckedState(g_Config.autoRunMap.enableStuckRecovery);
    connect(m_stuckRecoveryToggle, &ToggleSwitch::toggled, this, [this](bool c) {
        g_Config.autoRunMap.enableStuckRecovery = c; MarkConfigDirty();
        m_executor->enableStuckRecovery(c);
    });
    row6e->addWidget(m_stuckRecoveryToggle); row6e->addStretch(); l6->addLayout(row6e);

    layout->addWidget(card6);
    layout->addStretch();
}

// ============================================================
// 路线编辑
// ============================================================

void AutoRunMapPage::addWaypoint(float mapX, float mapY) {
    RouteWaypoint wp; wp.x = mapX; wp.y = mapY;
    wp.name = "P" + std::to_string(m_currentRoute.waypoints.size() + 1);
    m_currentRoute.waypoints.push_back(wp);
    updateWaypointList();
    m_mapCanvas->setWaypoints([&]() {
        std::vector<MapCanvas::Waypoint> v;
        for (const auto& w : m_currentRoute.waypoints) v.push_back({w.x, w.y, QString::fromStdString(w.name)});
        return v;
    }());
    addLog(QString::fromUtf8("添加航点 %1: (%2, %3)").arg(QString::fromStdString(wp.name)).arg(mapX, 0, 'f', 0).arg(mapY, 0, 'f', 0));
}

void AutoRunMapPage::removeWaypoint(int index) {
    if (index < 0 || index >= (int)m_currentRoute.waypoints.size()) return;
    auto name = m_currentRoute.waypoints[index].name;
    m_currentRoute.waypoints.erase(m_currentRoute.waypoints.begin() + index);
    updateWaypointList();
    m_mapCanvas->setWaypoints([&]() {
        std::vector<MapCanvas::Waypoint> v;
        for (const auto& w : m_currentRoute.waypoints) v.push_back({w.x, w.y, QString::fromStdString(w.name)});
        return v;
    }());
    addLog(QString::fromUtf8("删除航点: %1").arg(QString::fromStdString(name)));
}

void AutoRunMapPage::updateWaypointList() {
    m_waypointList->clear();
    for (size_t i = 0; i < m_currentRoute.waypoints.size(); i++) {
        const auto& wp = m_currentRoute.waypoints[i];
        m_waypointList->addItem(QString::fromUtf8("%1. %2 (%3, %4)").arg(i + 1).arg(QString::fromStdString(wp.name)).arg(wp.x, 0, 'f', 0).arg(wp.y, 0, 'f', 0));
    }
}

void AutoRunMapPage::clearRoute() {
    m_currentRoute.waypoints.clear();
    updateWaypointList();
    m_mapCanvas->setWaypoints({});
    addLog(QString::fromUtf8("路线已清空"));
}

void AutoRunMapPage::saveCurrentRoute() {
    if (m_currentRoute.waypoints.empty()) { addLog(QString::fromUtf8("路线为空，无法保存")); return; }
    bool ok;
    QString name = QInputDialog::getText(this, QString::fromUtf8("保存路线"),
        QString::fromUtf8("路线名称:"), QLineEdit::Normal,
        QString::fromStdString(m_currentRoute.name.empty() ? "新路线" : m_currentRoute.name), &ok);
    if (!ok || name.isEmpty()) return;
    m_currentRoute.name = name.toStdString();
    QJsonObject root; root["name"] = name;
    QJsonArray wps;
    for (const auto& wp : m_currentRoute.waypoints) {
        QJsonObject obj; obj["x"] = wp.x; obj["y"] = wp.y;
        obj["name"] = QString::fromStdString(wp.name);
        obj["action"] = QString::fromStdString(wp.action);
        wps.append(obj);
    }
    root["waypoints"] = wps;
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring exeDir = exePath;
    size_t pos = exeDir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);
    QString routesDir = QString::fromStdWString(exeDir) + "navigate/routes/";
    QDir().mkpath(routesDir);
    QString filename = QString::fromStdString(m_currentRoute.name).replace(" ", "_") + ".json";
    QString savePath = routesDir + filename;
    QFile file(savePath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson());
        file.close();
        addLog(QString::fromUtf8("路线已保存: %1 (%2个航点)").arg(filename).arg(m_currentRoute.waypoints.size()));
        loadRouteList();
    } else {
        addLog(QString::fromUtf8("保存失败: %1").arg(savePath));
    }
}

void AutoRunMapPage::loadRouteList() {
    m_routeCombo->clear();
    m_routeCombo->addItem(QString::fromUtf8("请选择路线"), "");
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring exeDir = exePath;
    size_t pos = exeDir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);
    QString routesDir = QString::fromStdWString(exeDir) + "navigate/routes/";
    QDir dir(routesDir);
    if (!dir.exists()) return;
    QStringList filters; filters << "*.json";
    for (const auto& fi : dir.entryInfoList(filters, QDir::Files)) {
        QFile file(fi.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) continue;
        QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        file.close();
        if (doc.isObject()) {
            QString routeName = doc["name"].toString(fi.baseName());
            m_routeCombo->addItem(routeName, fi.fileName());
        }
    }
}

// ============================================================
// 中间地图
// ============================================================

void AutoRunMapPage::setupCenterPanel(QWidget *parent) {
    auto *layout = new QVBoxLayout(parent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    auto *card = mkCard();
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(16, 14, 16, 14);
    cl->setSpacing(10);
    auto *headerRow = new QHBoxLayout();
    headerRow->addWidget(mkLabel(QString::fromUtf8("地图显示"), TITLE_STYLE));
    headerRow->addStretch();
    m_mapCoordLabel = mkLabel("--", HINT_STYLE);
    headerRow->addWidget(m_mapCoordLabel);
    cl->addLayout(headerRow);
    m_mapCanvas = new MapCanvas();
    connect(m_mapCanvas, &MapCanvas::mapClicked, this, [this](float x, float y) {
        if (m_addMode) {
            int selectedRow = m_waypointList->currentRow();
            if (selectedRow >= 0 && m_addModeBtn->text().contains(QString::fromUtf8("点击添加"))) {
                insertWaypoint(selectedRow + 1, x, y);
            } else {
                addWaypoint(x, y);
            }
            m_addModeBtn->setChecked(false);
        }
    });
    cl->addWidget(m_mapCanvas, 1);
    layout->addWidget(card, 1);
}

// ============================================================
// 右侧日志
// ============================================================

void AutoRunMapPage::setupRightPanel(QWidget *parent) {
    auto *layout = new QVBoxLayout(parent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    auto *card = mkCard();
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(16, 14, 16, 14);
    cl->setSpacing(8);
    auto *headerRow = new QHBoxLayout();
    headerRow->addWidget(mkLabel(QString::fromUtf8("运行日志"), TITLE_STYLE));
    headerRow->addStretch();
    m_logWindowBtn = new QPushButton(QString::fromUtf8("独立窗口"));
    m_logWindowBtn->setStyleSheet(BTN_BLUE);
    m_logWindowBtn->setFixedHeight(22);
    m_logWindowBtn->setFixedWidth(70);
    connect(m_logWindowBtn, &QPushButton::clicked, this, &AutoRunMapPage::openLogWindow);
    headerRow->addWidget(m_logWindowBtn);
    cl->addLayout(headerRow);
    m_logView = new QTextEdit();
    m_logView->setReadOnly(true);
    m_logView->setStyleSheet(
        "QTextEdit { background: #FAFAFA; border: 1px solid #E0E0E8; border-radius: 6px; "
        "padding: 8px; font-size: 13px; color: #333; font-family: 'Consolas', 'Microsoft YaHei UI', monospace; }");
    cl->addWidget(m_logView, 1);
    layout->addWidget(card, 1);
    addLog(QString::fromUtf8("自动跑图模块已加载"));
}

void AutoRunMapPage::addLog(const QString &msg) {
    m_logCount++;
    QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    QString line = QString("<span style='color:#8C8C99;'>%1</span> %2").arg(ts, msg);
    m_logView->append(line);
    auto *sb = m_logView->verticalScrollBar();
    if (sb) sb->setValue(sb->maximum());
    if (m_logViewExternal && m_logDialog && m_logDialog->isVisible()) {
        m_logViewExternal->append(line);
        auto *sb2 = m_logViewExternal->verticalScrollBar();
        if (sb2) sb2->setValue(sb2->maximum());
    }
}

void AutoRunMapPage::loadRoutes() { loadRouteList(); }

// ============================================================
// 执行控制
// ============================================================

void AutoRunMapPage::startExecution() {
    if (m_currentRoute.waypoints.empty()) {
        addLog(QString::fromUtf8("请先编辑或选择一条路线"));
        return;
    }
    std::vector<ExecWaypoint> wps;
    for (const auto& wp : m_currentRoute.waypoints) {
        ExecWaypoint ewp; ewp.x = wp.x; ewp.y = wp.y; ewp.name = wp.name; ewp.action = wp.action;
        wps.push_back(ewp);
    }
    const auto& cfg = g_Config.autoRunMap;
    m_executor->setRoute(wps);
    m_executor->setLoop(cfg.loopRoute);
    m_executor->setReachRadius((float)cfg.waypointReachRadius);
    m_executor->setMoveInterval(cfg.moveIntervalMs);
    m_executor->setMouseRotation(cfg.enableMouseRotation);

    if (!m_tracker->isLoaded()) {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir = exePath;
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);
        std::string mapPath = cfg.logicMapPath;
        int wlen = MultiByteToWideChar(CP_UTF8, 0, mapPath.c_str(), -1, nullptr, 0);
        std::wstring wmap(wlen - 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, mapPath.c_str(), -1, &wmap[0], wlen);
        std::string fullPath = [&]() {
            int m = WideCharToMultiByte(CP_UTF8, 0, (exeDir + wmap).c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string s(m - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, (exeDir + wmap).c_str(), -1, &s[0], m, nullptr, nullptr);
            return s;
        }();
        if (m_tracker->loadMap(fullPath, cfg.mapNFeatures)) {
            addLog(QString::fromUtf8("参考地图已加载 (%1x%2, %3个特征点)")
                .arg(m_tracker->mapWidth()).arg(m_tracker->mapHeight()).arg(cfg.mapNFeatures));
            ImageData mapImg = LoadPNG(fullPath);
            if (mapImg.width > 0 && mapImg.height > 0) {
                QImage qimg(mapImg.pixels.data(), mapImg.width, mapImg.height, mapImg.width * 4, QImage::Format_RGBA8888);
                QPixmap mapPixmap = QPixmap::fromImage(qimg.copy());
                if (!mapPixmap.isNull()) m_mapCanvas->setMapImage(mapPixmap);
            }
            if (m_loftrTracker && m_loftrTracker->isLoaded()) {
                m_loftrTracker->loadMap(fullPath);
                addLog("LoFTR 大地图已加载");
            }
        } else {
            addLog(QString::fromUtf8("参考地图加载失败: %1").arg(QString::fromStdString(fullPath)));
            return;
        }
    }
    m_executor->start();
    m_tickTimer->start(cfg.moveIntervalMs);
    m_startBtn->setEnabled(false);
    m_pauseBtn->setEnabled(true);
    m_stopBtn->setEnabled(true);
}

void AutoRunMapPage::stopExecution() {
    m_executor->stop();
    if (m_miningEngine) m_miningEngine->stop();
    m_tickTimer->stop();
    m_mapCanvas->clearPosition();
    m_startBtn->setEnabled(!m_currentRoute.waypoints.empty());
    m_pauseBtn->setEnabled(false);
    m_pauseBtn->setText(QString::fromUtf8("⏸ 暂停"));
    m_stopBtn->setEnabled(false);
}

// ============================================================
// 状态刷新
// ============================================================

void AutoRunMapPage::refreshState() {
    m_refreshing = true;
    auto status = m_executor->getStatus();

    if (status.state == ExecState::Running) {
        m_statusLabel->setText(QString::fromUtf8("🟢 运行中"));
        m_statusLabel->setStyleSheet("font-size: 14px; font-weight: 600; color: #22A06B; background: transparent; border: none;");
    } else if (status.state == ExecState::Paused) {
        m_statusLabel->setText(QString::fromUtf8("🟡 已暂停"));
        m_statusLabel->setStyleSheet("font-size: 14px; font-weight: 600; color: #E6A817; background: transparent; border: none;");
    } else if (status.state == ExecState::Finished) {
        m_statusLabel->setText(QString::fromUtf8("✅ 已完成"));
        m_statusLabel->setStyleSheet("font-size: 14px; font-weight: 600; color: #22A06B; background: transparent; border: none;");
    } else if (status.inBattle) {
        m_statusLabel->setText(QString::fromUtf8("⚔ 战斗中..."));
        m_statusLabel->setStyleSheet("font-size: 14px; font-weight: 600; color: #E05252; background: transparent; border: none;");
    } else if (status.isMining) {
        m_statusLabel->setText(QString::fromUtf8("⛏ 采矿中..."));
        m_statusLabel->setStyleSheet("font-size: 14px; font-weight: 600; color: #4D73F2; background: transparent; border: none;");
    } else if (status.isStuck) {
        m_statusLabel->setText(QString::fromUtf8("🚧 卡住恢复中"));
        m_statusLabel->setStyleSheet("font-size: 14px; font-weight: 600; color: #E6A817; background: transparent; border: none;");
    } else {
        m_statusLabel->setText(QString::fromUtf8("⚪ 未启动"));
        m_statusLabel->setStyleSheet("font-size: 14px; font-weight: 600; color: #8C8C99; background: transparent; border: none;");
    }

    if (status.currentX > 0 || status.currentY > 0) {
        m_coordLabel->setText(QString::asprintf("%.0f, %.0f", status.currentX, status.currentY));
        m_mapCoordLabel->setText(QString::asprintf("(%.0f, %.0f)", status.currentX, status.currentY));
    } else {
        m_coordLabel->setText("--");
        m_mapCoordLabel->setText("--");
    }

    if (status.heading >= 0) {
        QString dir;
        float h = status.heading;
        if (h < 22.5 || h >= 337.5) dir = "北";
        else if (h < 67.5) dir = "东北";
        else if (h < 112.5) dir = "东";
        else if (h < 157.5) dir = "东南";
        else if (h < 202.5) dir = "南";
        else if (h < 247.5) dir = "西南";
        else if (h < 292.5) dir = "西";
        else dir = "西北";
        m_orientLabel->setText(QString::asprintf("%.0f° ", status.heading) + dir);
    } else {
        m_orientLabel->setText("--");
    }

    if (status.totalWaypoints > 0) {
        QString name = QString::fromStdString(status.currentWpName);
        if (name.isEmpty()) name = "#";
        m_routeStatusLabel->setText(QString::fromUtf8("点%1/%2 %3 (%4m)")
            .arg(status.currentIdx + 1).arg(status.totalWaypoints)
            .arg(name).arg(QString::number((int)status.distanceToTarget)));
        m_routeStatusLabel->setStyleSheet("font-size: 13px; font-weight: 600; color: #22A06B; background: transparent; border: none;");
    }

    bool isRunning = (status.state == ExecState::Running || status.state == ExecState::Paused);
    m_startBtn->setEnabled(!isRunning && !m_currentRoute.waypoints.empty());
    m_pauseBtn->setEnabled(isRunning);
    m_stopBtn->setEnabled(isRunning);

    if (m_miningEngine && m_miningEngine->isRunning()) {
        m_miningStatusLabel->setText(QString::fromUtf8("采矿: %1次 | 检测: %2次")
            .arg(m_miningEngine->getMineCount()).arg(m_miningEngine->getDetectionCount()));
    }

    m_refreshing = false;
}

// ============================================================
// 检测位置
// ============================================================

void AutoRunMapPage::detectPosition() {
    if (!m_tracker->isLoaded()) {
        const auto& cfg = g_Config.autoRunMap;
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir = exePath;
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);
        std::string mapPath = cfg.logicMapPath;
        int wlen = MultiByteToWideChar(CP_UTF8, 0, mapPath.c_str(), -1, nullptr, 0);
        std::wstring wmap(wlen - 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, mapPath.c_str(), -1, &wmap[0], wlen);
        int m = WideCharToMultiByte(CP_UTF8, 0, (exeDir + wmap).c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string fullPath(m - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, (exeDir + wmap).c_str(), -1, &fullPath[0], m, nullptr, nullptr);
        if (!m_tracker->loadMap(fullPath, cfg.mapNFeatures)) {
            addLog(QString::fromUtf8("参考地图未找到，无法检测位置"));
            return;
        }
        addLog(QString::fromUtf8("参考地图已加载"));
    }
    const auto& cfg = g_Config.autoRunMap;
    ImageData minimap = CaptureScreen(cfg.minimapX, cfg.minimapY, cfg.minimapW, cfg.minimapH);
    if (minimap.width <= 0 || minimap.height <= 0) {
        addLog(QString::fromUtf8("小地图截取失败"));
        return;
    }
    cv::Mat minimapMat(minimap.height, minimap.width, CV_8UC4, minimap.pixels.data());
    cv::Mat bgr;
    cv::cvtColor(minimapMat, bgr, cv::COLOR_BGRA2BGR);
    auto result = m_tracker->match(bgr);
    if (result.found) {
        addLog(QString::fromUtf8("当前位置: (%1, %2) 置信度: %3 匹配点: %4")
            .arg(QString::number(result.x, 'f', 0)).arg(QString::number(result.y, 'f', 0))
            .arg(QString::number(result.confidence, 'f', 2)).arg(result.inliers));
        m_mapCanvas->setCurrentPosition(result.x, result.y);
        m_startBtn->setEnabled(true);
    } else {
        addLog(QString::fromUtf8("位置检测失败 (匹配点: %1, 内点: %2)")
            .arg(result.matchCount).arg(result.inliers));
    }
}

// ============================================================
// 录制
// ============================================================

void AutoRunMapPage::startRecording() {
    if (!m_tracker->isLoaded()) {
        detectPosition();
        if (!m_tracker->isLoaded()) { m_recordBtn->setChecked(false); return; }
    }
    m_recording = true;
    m_currentRoute.waypoints.clear();
    updateWaypointList();
    m_mapCanvas->setWaypoints({});
    if (!m_recordTimer) {
        m_recordTimer = new QTimer(this);
        connect(m_recordTimer, &QTimer::timeout, this, [this]() {
            if (!m_recording) return;
            const auto& cfg = g_Config.autoRunMap;
            ImageData minimap = CaptureScreen(cfg.minimapX, cfg.minimapY, cfg.minimapW, cfg.minimapH);
            if (minimap.width <= 0) return;
            cv::Mat minimapMat(minimap.height, minimap.width, CV_8UC4, minimap.pixels.data());
            cv::Mat bgr;
            cv::cvtColor(minimapMat, bgr, cv::COLOR_BGRA2BGR);
            auto result = m_tracker->match(bgr);
            if (result.found) {
                if (!m_currentRoute.waypoints.empty()) {
                    const auto& last = m_currentRoute.waypoints.back();
                    float dx = result.x - last.x;
                    float dy = result.y - last.y;
                    if (sqrt(dx * dx + dy * dy) < 20) return;
                }
                RouteWaypoint wp;
                wp.x = result.x; wp.y = result.y;
                wp.name = "P" + std::to_string(m_currentRoute.waypoints.size() + 1);
                m_currentRoute.waypoints.push_back(wp);
                updateWaypointList();
                m_mapCanvas->setWaypoints([&]() {
                    std::vector<MapCanvas::Waypoint> v;
                    for (const auto& w : m_currentRoute.waypoints) v.push_back({w.x, w.y, QString::fromStdString(w.name)});
                    return v;
                }());
                m_mapCanvas->setCurrentPosition(result.x, result.y);
            }
        });
    }
    m_recordTimer->start(500);
    m_recordBtn->setText(QString::fromUtf8("⏹ 停止录制"));
    addLog(QString::fromUtf8("开始录制路线，请在游戏中移动..."));
}

void AutoRunMapPage::stopRecording() {
    m_recording = false;
    if (m_recordTimer) m_recordTimer->stop();
    m_recordBtn->setText(QString::fromUtf8("🔴 录制"));
    addLog(QString::fromUtf8("录制完成，共 %1 个航点").arg(m_currentRoute.waypoints.size()));
}

// ============================================================
// 插入/撤销
// ============================================================

void AutoRunMapPage::insertWaypoint(int index, float mapX, float mapY) {
    if (index < 0 || index > (int)m_currentRoute.waypoints.size()) return;
    RouteWaypoint wp; wp.x = mapX; wp.y = mapY;
    wp.name = "P" + std::to_string(index + 1);
    m_currentRoute.waypoints.insert(m_currentRoute.waypoints.begin() + index, wp);
    for (size_t i = 0; i < m_currentRoute.waypoints.size(); i++)
        m_currentRoute.waypoints[i].name = "P" + std::to_string(i + 1);
    updateWaypointList();
    m_mapCanvas->setWaypoints([&]() {
        std::vector<MapCanvas::Waypoint> v;
        for (const auto& w : m_currentRoute.waypoints) v.push_back({w.x, w.y, QString::fromStdString(w.name)});
        return v;
    }());
    addLog(QString::fromUtf8("插入航点 %1: (%2, %3)").arg(QString::fromStdString(wp.name)).arg(mapX, 0, 'f', 0).arg(mapY, 0, 'f', 0));
}

void AutoRunMapPage::undoWaypoint() {
    if (m_currentRoute.waypoints.empty()) return;
    auto name = m_currentRoute.waypoints.back().name;
    m_currentRoute.waypoints.pop_back();
    updateWaypointList();
    m_mapCanvas->setWaypoints([&]() {
        std::vector<MapCanvas::Waypoint> v;
        for (const auto& w : m_currentRoute.waypoints) v.push_back({w.x, w.y, QString::fromStdString(w.name)});
        return v;
    }());
    addLog(QString::fromUtf8("撤销航点: %1").arg(QString::fromStdString(name)));
}

// ============================================================
// 独立日志窗口
// ============================================================

void AutoRunMapPage::openLogWindow() {
    if (m_logDialog) { m_logDialog->show(); m_logDialog->raise(); return; }
    m_logDialog = new QDialog(this);
    m_logDialog->setWindowTitle(QString::fromUtf8("AisenX - 运行日志"));
    m_logDialog->resize(500, 400);
    m_logDialog->setStyleSheet("background: #F7F7FA;");
    auto *layout = new QVBoxLayout(m_logDialog);
    layout->setContentsMargins(12, 12, 12, 12);
    m_logViewExternal = new QTextEdit();
    m_logViewExternal->setReadOnly(true);
    m_logViewExternal->setStyleSheet(
        "QTextEdit { background: #FAFAFA; border: 1px solid #E0E0E8; border-radius: 6px; "
        "padding: 8px; font-size: 13px; color: #333; font-family: 'Consolas', monospace; }");
    layout->addWidget(m_logViewExternal);
    m_logViewExternal->setHtml(m_logView->toHtml());
    m_logDialog->show();
}

// ============================================================
// 多路线跑图
// ============================================================

void AutoRunMapPage::startMultiRoute() {
    m_multiRoutes.clear();
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring exeDir = exePath;
    size_t pos = exeDir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);
    QString routesDir = QString::fromStdWString(exeDir) + "navigate/routes/";
    QDir dir(routesDir);
    if (!dir.exists()) { addLog(QString::fromUtf8("没有找到路线文件")); return; }
    QStringList filters; filters << "*.json";
    for (const auto& fi : dir.entryInfoList(filters, QDir::Files)) {
        QFile file(fi.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) continue;
        QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        file.close();
        if (!doc.isObject()) continue;
        RouteData route;
        route.name = doc["name"].toString().toStdString();
        QJsonArray wps = doc["waypoints"].toArray();
        for (const auto& v : wps) {
            QJsonObject obj = v.toObject();
            RouteWaypoint wp;
            wp.x = obj["x"].toDouble(); wp.y = obj["y"].toDouble();
            wp.name = obj["name"].toString().toStdString();
            route.waypoints.push_back(wp);
        }
        if (!route.waypoints.empty()) m_multiRoutes.push_back(route);
    }
    if (m_multiRoutes.empty()) { addLog(QString::fromUtf8("没有可用路线")); return; }
    m_multiRunning = true;
    m_multiRouteIdx = 0;
    m_multiStartBtn->setEnabled(false);
    m_multiStopBtn->setEnabled(true);
    m_startBtn->setEnabled(false);
    addLog(QString::fromUtf8("多路线跑图开始，共 %1 条路线").arg(m_multiRoutes.size()));
    if (!m_tickTimer->property("multiRouteConnected").toBool()) {
        connect(m_tickTimer, &QTimer::timeout, this, [this]() {
            if (!m_multiRunning) return;
            auto status = m_executor->getStatus();
            if (status.state == ExecState::Finished) {
                m_multiRouteIdx++;
                if (m_multiRouteIdx < (int)m_multiRoutes.size()) {
                    addLog(QString::fromUtf8("切换到路线 %1/%2: %3")
                        .arg(m_multiRouteIdx + 1).arg(m_multiRoutes.size())
                        .arg(QString::fromStdString(m_multiRoutes[m_multiRouteIdx].name)));
                    m_currentRoute = m_multiRoutes[m_multiRouteIdx];
                    std::vector<ExecWaypoint> wps;
                    for (const auto& wp : m_currentRoute.waypoints) {
                        ExecWaypoint ewp; ewp.x = wp.x; ewp.y = wp.y; ewp.name = wp.name; ewp.action = wp.action;
                        wps.push_back(ewp);
                    }
                    m_executor->setRoute(wps);
                    m_executor->start();
                } else {
                    addLog(QString::fromUtf8("多路线跑图全部完成！"));
                    m_multiRunning = false;
                    m_multiStartBtn->setEnabled(true);
                    m_multiStopBtn->setEnabled(false);
                    m_startBtn->setEnabled(true);
                }
            }
        });
        m_tickTimer->setProperty("multiRouteConnected", true);
    }
    m_currentRoute = m_multiRoutes[0];
    startExecution();
}

void AutoRunMapPage::stopMultiRoute() {
    m_multiRunning = false;
    stopExecution();
    m_multiStartBtn->setEnabled(true);
    m_multiStopBtn->setEnabled(false);
    addLog(QString::fromUtf8("多路线跑图已停止"));
}
