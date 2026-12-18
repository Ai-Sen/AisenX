#include "ScriptCardWidget.h"
#include "HotkeyCaptureButton.h"
#include "CustomSpinBox.h"
#include "globals_qt.h"
#include "config.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPropertyAnimation>
#include <QPalette>
#include <QAbstractItemView>
#include <QApplication>
#include <QFileInfo>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <QAbstractItemView>
#include <QInputDialog>

ScriptCardWidget::ScriptCardWidget(int scriptIndex, ScriptConfig &script, QWidget *parent)
    : QFrame(parent), m_scriptIndex(scriptIndex), m_script(script)
{
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "ScriptCardWidget { background: #FFFFFF; border: 1px solid #E8E8ED; border-radius: 8px; }"
    );

    setupUi();
    updateState();
}

void ScriptCardWidget::setupUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 12, 16, 12);
    mainLayout->setSpacing(8);

    // --- Header row: status dot + title + toggle ---
    auto *headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(8);
    headerLayout->setContentsMargins(0, 0, 0, 0);

    // Status dot
    m_statusDot = new QLabel();
    m_statusDot->setFixedSize(12, 12);
    m_statusDot->setStyleSheet("background: #B43232; border-radius: 6px;");
    headerLayout->addWidget(m_statusDot, 0, Qt::AlignVCenter);

    // Title
    m_titleLabel = new QLabel();
    m_titleLabel->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent;");
    m_titleLabel->setMaximumWidth(300);
    m_titleLabel->setWordWrap(false);
    m_titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    headerLayout->addWidget(m_titleLabel);

    headerLayout->addStretch();

    // Toggle button (enable/disable)
    m_toggleBtn = new QPushButton();
    m_toggleBtn->setFixedSize(60, 24);
    m_toggleBtn->setCursor(Qt::PointingHandCursor);
    m_toggleBtn->setStyleSheet(
        "QPushButton { background: #29B366; color: white; border: none; border-radius: 5px; "
        "font-size: 13px; font-weight: 600; }"
        "QPushButton:hover { background: #2BB86A; }"
    );
    connect(m_toggleBtn, &QPushButton::clicked, this, [this]() {
        m_script.active = !m_script.active;
        updateState();
        emit configChanged();
    });
    headerLayout->addWidget(m_toggleBtn);

    mainLayout->addLayout(headerLayout);

    // --- Description row: trigger mode + hotkey info ---
    m_descLabel = new QLabel();
    m_descLabel->setStyleSheet("font-size: 13px; color: #666673; background: transparent;");
    mainLayout->addWidget(m_descLabel);

    // --- Action buttons row ---
    auto *actionLayout = new QHBoxLayout();
    actionLayout->setSpacing(6);
    actionLayout->setContentsMargins(0, 0, 0, 0);

    // Hotkey label + button
    auto *hotkeyLabel = new QLabel(QString::fromUtf8("热键:"));
    hotkeyLabel->setStyleSheet("font-size: 13px; color: #666673; background: transparent;");
    actionLayout->addWidget(hotkeyLabel);

    m_hotkeyBtn = new HotkeyCaptureButton();
    m_hotkeyBtn->setTargetHotkey(&m_script.hotkey);
    connect(m_hotkeyBtn, &HotkeyCaptureButton::hotkeyCaptured, this, [this](const QString &) {
        updateState();
        emit configChanged();
    });
    actionLayout->addWidget(m_hotkeyBtn);

    // Resolution mode + Window selection
    auto *coordLabel = new QLabel(QString::fromUtf8("适配:"));
    coordLabel->setStyleSheet("font-size: 13px; color: #666673; background: transparent;");
    actionLayout->addWidget(coordLabel);

    m_coordModeCombo = new QComboBox();
    m_coordModeCombo->addItems({
        QString::fromUtf8("全屏"), QString::fromUtf8("窗口化")
    });
    m_coordModeCombo->setFixedWidth(100);
    m_coordModeCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    QPalette pal = m_coordModeCombo->palette();
    pal.setColor(QPalette::Base, QColor("#FFFFFF"));
    pal.setColor(QPalette::Text, QColor("#212126"));
    pal.setColor(QPalette::Highlight, QColor(77, 115, 242, 51));
    pal.setColor(QPalette::HighlightedText, QColor("#212126"));
    m_coordModeCombo->setPalette(pal);
    QAbstractItemView *view = m_coordModeCombo->view();
    view->setAutoFillBackground(false);
    view->setPalette(pal);
    view->setStyleSheet(
        "QAbstractItemView { background: #FFFFFF; border: 2px solid #C0C0C8; border-radius: 4px; }"
        "QAbstractItemView::item { padding: 5px 8px; min-height: 26px; background: #FFFFFF; color: #212126; }"
        "QAbstractItemView::item:selected { background: rgba(77, 115, 242, 0.20); color: #212126; }"
        "QAbstractItemView::item:hover { background: rgba(77, 115, 242, 0.15); color: #212126; }"
    );
    connect(m_coordModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        m_script.coordMode = idx;
        m_coordProcessCombo->setVisible(idx == 1);
        if (idx == 1) refreshProcessList();
        emit configChanged();
    });
    actionLayout->addWidget(m_coordModeCombo);

    m_coordProcessCombo = new QComboBox();
    m_coordProcessCombo->setFixedWidth(350);
    m_coordProcessCombo->setEditable(false);
    m_coordProcessCombo->setPlaceholderText(QString::fromUtf8("选择窗口..."));
    m_coordProcessCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    QPalette procPal = m_coordProcessCombo->palette();
    procPal.setColor(QPalette::Base, QColor("#FFFFFF"));
    procPal.setColor(QPalette::Text, QColor("#212126"));
    procPal.setColor(QPalette::Highlight, QColor(77, 115, 242, 51));
    procPal.setColor(QPalette::HighlightedText, QColor("#212126"));
    m_coordProcessCombo->setPalette(procPal);
    QAbstractItemView *procView = m_coordProcessCombo->view();
    procView->setAutoFillBackground(false);
    procView->setPalette(procPal);
    procView->setStyleSheet(
        "QAbstractItemView { background: #FFFFFF; border: 2px solid #C0C0C8; border-radius: 4px; }"
        "QAbstractItemView::item { padding: 5px 8px; min-height: 26px; background: #FFFFFF; color: #212126; }"
        "QAbstractItemView::item:selected { background: rgba(77, 115, 242, 0.20); color: #212126; }"
        "QAbstractItemView::item:hover { background: rgba(77, 115, 242, 0.15); color: #212126; }"
    );
    m_coordProcessCombo->setVisible(false); // Initially hidden
    connect(m_coordProcessCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx >= 0) {
            QString procName = m_coordProcessCombo->itemData(idx).toString();
            m_script.coordProcess = procName.toStdString();
            emit configChanged();
        }
    });
    actionLayout->addWidget(m_coordProcessCombo);

    actionLayout->addStretch();

    // Action buttons
    m_editBtn = new QPushButton(QString::fromUtf8("编辑"));
    m_editBtn->setFixedSize(50, 24);
    m_editBtn->setCursor(Qt::PointingHandCursor);
    m_editBtn->setStyleSheet(
        "QPushButton { background: #4D73F2; color: white; border: none; border-radius: 4px; "
        "font-size: 12px; font-weight: 600; }"
        "QPushButton:hover { background: #5A80FF; }"
    );
    connect(m_editBtn, &QPushButton::clicked, this, [this]() {
        emit editRequested(m_scriptIndex);
    });
    actionLayout->addWidget(m_editBtn);

    m_deleteBtn = new QPushButton(QString::fromUtf8("删除"));
    m_deleteBtn->setFixedSize(50, 24);
    m_deleteBtn->setCursor(Qt::PointingHandCursor);
    m_deleteBtn->setStyleSheet(
        "QPushButton { background: #E64040; color: white; border: none; border-radius: 4px; "
        "font-size: 12px; font-weight: 600; }"
        "QPushButton:hover { background: #FF5050; }"
    );
    connect(m_deleteBtn, &QPushButton::clicked, this, [this]() {
        emit deleteRequested(m_scriptIndex);
    });
    actionLayout->addWidget(m_deleteBtn);

    m_moveUpBtn = new QPushButton(QString::fromUtf8("上移"));
    m_moveUpBtn->setFixedSize(50, 24);
    m_moveUpBtn->setCursor(Qt::PointingHandCursor);
    m_moveUpBtn->setStyleSheet(
        "QPushButton { background: #E8E8ED; color: #212126; border: none; border-radius: 4px; "
        "font-size: 12px; }"
        "QPushButton:hover { background: #D0D0D8; }"
    );
    connect(m_moveUpBtn, &QPushButton::clicked, this, [this]() {
        emit moveUpRequested(m_scriptIndex);
    });
    actionLayout->addWidget(m_moveUpBtn);

    m_moveDownBtn = new QPushButton(QString::fromUtf8("下移"));
    m_moveDownBtn->setFixedSize(50, 24);
    m_moveDownBtn->setCursor(Qt::PointingHandCursor);
    m_moveDownBtn->setStyleSheet(
        "QPushButton { background: #E8E8ED; color: #212126; border: none; border-radius: 4px; "
        "font-size: 12px; }"
        "QPushButton:hover { background: #D0D0D8; }"
    );
    connect(m_moveDownBtn, &QPushButton::clicked, this, [this]() {
        emit moveDownRequested(m_scriptIndex);
    });
    actionLayout->addWidget(m_moveDownBtn);

    // Expand button
    m_expandBtn = new QPushButton(QString::fromUtf8("展开 ▼"));
    m_expandBtn->setStyleSheet(
        "QPushButton { background: transparent; color: #4D73F2; border: none; font-size: 13px; "
        "padding: 2px 4px; }"
        "QPushButton:hover { color: #7394FF; }"
    );
    connect(m_expandBtn, &QPushButton::clicked, this, [this]() {
        m_expanded = !m_expanded;
        m_expandableArea->setVisible(m_expanded);
        m_expandBtn->setText(m_expanded ? QString::fromUtf8("收起 ▲") : QString::fromUtf8("展开 ▼"));
    });
    actionLayout->addWidget(m_expandBtn);

    mainLayout->addLayout(actionLayout);

    // --- Expandable area ---
    m_expandableArea = new QWidget();
    m_expandableArea->setStyleSheet("background: transparent; border: none;");
    m_expandableArea->setVisible(false);

    auto *expandLayout = new QVBoxLayout(m_expandableArea);
    expandLayout->setContentsMargins(20, 4, 0, 0);
    expandLayout->setSpacing(8);

    // Row 0: Name edit
    auto *nameRow = new QHBoxLayout();
    nameRow->setSpacing(12);

    auto *nameLabel = new QLabel(QString::fromUtf8("名称:"));
    nameLabel->setStyleSheet("font-size: 13px; color: #666673; background: transparent;");
    nameRow->addWidget(nameLabel);

    m_nameEdit = new QLineEdit();
    m_nameEdit->setFixedWidth(200);
    m_nameEdit->setPlaceholderText(QString::fromUtf8("脚本名称"));
    m_nameEdit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 5px 8px; font-size: 13px; color: #212126; }"
    );
    connect(m_nameEdit, &QLineEdit::editingFinished, this, [this]() {
        QString newName = m_nameEdit->text().trimmed();
        if (!newName.isEmpty()) {
            m_script.displayName = newName.toStdString();
            m_titleLabel->setText(newName);
            emit configChanged();
        }
    });
    nameRow->addWidget(m_nameEdit);
    nameRow->addStretch();
    expandLayout->addLayout(nameRow);

    // Row 0.5: Group dropdown
    auto *groupRow = new QHBoxLayout();
    groupRow->setSpacing(12);
    auto *groupLabel = new QLabel(QString::fromUtf8("分组:"));
    groupLabel->setStyleSheet("font-size: 13px; color: #666673; background: transparent;");
    groupRow->addWidget(groupLabel);

    m_groupCombo = new QComboBox();
    m_groupCombo->setFixedWidth(160);
    m_groupCombo->setStyleSheet("QComboBox { font-size: 16px; padding: 4px 8px; border-radius: 5px; background: #F0F0F5; border: 2px solid #C0C0C8; }");
    QPalette grpPal = m_groupCombo->palette();
    grpPal.setColor(QPalette::Base, QColor("#FFFFFF"));
    grpPal.setColor(QPalette::Text, QColor("#212126"));
    grpPal.setColor(QPalette::Highlight, QColor(77, 115, 242, 51));
    grpPal.setColor(QPalette::HighlightedText, QColor("#212126"));
    m_groupCombo->setPalette(grpPal);
    QAbstractItemView *grpView = m_groupCombo->view();
    grpView->setAutoFillBackground(false);
    grpView->setPalette(grpPal);
    grpView->setStyleSheet(
        "QAbstractItemView { background: #FFFFFF; border: 2px solid #C0C0C8; border-radius: 4px; }"
        "QAbstractItemView::item { padding: 5px 8px; min-height: 26px; background: #FFFFFF; color: #212126; }"
        "QAbstractItemView::item:selected { background: rgba(77, 115, 242, 0.20); color: #212126; }"
        "QAbstractItemView::item:hover { background: rgba(77, 115, 242, 0.15); color: #212126; }"
    );
    // 填充现有分组
    auto refreshGroupCombo = [this]() {
        m_groupCombo->blockSignals(true);
        m_groupCombo->clear();
        m_groupCombo->addItem(QString::fromUtf8("未分组"));
        for (const auto &g : g_Config.groupOrder) {
            QString groupName = QString::fromStdString(g);
            if (groupName != QString::fromUtf8("未分组")) {
                m_groupCombo->addItem(groupName);
            }
        }
        m_groupCombo->addItem(QString::fromUtf8("新建分组..."));
        // 设置当前分组
        QString currentGroup = m_script.group.empty() ? QString::fromUtf8("未分组") : QString::fromStdString(m_script.group);
        int idx = m_groupCombo->findText(currentGroup);
        if (idx >= 0) m_groupCombo->setCurrentIndex(idx);
        m_groupCombo->blockSignals(false);
    };
    refreshGroupCombo();

    connect(m_groupCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, refreshGroupCombo](int idx) {
        if (idx < 0) return;
        QString selected = m_groupCombo->itemText(idx);
        if (selected == QString::fromUtf8("新建分组...")) {
            // 自定义对话框
            QDialog dialog(this);
            dialog.setWindowTitle(QString::fromUtf8("新建分组"));
            dialog.setStyleSheet("QDialog { background: white; }");

            auto *layout = new QVBoxLayout(&dialog);
            layout->setSpacing(12);
            layout->setContentsMargins(20, 20, 20, 20);

            auto *label = new QLabel(QString::fromUtf8("请输入分组名称:"));
            label->setStyleSheet("font-size: 14px; color: #212126;");
            layout->addWidget(label);

            auto *edit = new QLineEdit();
            edit->setStyleSheet("QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
                "padding: 6px 10px; font-size: 14px; color: #212126; }"
                "QLineEdit:focus { border-color: #4D73F2; }");
            layout->addWidget(edit);

            auto *btnLayout = new QHBoxLayout();
            btnLayout->setSpacing(12);
            btnLayout->addStretch();

            auto *cancelBtn = new QPushButton(QString::fromUtf8("取消"));
            cancelBtn->setStyleSheet("QPushButton { background: #F0F0F5; color: #212126; border: none; "
                "border-radius: 5px; padding: 8px 20px; font-size: 14px; }"
                "QPushButton:hover { background: #E0E0E8; }");
            connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
            btnLayout->addWidget(cancelBtn);

            auto *okBtn = new QPushButton(QString::fromUtf8("确认"));
            okBtn->setStyleSheet("QPushButton { background: #4D73F2; color: white; border: none; "
                "border-radius: 5px; padding: 8px 20px; font-size: 14px; font-weight: 600; }"
                "QPushButton:hover { background: #5A80FF; }");
            connect(okBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
            btnLayout->addWidget(okBtn);

            layout->addLayout(btnLayout);

            if (dialog.exec() == QDialog::Accepted) {
                QString newGroup = edit->text().trimmed();
                if (!newGroup.isEmpty()) {
                    // 添加新分组到 groupOrder
                    bool exists = false;
                    for (const auto &g : g_Config.groupOrder) {
                        if (QString::fromStdString(g) == newGroup) { exists = true; break; }
                    }
                    if (!exists) {
                        g_Config.groupOrder.push_back(newGroup.toStdString());
                    }
                    m_script.group = newGroup.toStdString();
                    emit configChanged();
                }
            }
            refreshGroupCombo();
        } else {
            if (selected == QString::fromUtf8("未分组")) {
                m_script.group = "";
            } else {
                m_script.group = selected.toStdString();
            }
            emit configChanged();
        }
    });
    groupRow->addWidget(m_groupCombo);
    groupRow->addStretch();
    expandLayout->addLayout(groupRow);

    mainLayout->addWidget(m_expandableArea);
}

