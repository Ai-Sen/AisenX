#pragma once

#include <QDialog>
#include <QLabel>
#include <QTimer>

class HardwareCheckDialog : public QDialog
{
    Q_OBJECT
public:
    explicit HardwareCheckDialog(QWidget *parent = nullptr);

    bool isHardwareDetected() const { return m_hardwareDetected; }
    bool isUserCancelled() const { return m_userCancelled; }

protected:
    void closeEvent(QCloseEvent *event) override;
    void reject() override;

private slots:
    void checkHardware();

private:
    void setupUi();

    QLabel *m_statusLabel = nullptr;
    QLabel *m_dotLabel = nullptr;
    QTimer *m_checkTimer = nullptr;
    bool m_hardwareDetected = false;
    bool m_userCancelled = false;
    int m_dotCount = 0;
};
