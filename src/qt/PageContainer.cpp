#include "PageContainer.h"
#include "pages/HomePage.h"
#include "pages/ConfigPage.h"
#include "pages/AutomationPage.h"
#include "pages/ScriptPage.h"
#include "pages/AutoRunMapPage.h"
#include "pages/SettingsPage.h"
#include <QVBoxLayout>
#include <QLabel>

PageContainer::PageContainer(QWidget *parent)
    : QStackedWidget(parent)
{
    m_homePage = new HomePage();
    m_configPage = new ConfigPage();
    m_automationPage = new AutomationPage();
    m_scriptPage = new ScriptPage();

    // 自动跑图页面
    m_autoRunMapPage = new AutoRunMapPage();

    m_settingsPage = new SettingsPage();

    addWidget(m_homePage);       // index 0
    addWidget(m_configPage);     // index 1
    addWidget(m_automationPage); // index 2
    addWidget(m_scriptPage);     // index 3
    addWidget(m_autoRunMapPage); // index 4
    addWidget(m_settingsPage);   // index 5

    setCurrentIndex(0);
}

void PageContainer::switchToPage(int pageId)
{
    // Map pageId to stack index
    switch (pageId) {
    case 0: setCurrentIndex(0); break; // Home
    case 1: setCurrentIndex(1); break; // Config
    case 2: setCurrentIndex(2); break; // Automation
    case 3: setCurrentIndex(3); break; // Script
    case 6: setCurrentIndex(4); break; // 自动跑图
    case 5: setCurrentIndex(5); break; // Settings
    default: setCurrentIndex(0); break;
    }
}
