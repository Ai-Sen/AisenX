#pragma once
#include <QWidget>

class FeaturePanelWidget;
class QComboBox;
class QLabel;
class ToggleSwitch;
class CustomSpinBox;
class DelaySliderWidget;

class AutomationPage : public QWidget {
    Q_OBJECT
public:
    explicit AutomationPage(QWidget *parent = nullptr);

private:
    void setupUi();
    void refreshState();

    // Auto Capture
    FeaturePanelWidget *m_capturePanel = nullptr;
    QComboBox *m_acModelCombo = nullptr;
    DelaySliderWidget *m_acConfDelay = nullptr;
    DelaySliderWidget *m_acNmsDelay = nullptr;
    QComboBox *m_acResCombo = nullptr;
    CustomSpinBox *m_acSearchSpin = nullptr;
    DelaySliderWidget *m_acMoveDurDelay = nullptr;

    // Auto Clear Box
    FeaturePanelWidget *m_clearPanel = nullptr;
    ToggleSwitch *m_cbJuNengToggle = nullptr;
    QComboBox *m_cbResCombo = nullptr;
    DelaySliderWidget *m_cbMoveDurDelay = nullptr;
    CustomSpinBox *m_cbSearchSpin = nullptr;
    CustomSpinBox *m_cbAlignSpin = nullptr;
    QComboBox *m_cbSpiritCombo = nullptr;
    QComboBox *m_cbSkillCombo = nullptr;
    CustomSpinBox *m_cbSkillWaitSpin = nullptr;
    CustomSpinBox *m_cbCaptureWaitSpin = nullptr;
    CustomSpinBox *m_cbRecoverSpin = nullptr;
    CustomSpinBox *m_cbRecoverMulSpin = nullptr;
    CustomSpinBox *m_cbRotateSpin = nullptr;
    ToggleSwitch *m_cbGpuToggle = nullptr;

    bool m_refreshing = false;
};
