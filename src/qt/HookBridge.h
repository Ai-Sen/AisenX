#pragma once
#include <QObject>
#include <QString>

// Bridge between Win32 hooks (hooks.cpp) and Qt signal/slot system
// Hooks call static methods -> those emit signals via singleton -> Qt UI connects
class HookBridge : public QObject
{
    Q_OBJECT
public:
    static HookBridge *instance();

    // Called from hooks.cpp (thread-safe via QueuedConnection)
    static void notifyGlobalToggle(bool enabled);
    static void notifyScriptTriggered(const QString &scriptName);
    static void notifyScriptStopped(const QString &scriptName);
    static void notifyFeatureToggled(const QString &featureName, bool enabled);
    static void notifyHotkeyCaptured(const QString &keyName);
    static void notifyF10Pressed();
    static void notifyF11Pressed();
    static void notifyF12Pressed();

signals:
    void globalToggleChanged(bool enabled);
    void scriptTriggered(const QString &scriptName);
    void scriptStopped(const QString &scriptName);
    void featureToggled(const QString &featureName, bool enabled);
    void hotkeyCaptured(const QString &keyName);
    void f10Pressed();
    void f11Pressed();
    void f12Pressed();

private:
    explicit HookBridge(QObject *parent = nullptr);
    static HookBridge *s_instance;
};
