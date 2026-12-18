#pragma once

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QLineEdit>

class HotkeyCaptureButton;
class CustomSpinBox;
struct ScriptConfig;

// Script card widget (replaces ImGui script card in RenderScriptPage)
class ScriptCardWidget : public QFrame
{
    Q_OBJECT

public:
    explicit ScriptCardWidget(int scriptIndex, ScriptConfig &script, QWidget *parent = nullptr);

    int scriptIndex() const { return m_scriptIndex; }
    void updateState();  // Sync UI with script config

signals:
    void editRequested(int scriptIndex);
    void editCodeRequested(int scriptIndex);
    void deleteRequested(int scriptIndex);
    void exportRequested(int scriptIndex);
    void moveUpRequested(int scriptIndex);
    void moveDownRequested(int scriptIndex);
    void configChanged();

private:
    void setupUi();
    void refreshProcessList();

    int m_scriptIndex;
    ScriptConfig &m_script;

    // UI elements
    QLabel *m_statusDot = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_descLabel = nullptr;
    QPushButton *m_toggleBtn = nullptr;
    QPushButton *m_expandBtn = nullptr;

    // Expandable area
    QWidget *m_expandableArea = nullptr;
    bool m_expanded = false;

    // Settings in expandable area
    QLineEdit *m_nameEdit = nullptr;
    QComboBox *m_groupCombo = nullptr; // 分组下拉
    HotkeyCaptureButton *m_hotkeyBtn = nullptr;
    QComboBox *m_coordModeCombo = nullptr; // 分辨率适配
    QComboBox *m_coordProcessCombo = nullptr; // 窗口选择

    // Action buttons
    QPushButton *m_editBtn = nullptr;
    QPushButton *m_exportBtn = nullptr;
    QPushButton *m_deleteBtn = nullptr;
    QPushButton *m_moveUpBtn = nullptr;
    QPushButton *m_moveDownBtn = nullptr;
};