void ScriptCardWidget::updateState()
{
    // Title
    QString displayName = m_script.displayName.empty()
        ? QString::fromStdString(m_script.filename)
        : QString::fromStdString(m_script.displayName);
    m_titleLabel->setText(displayName);

    // Description - show trigger mode and hotkey info
    const char* triggerNames[] = {"切换", "按住", "单次", "循环次数"};
    int triggerIdx = static_cast<int>(m_script.triggerMode);
    if (triggerIdx < 0 || triggerIdx > 3) triggerIdx = 0;
    QString desc = QString::fromUtf8("触发方式: %1").arg(QString::fromUtf8(triggerNames[triggerIdx]));

    // 显示热键
    if (m_script.hotkey.type != Hotkey::None && !m_script.hotkey.name.empty()) {
        QString hotkeyName = QString::fromStdString(m_script.hotkey.name);
        // 添加修饰键
        if (!m_script.hotkey.modifiers.empty()) {
            for (const auto &mod : m_script.hotkey.modifiers) {
                hotkeyName = QString::fromStdString(mod) + "+" + hotkeyName;
            }
        }
        desc += QString::fromUtf8("  热键: [%1]").arg(HotkeyCaptureButton::getDisplayName(hotkeyName));
    }

    if (m_script.loopCount > 0) desc += QString::fromUtf8("  循环: %1").arg(m_script.loopCount);
    m_descLabel->setText(desc);

    // Status indicator logic:
    // - Running = green
    // - Enabled but not running = blue
    // - Disabled = gray
    bool isRunning = false;
    auto it = g_ScriptIsRunning.find(m_script.filename);
    if (it != g_ScriptIsRunning.end()) isRunning = it->second.load();

    if (!m_script.active) {
        m_statusDot->setStyleSheet("background: #A0A0B0; border-radius: 6px;"); // Gray
    } else if (isRunning) {
        m_statusDot->setStyleSheet("background: #2ECC40; border-radius: 6px;"); // Green
    } else {
        m_statusDot->setStyleSheet("background: #4D73F2; border-radius: 6px;"); // Blue
    }

    // Toggle button
    m_toggleBtn->setText(m_script.active ? QString::fromUtf8("已启用") : QString::fromUtf8("已禁用"));
    m_toggleBtn->setStyleSheet(m_script.active
        ? "QPushButton { background: #29B366; color: white; border: none; border-radius: 5px; "
          "font-size: 13px; font-weight: 600; }"
          "QPushButton:hover { background: #2BB86A; }"
        : "QPushButton { background: #E64040; color: white; border: none; border-radius: 5px; "
          "font-size: 13px; font-weight: 600; }"
          "QPushButton:hover { background: #FF5050; }"
    );

    // Hotkey display
    if (!m_script.hotkey.name.empty()) {
        m_hotkeyBtn->setHotkeyName(QString::fromStdString(m_script.hotkey.name));
    }

    // Name edit (only update when not focused, to avoid overwriting user input)
    if (m_nameEdit && !m_nameEdit->hasFocus()) m_nameEdit->setText(displayName);

    // Coord mode
    m_coordModeCombo->setCurrentIndex(m_script.coordMode);
    m_coordProcessCombo->setVisible(m_script.coordMode == 1);
    if (m_script.coordMode == 1 && m_script.coordProcess.empty()) {
        refreshProcessList();
    }
}

