#pragma once

#include <QWidget>
#include <QScrollArea>
#include <QPushButton>

class FeaturePanelWidget;
class DelaySliderWidget;
class HotkeyCaptureButton;
class QComboBox;
class QLineEdit;
class QRadioButton;

class ConfigPage : public QWidget
{
    Q_OBJECT
public:
    explicit ConfigPage(QWidget *parent = nullptr);

private:
    void setupUi();
    QWidget *createLaunchPanel();
    QWidget *createThrowPanel();
    QWidget *createMountPanel();
    QWidget *createMount2Panel();
    QWidget *createRecallPanel();
    void refreshState(); // Sync UI ← g_Config

    FeaturePanelWidget *m_launchPanel = nullptr;
    FeaturePanelWidget *m_throwPanel = nullptr;
    FeaturePanelWidget *m_mountPanel = nullptr;
    FeaturePanelWidget *m_mount2Panel = nullptr;
    FeaturePanelWidget *m_recallPanel = nullptr;

    // Launch controls
    QComboBox *m_launchModeCombo = nullptr;
    QLineEdit *m_launchLoopEdit = nullptr;
    DelaySliderWidget *m_launchD1 = nullptr;
    DelaySliderWidget *m_launchD2 = nullptr;
    DelaySliderWidget *m_launchRelease = nullptr;
    DelaySliderWidget *m_launchRand = nullptr;
    QPushButton *m_launchPressEBtn = nullptr;
    QWidget *m_launchPressEContainer = nullptr;
    DelaySliderWidget *m_launchPressEBefore = nullptr;
    DelaySliderWidget *m_launchPressEHold = nullptr;
    DelaySliderWidget *m_launchPressEAfter = nullptr;

    // Throw controls
    DelaySliderWidget *m_throwD1 = nullptr;
    DelaySliderWidget *m_throwD2 = nullptr;
    DelaySliderWidget *m_throwD3 = nullptr;
    DelaySliderWidget *m_throwD4 = nullptr;
    DelaySliderWidget *m_throwRand = nullptr;
    DelaySliderWidget *m_throwD5 = nullptr;

    // Mount controls
    QComboBox *m_mountOrderCombo = nullptr;
    QLineEdit *m_mountSlotEdit = nullptr;
    DelaySliderWidget *m_mountDelay1 = nullptr;
    DelaySliderWidget *m_mountDelay2 = nullptr;
    DelaySliderWidget *m_mountDelay3 = nullptr;
    DelaySliderWidget *m_mountCtrlBeforeDelay = nullptr;
    DelaySliderWidget *m_mountWheelAfterDelay = nullptr;
    DelaySliderWidget *m_mountCtrlAfterDelay = nullptr;
    DelaySliderWidget *m_mountSlotKeyHoldMs = nullptr;
    DelaySliderWidget *m_mountRKeyHoldMs = nullptr;
    DelaySliderWidget *m_mountEndDelay = nullptr;
    DelaySliderWidget *m_mountRand = nullptr;

    // Mount2 controls
    QComboBox *m_mount2OrderCombo = nullptr;
    QLineEdit *m_mount2SlotEdit = nullptr;
    DelaySliderWidget *m_mount2Delay1 = nullptr;
    DelaySliderWidget *m_mount2Delay2 = nullptr;
    DelaySliderWidget *m_mount2Delay3 = nullptr;
    DelaySliderWidget *m_mount2CtrlBeforeDelay = nullptr;
    DelaySliderWidget *m_mount2WheelAfterDelay = nullptr;
    DelaySliderWidget *m_mount2CtrlAfterDelay = nullptr;
    DelaySliderWidget *m_mount2SlotKeyHoldMs = nullptr;
    DelaySliderWidget *m_mount2RKeyHoldMs = nullptr;
    DelaySliderWidget *m_mount2EndDelay = nullptr;
    DelaySliderWidget *m_mount2Rand = nullptr;

    // Recall controls
    QRadioButton *m_recallMode1 = nullptr;
    QRadioButton *m_recallMode2 = nullptr;
    QLineEdit *m_recallLoopEdit = nullptr;
    DelaySliderWidget *m_recallD1 = nullptr;
    DelaySliderWidget *m_recallD2 = nullptr;
    DelaySliderWidget *m_recallD3 = nullptr;
    DelaySliderWidget *m_recallD4 = nullptr;
    DelaySliderWidget *m_recallD5 = nullptr;
    DelaySliderWidget *m_recallD6 = nullptr;
    DelaySliderWidget *m_recallD7 = nullptr;
    DelaySliderWidget *m_recallD8 = nullptr;
    DelaySliderWidget *m_recallRand = nullptr;

    bool m_refreshing = false; // Guard against recursive refresh
};
