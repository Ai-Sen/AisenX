#pragma once
#include <QObject>
#include <QString>

// Manages 6 dialog types matching the original ImGui dialog system
class DialogManager : public QObject
{
    Q_OBJECT
public:
    enum DialogType {
        NONE = 0,
        UPGRADE,
        SAVE_SUCCESS,
        SAVE_FAIL,
        HOTKEY_CONFLICT,
        CONFIRM_RESET,
        CONFIRM_UPDATE
    };

    explicit DialogManager(QObject *parent = nullptr);

    void showDialog(DialogType type, const QString &msg = QString());
    void closeDialog();

signals:
    void resetConfirmed();
    void updateConfirmed();
    void hotkeyConflictResolved(bool useNew); // true=继续使用, false=重置

private:
    DialogType m_currentType = NONE;
};