void ScriptCardWidget::refreshProcessList()
{
    if (!m_coordProcessCombo) return;
    m_coordProcessCombo->blockSignals(true);
    m_coordProcessCombo->clear();

    // 枚举所有可见窗口
    struct ProcEntry { QString display; QString procName; };
    static QVector<ProcEntry> s_cachedEntries;
    static DWORD s_lastRefresh = 0;
    DWORD now = GetTickCount();

    if (now - s_lastRefresh > 5000 || s_cachedEntries.isEmpty()) {
        s_cachedEntries.clear();
        HWND hwnd = GetTopWindow(NULL);
        while (hwnd) {
            if (IsWindowVisible(hwnd)) {
                char title[256] = {0};
                GetWindowTextA(hwnd, title, sizeof(title));
                if (strlen(title) > 0) {
                    DWORD pid = 0;
                    GetWindowThreadProcessId(hwnd, &pid);
                    HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
                    if (hProc) {
                        char procName[MAX_PATH] = {0};
                        DWORD size = MAX_PATH;
                        if (QueryFullProcessImageNameA(hProc, 0, procName, &size)) {
                            QString procBaseName = QFileInfo(QString::fromLocal8Bit(procName)).fileName();
                            QRect rc;
                            RECT wrc;
                            GetWindowRect(hwnd, &wrc);
                            rc = QRect(wrc.left, wrc.top, wrc.right - wrc.left, wrc.bottom - wrc.top);
                            QString display = QString("%1 (%2) [%3x%4]")
                                .arg(QString::fromLocal8Bit(title))
                                .arg(procBaseName)
                                .arg(rc.width()).arg(rc.height());
                            s_cachedEntries.append({display, procBaseName});
                        }
                        CloseHandle(hProc);
                    }
                }
            }
            hwnd = GetNextWindow(hwnd, GW_HWNDNEXT);
        }
        s_lastRefresh = now;
    }

    for (const auto& e : s_cachedEntries) {
        m_coordProcessCombo->addItem(e.display, e.procName);
    }

    // 选中当前进程
    if (!m_script.coordProcess.empty()) {
        QString currentProc = QString::fromStdString(m_script.coordProcess);
        int idx = m_coordProcessCombo->findData(currentProc);
        if (idx >= 0) {
            m_coordProcessCombo->setCurrentIndex(idx);
        } else {
            m_coordProcessCombo->insertItem(0, currentProc + " (未运行)", currentProc);
            m_coordProcessCombo->setCurrentIndex(0);
        }
    }
    m_coordProcessCombo->blockSignals(false);
}
