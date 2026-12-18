#pragma once

#include <QWidget>
#include <QStackedWidget>

class HomePage;
class ConfigPage;
class AutomationPage;
class ScriptPage;
class AutoRunMapPage;
class SettingsPage;

class PageContainer : public QStackedWidget
{
    Q_OBJECT
public:
    explicit PageContainer(QWidget *parent = nullptr);

    void switchToPage(int pageId);

private:
    HomePage *m_homePage = nullptr;
    ConfigPage *m_configPage = nullptr;
    AutomationPage *m_automationPage = nullptr;
    ScriptPage *m_scriptPage = nullptr;
    AutoRunMapPage *m_autoRunMapPage = nullptr;  // 自动跑图
    SettingsPage *m_settingsPage = nullptr;
};
