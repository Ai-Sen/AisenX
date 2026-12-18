#pragma once

#include <QDialog>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QLineEdit>
#include <QTimer>
#include <QWheelEvent>
#include <QMouseEvent>
#include <vector>
#include <string>

struct ScriptAction;  // forward declaration from config.h

class CustomSpinBox;

// 支持拖拽排序并发出信号的 ListWidget
class DragDropListWidget : public QListWidget {
    Q_OBJECT
public:
    using QListWidget::QListWidget;
signals:
    void itemMoved(int from, int to);
protected:
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
private:
    int m_dragFromAction = -1;
    int m_dropTargetAction = -1;
    bool m_dragging = false;
    QPoint m_dragStartPos;
};

class ActionEditorWindow : public QDialog
{
    Q_OBJECT
public:
    explicit ActionEditorWindow(QWidget *parent = nullptr);

    void loadScript(const QString &scriptName,
                    std::vector<ScriptAction> *actions,
                    int *triggerMode, int *randRange, int *loopCount,
                    int *recordW, int *recordH,
                    int scriptIndex = -1);

    void refreshList();

signals:
    void actionsChanged();

private:
    void setupUi();
    void setupSettingsBar(QVBoxLayout *parentLayout);
    void setupActionList(QVBoxLayout *parentLayout);
    void setupAddButtons(QVBoxLayout *parentLayout);

    void addAction(const QString &type);
    void insertActionAt(int index, const QString &type);
    void removeAction(int index);
    void moveAction(int from, int to);
    void duplicateAction(int index);
    void showVariableManager();
    void openCodeEditor();
    void closeEvent(QCloseEvent *event) override;

    QWidget *createActionRow(int index);
    QWidget *createEditPanel(int index);
    QString getActionDescription(int index);
    QString getActionTypeLabel(const QString &type);
    QColor getCategoryColor(const QString &type);
    int getCategoryIndex(const QString &type);

    // Data (pointers to script config, not owned)
    std::vector<ScriptAction> *m_actions = nullptr;
    int *m_triggerMode = nullptr;
    int *m_randRange = nullptr;
    int *m_loopCount = nullptr;
    int *m_recordW = nullptr;
    int *m_recordH = nullptr;
    QString m_scriptName;

    // UI elements
    DragDropListWidget *m_actionList = nullptr;
    QComboBox *m_triggerCombo = nullptr;
    CustomSpinBox *m_randDelaySpin = nullptr;
    QLabel *m_loopCountLabel = nullptr;
    CustomSpinBox *m_loopCountSpin = nullptr;
    QComboBox *m_aspectRatioCombo = nullptr;  // deprecated, kept for compat
    CustomSpinBox *m_recordWSpin = nullptr;
    CustomSpinBox *m_recordHSpin = nullptr;
    QPushButton *m_recordBtn = nullptr;
    QTimer *m_recordMonitorTimer = nullptr;
    QPushButton *m_varManagerBtn = nullptr;
    class ScriptCodeEditor *m_codeEditor = nullptr;
    int m_editingIdx = -1;
    int m_scriptIndex = -1; // 脚本在 g_Config.scripts 中的索引

    // Action type definitions
    struct ActionTypeDef {
        QString type;
        QString label;
        int category; // 0=Input, 1=Variable, 2=Vision, 3=Flow, 4=Window, 5=Script
    };
    static QVector<ActionTypeDef> s_actionTypes;
    void initActionTypes();

    // Category info
    struct CategoryInfo {
        QString name;
        QColor color;
    };
    static QVector<CategoryInfo> s_categories;
};
