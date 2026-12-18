#pragma once
#include <QSystemTrayIcon>
#include <QMenu>
#include <QIcon>

class TrayIcon : public QSystemTrayIcon
{
    Q_OBJECT
public:
    explicit TrayIcon(QObject *parent = nullptr);

    void setGlobalEnabled(bool enabled);
    void showTrayMessage(const QString &title, const QString &msg);

    QIcon getEnabledIcon() const { return m_iconEnabled; }
    QIcon getDisabledIcon() const { return m_iconDisabled; }

signals:
    void showRequested();
    void toggleRequested();
    void exitRequested();

private:
    QMenu *m_menu = nullptr;
    QAction *m_toggleAction = nullptr;
    QIcon m_iconEnabled;
    QIcon m_iconDisabled;
};
