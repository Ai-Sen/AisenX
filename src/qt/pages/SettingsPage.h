#pragma once
#include <QWidget>

class QComboBox;
class QCheckBox;
class QProgressBar;
class CustomSpinBox;
class DelaySliderWidget;
class QPushButton;
class QLabel;
class QTimer;

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget *parent = nullptr);

private:
    void setupUi();
    void syncUiFromConfig();

    // Left column
    QComboBox *m_notifyCombo = nullptr;
    QPushButton *m_debugToggleBtn = nullptr;
    DelaySliderWidget *m_overlayXDelay = nullptr;
    DelaySliderWidget *m_overlayYDelay = nullptr;
    DelaySliderWidget *m_runOverlayXDelay = nullptr;
    DelaySliderWidget *m_runOverlayYDelay = nullptr;

    // Overlay settings (shown when notifyMode==1)
    QWidget *m_overlaySettingsWidget = nullptr;

    // Bubble notification settings (shown when notifyMode==2)
    QWidget *m_bubbleSettingsWidget = nullptr;
    DelaySliderWidget *m_notifyDurationDelay = nullptr;

    // Right column
};
