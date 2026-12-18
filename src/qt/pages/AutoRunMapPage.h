#pragma once
#include <QWidget>
#include <vector>
#include <string>

class QComboBox;
class QLabel;
class QPushButton;
class QTextEdit;
class QListWidget;
class QTimer;
class ToggleSwitch;
class CustomSpinBox;
class MapCanvas;
class MapPositionTracker;
class RouteExecutor;
class QDialog;

class MinimapDetector;
class ArrowTracker;
class LoFtrPositioner;
class MiningEngine;

struct RouteWaypoint {
    float x = 0;
    float y = 0;
    std::string name;
    std::string action = "walk";
};

struct RouteData {
    std::string name;
    std::vector<RouteWaypoint> waypoints;
};

class AutoRunMapPage : public QWidget {
    Q_OBJECT
public:
    explicit AutoRunMapPage(QWidget *parent = nullptr);

private:
    void setupUi();
    void setupLeftPanel(QWidget *parent);
    void setupCenterPanel(QWidget *parent);
    void setupRightPanel(QWidget *parent);
    void refreshState();
    void loadRoutes();
    void addLog(const QString &msg);

    void addWaypoint(float mapX, float mapY);
    void insertWaypoint(int index, float mapX, float mapY);
    void removeWaypoint(int index);
    void updateWaypointList();
    void saveCurrentRoute();
    void loadRouteList();
    void clearRoute();
    void undoWaypoint();

    void startRecording();
    void stopRecording();
    bool m_recording = false;
    QTimer *m_recordTimer = nullptr;
    QPushButton *m_recordBtn = nullptr;

    void detectPosition();
    QPushButton *m_detectBtn = nullptr;

    void startMultiRoute();
    void stopMultiRoute();
    bool m_multiRunning = false;
    int m_multiRouteIdx = 0;
    std::vector<RouteData> m_multiRoutes;
    QPushButton *m_multiStartBtn = nullptr;
    QPushButton *m_multiStopBtn = nullptr;

    void openLogWindow();
    QDialog *m_logDialog = nullptr;
    QTextEdit *m_logViewExternal = nullptr;
    QPushButton *m_logWindowBtn = nullptr;

    QLabel *m_statusLabel = nullptr;
    QLabel *m_coordLabel = nullptr;
    QLabel *m_orientLabel = nullptr;
    QComboBox *m_routeCombo = nullptr;
    QPushButton *m_startBtn = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QLabel *m_routeStatusLabel = nullptr;
    CustomSpinBox *m_reachRadiusSpin = nullptr;
    CustomSpinBox *m_moveIntervalSpin = nullptr;
    ToggleSwitch *m_loopToggle = nullptr;
    ToggleSwitch *m_mouseRotToggle = nullptr;

    QListWidget *m_waypointList = nullptr;
    QPushButton *m_addModeBtn = nullptr;
    QPushButton *m_removeWaypointBtn = nullptr;
    QPushButton *m_clearRouteBtn = nullptr;
    QPushButton *m_saveRouteBtn = nullptr;
    QPushButton *m_undoBtn = nullptr;
    bool m_addMode = false;

    MapCanvas *m_mapCanvas = nullptr;
    QLabel *m_mapCoordLabel = nullptr;

    QTextEdit *m_logView = nullptr;
    int m_logCount = 0;

    RouteData m_currentRoute;
    bool m_refreshing = false;

    MapPositionTracker *m_tracker = nullptr;
    RouteExecutor *m_executor = nullptr;
    QTimer *m_tickTimer = nullptr;
    std::atomic<bool> m_workerRunning{false};
    void startExecution();
    void stopExecution();

    MinimapDetector *m_minimapDetector = nullptr;
    ArrowTracker *m_arrowTracker = nullptr;
    LoFtrPositioner *m_loftrTracker = nullptr;
    MiningEngine *m_miningEngine = nullptr;

    ToggleSwitch *m_miningToggle = nullptr;
    ToggleSwitch *m_battleEscapeToggle = nullptr;
    ToggleSwitch *m_stuckRecoveryToggle = nullptr;
    ToggleSwitch *m_autoDetectToggle = nullptr;
    ToggleSwitch *m_arrowHeadingToggle = nullptr;
    QLabel *m_miningStatusLabel = nullptr;
};
