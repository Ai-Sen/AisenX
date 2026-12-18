#pragma once

#include <QPushButton>
#include <QKeyEvent>
#include <QTimer>

struct Hotkey;

class HotkeyCaptureButton : public QPushButton
{
    Q_OBJECT
public:
    explicit HotkeyCaptureButton(QWidget *parent = nullptr);

    void setHotkeyName(const QString &name);
    QString hotkeyName() const { return m_hotkeyName; }

    // Set the target Hotkey struct (from g_Config) for direct hook integration
    void setTargetHotkey(Hotkey *target);

    bool isCapturing() const { return m_capturing; }
    void startCapture();
    void cancelCapture();

    // Get display name for a hotkey (static, can be used externally)
    static QString getDisplayName(const QString &keyName);

signals:
    void hotkeyCaptured(const QString &keyName);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void finishCapture(const QString &keyName);
    void updateStyle();
    void onHookCaptureComplete();
    static QString vkToKeyName(int vk);

    bool m_capturing = false;
    bool m_wasGlobalEnabled = false; // Save global switch state before capture
    QString m_hotkeyName;
    Hotkey *m_targetHotkey = nullptr;
    QTimer *m_pollTimer = nullptr;
};
