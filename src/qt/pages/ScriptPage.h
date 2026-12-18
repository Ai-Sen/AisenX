#pragma once
#include <QWidget>
#include <vector>
#include <string>
#include <atomic>
#include <QSet>

class ActionEditorWindow;
class ScriptCodeEditor;
class ScriptCardWidget;
class QVBoxLayout;
struct ScriptAction;
struct ScriptConfig;

class ScriptPage : public QWidget {
    Q_OBJECT
public:
    explicit ScriptPage(QWidget *parent = nullptr);
    ~ScriptPage();

private:
    void setupUi();
    void refreshScriptList();
    void newScript();
    void importScript();
    void loadScripts();
    void openScriptFolder();
    void editScript(int index);
    void editScriptCode(int index);
    void deleteScript(int index);
    void exportScript(int index);
    void moveScriptUp(int index);
    void moveScriptDown(int index);

    ActionEditorWindow *m_editor = nullptr;
    ScriptCodeEditor *m_codeEditor = nullptr;
    QWidget *m_scrollContent = nullptr;
    QVBoxLayout *m_scrollLayout = nullptr;
    QVector<ScriptCardWidget*> m_cardWidgets;

    // 异步加载状态
    std::vector<ScriptConfig> m_loadedScripts;
    std::atomic<bool> m_scriptLoading{false};
    std::atomic<bool> m_scriptReady{false};

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
};
