#include "HookBridge.h"
#include <QMetaObject>
#include <QCoreApplication>

HookBridge *HookBridge::s_instance = nullptr;

HookBridge::HookBridge(QObject *parent)
    : QObject(parent)
{
}

HookBridge *HookBridge::instance()
{
    if (!s_instance) {
        s_instance = new HookBridge(QCoreApplication::instance());
    }
    return s_instance;
}

void HookBridge::notifyGlobalToggle(bool enabled)
{
    QMetaObject::invokeMethod(instance(), "globalToggleChanged",
        Qt::QueuedConnection, Q_ARG(bool, enabled));
}

void HookBridge::notifyScriptTriggered(const QString &scriptName)
{
    QMetaObject::invokeMethod(instance(), "scriptTriggered",
        Qt::QueuedConnection, Q_ARG(QString, scriptName));
}

void HookBridge::notifyScriptStopped(const QString &scriptName)
{
    QMetaObject::invokeMethod(instance(), "scriptStopped",
        Qt::QueuedConnection, Q_ARG(QString, scriptName));
}

void HookBridge::notifyFeatureToggled(const QString &featureName, bool enabled)
{
    QMetaObject::invokeMethod(instance(), "featureToggled",
        Qt::QueuedConnection, Q_ARG(QString, featureName), Q_ARG(bool, enabled));
}

void HookBridge::notifyHotkeyCaptured(const QString &keyName)
{
    QMetaObject::invokeMethod(instance(), "hotkeyCaptured",
        Qt::QueuedConnection, Q_ARG(QString, keyName));
}

void HookBridge::notifyF10Pressed()
{
    QMetaObject::invokeMethod(instance(), "f10Pressed", Qt::QueuedConnection);
}

void HookBridge::notifyF11Pressed()
{
    QMetaObject::invokeMethod(instance(), "f11Pressed", Qt::QueuedConnection);
}

void HookBridge::notifyF12Pressed()
{
    QMetaObject::invokeMethod(instance(), "f12Pressed", Qt::QueuedConnection);
}
