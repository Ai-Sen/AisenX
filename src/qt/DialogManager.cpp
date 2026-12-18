#include "DialogManager.h"
#include "UpdateDialog.h"
#include "globals_qt.h"
#include <QMessageBox>
#include <QPushButton>
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QProgressBar>
#include <QTimer>
#include <QIcon>
#include <QFile>
#include <QDir>
#include <QCoreApplication>
#include <string>

DialogManager::DialogManager(QObject *parent)
    : QObject(parent)
{
}

void DialogManager::showDialog(DialogType type, const QString &msg)
{
    m_currentType = type;

    switch (type) {
    case UPGRADE: {
        QMessageBox box(QMessageBox::Warning,
            QString::fromUtf8("未启用"),
            QString::fromUtf8("需要升级到高级版才能使用此功能。"),
            QMessageBox::Ok);
        box.exec();
        break;
    }
    case SAVE_SUCCESS: {
        QMessageBox box(QMessageBox::Information,
            QString::fromUtf8("保存成功"),
            QString::fromUtf8("配置已保存并热重载。"),
            QMessageBox::Ok);
        box.exec();
        break;
    }
    case SAVE_FAIL: {
        QMessageBox box(QMessageBox::Critical,
            QString::fromUtf8("保存失败"),
            msg.isEmpty() ? QString::fromUtf8("配置保存失败。") : msg,
            QMessageBox::Ok);
        box.exec();
        break;
    }
    case HOTKEY_CONFLICT: {
        QMessageBox box(QMessageBox::Warning,
            QString::fromUtf8("快捷键冲突"),
            QString::fromUtf8("此快捷键已被占用：%1").arg(msg),
            QMessageBox::Yes | QMessageBox::No);
        box.button(QMessageBox::Yes)->setText(QString::fromUtf8("继续使用"));
        box.button(QMessageBox::No)->setText(QString::fromUtf8("重置"));
        bool useNew = (box.exec() == QMessageBox::Yes);
        emit hotkeyConflictResolved(useNew);
        break;
    }
    case CONFIRM_RESET: {
        QMessageBox box(QMessageBox::Warning,
            QString::fromUtf8("确认重置"),
            QString::fromUtf8("确定要恢复默认配置吗？所有自定义修改将丢失。"),
            QMessageBox::Yes | QMessageBox::No);
        box.button(QMessageBox::Yes)->setText(QString::fromUtf8("确定"));
        box.button(QMessageBox::No)->setText(QString::fromUtf8("取消"));
        if (box.exec() == QMessageBox::Yes) {
            emit resetConfirmed();
        }
        break;
    }
    case CONFIRM_UPDATE: {
        UpdateDialog dlg;
        connect(&dlg, &UpdateDialog::updateConfirmed, this, &DialogManager::updateConfirmed);
        dlg.exec();
        break;
    }
    default:
        break;
    }

    m_currentType = NONE;
}

void DialogManager::closeDialog()
{
    m_currentType = NONE;
}
