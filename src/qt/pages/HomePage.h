#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

class HotkeyCaptureButton;

class HomePage : public QWidget
{
    Q_OBJECT
public:
    explicit HomePage(QWidget *parent = nullptr);

private:
    void setupUi();
    void refreshState();

    QPushButton *m_globalToggleBtn = nullptr;
    HotkeyCaptureButton *m_globalHotkeyBtn = nullptr;
    QPushButton *m_inputModeBtn = nullptr;
    QLabel *m_hwStatusLabel = nullptr;
};
