#include "HotkeyCaptureButton.h"
#include "globals_qt.h"

#include <QMouseEvent>
#include <QKeyEvent>
#include <QMessageBox>

HotkeyCaptureButton::HotkeyCaptureButton(QWidget *parent)
    : QPushButton(parent)
{
    setFixedWidth(120);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    updateStyle();
    setText(QString::fromUtf8("未设置"));

    m_pollTimer = new QTimer(this);
    connect(m_pollTimer, &QTimer::timeout, this, &HotkeyCaptureButton::onHookCaptureComplete);
}

void HotkeyCaptureButton::setHotkeyName(const QString &name)
{
    m_hotkeyName = name;
    if (!m_capturing) {
        setText(name.isEmpty() ? QString::fromUtf8("未设置") : getDisplayName(name));
    }
}

void HotkeyCaptureButton::setTargetHotkey(Hotkey *target)
{
    m_targetHotkey = target;
}

void HotkeyCaptureButton::startCapture()
{
    m_capturing = true;
    setText(QString::fromUtf8("按下任意键..."));
    setStyleSheet(
        "QPushButton { background: rgba(77,115,242,0.15); color: #4D73F2; "
        "border: 1px solid #4D73F2; border-radius: 5px; padding: 8px 12px; font-size: 16px; }"
    );

    // Save current global state and disable global switch
    m_wasGlobalEnabled = g_GlobalEnabledAtomic.load();
    g_GlobalEnabledAtomic.store(false);

    // Signal hooks to stop triggering hotkeys
    g_HotkeyCapturing.store(true);
    grabKeyboard();
    setFocus(Qt::OtherFocusReason);
}

void HotkeyCaptureButton::cancelCapture()
{
    m_capturing = false;
    g_HotkeyCapturing.store(false);
    releaseKeyboard();

    // Restore global switch state
    g_GlobalEnabledAtomic.store(m_wasGlobalEnabled);

    setText(m_hotkeyName.isEmpty() ? QString::fromUtf8("未设置") : getDisplayName(m_hotkeyName));
    updateStyle();
    emit hotkeyCaptured(m_hotkeyName);
}

void HotkeyCaptureButton::keyPressEvent(QKeyEvent *event)
{
    if (!m_capturing) {
        QPushButton::keyPressEvent(event);
        return;
    }

    int key = event->key();
    Qt::KeyboardModifiers mods = event->modifiers();

    // ESC cancels capture - reset hotkey to empty
    if (key == Qt::Key_Escape) {
        m_hotkeyName.clear();
        if (m_targetHotkey) {
            m_targetHotkey->name.clear();
            m_targetHotkey->modifiers.clear();
            m_targetHotkey->type = Hotkey::None;
        }
        setText(QString::fromUtf8("未设置"));
        m_capturing = false;
        g_HotkeyCapturing.store(false);
        releaseKeyboard();
        updateStyle();
        emit hotkeyCaptured(QString());
        return;
    }

    // Ignore modifier-only presses
    if (key == Qt::Key_Control || key == Qt::Key_Shift ||
        key == Qt::Key_Alt || key == Qt::Key_Meta) {
        return;
    }

    // Build key name - match ImGui version's key mapping
    QString name;

    // Check if numpad key (KeypadModifier flag)
    bool isNumpad = mods.testFlag(Qt::KeypadModifier);

    switch (key) {
    // Function keys
    case Qt::Key_F1:  name = "F1"; break;
    case Qt::Key_F2:  name = "F2"; break;
    case Qt::Key_F3:  name = "F3"; break;
    case Qt::Key_F4:  name = "F4"; break;
    case Qt::Key_F5:  name = "F5"; break;
    case Qt::Key_F6:  name = "F6"; break;
    case Qt::Key_F7:  name = "F7"; break;
    case Qt::Key_F8:  name = "F8"; break;
    case Qt::Key_F9:  name = "F9"; break;
    case Qt::Key_F10: name = "F10"; break;
    case Qt::Key_F11: name = "F11"; break;
    case Qt::Key_F12: name = "F12"; break;
    // Navigation
    case Qt::Key_Tab:      name = "Tab"; break;
    case Qt::Key_Space:    name = "Space"; break;
    case Qt::Key_Return:
    case Qt::Key_Enter:    name = isNumpad ? "NumEnter" : "Enter"; break;
    case Qt::Key_Backspace: name = "Backspace"; break;
    case Qt::Key_Delete:   name = "Delete"; break;
    case Qt::Key_Insert:   name = "Insert"; break;
    case Qt::Key_Home:     name = "Home"; break;
    case Qt::Key_End:      name = "End"; break;
    case Qt::Key_PageUp:   name = "PgUp"; break;
    case Qt::Key_PageDown: name = "PgDn"; break;
    case Qt::Key_Up:       name = "Up"; break;
    case Qt::Key_Down:     name = "Down"; break;
    case Qt::Key_Left:     name = "Left"; break;
    case Qt::Key_Right:    name = "Right"; break;
    // Lock keys
    case Qt::Key_CapsLock: name = "CapsLock"; break;
    case Qt::Key_NumLock:  name = "NumLock"; break;
    case Qt::Key_ScrollLock:  name = "ScrollLock"; break;
    case Qt::Key_Pause:       name = "Pause"; break;
    case Qt::Key_Print:       name = "PrintScreen"; break;
    // Windows keys
    case Qt::Key_Meta: name = "LWin"; break;
    // Numpad / Digit keys (use KeypadModifier to distinguish)
    case Qt::Key_0: name = isNumpad ? "Num0" : "0"; break;
    case Qt::Key_1: name = isNumpad ? "Num1" : "1"; break;
    case Qt::Key_2: name = isNumpad ? "Num2" : "2"; break;
    case Qt::Key_3: name = isNumpad ? "Num3" : "3"; break;
    case Qt::Key_4: name = isNumpad ? "Num4" : "4"; break;
    case Qt::Key_5: name = isNumpad ? "Num5" : "5"; break;
    case Qt::Key_6: name = isNumpad ? "Num6" : "6"; break;
    case Qt::Key_7: name = isNumpad ? "Num7" : "7"; break;
    case Qt::Key_8: name = isNumpad ? "Num8" : "8"; break;
    case Qt::Key_9: name = isNumpad ? "Num9" : "9"; break;
    case Qt::Key_Asterisk:  name = isNumpad ? "Num*" : "*"; break;
    case Qt::Key_Plus:      name = isNumpad ? "Num+" : "+"; break;
    case Qt::Key_Minus:     name = isNumpad ? "Num-" : "-"; break;
    case Qt::Key_Period:    name = isNumpad ? "Num." : "."; break;
    case Qt::Key_Slash:     name = isNumpad ? "Num/" : "/"; break;
    // OEM keys
    case Qt::Key_QuoteLeft:   name = "`"; break;
    case Qt::Key_Equal:       name = "="; break;
    case Qt::Key_BracketLeft:  name = "["; break;
    case Qt::Key_BracketRight: name = "]"; break;
    case Qt::Key_Backslash:    name = "\\"; break;
    case Qt::Key_Semicolon:    name = ";"; break;
    case Qt::Key_Apostrophe:   name = "'"; break;
    case Qt::Key_Comma:        name = ","; break;
    default:
        if (key >= Qt::Key_A && key <= Qt::Key_Z) {
            name = QChar('A' + key - Qt::Key_A);
        }
        break;
    }

    if (!name.isEmpty()) {
        QString fullKey;
        if (mods.testFlag(Qt::ControlModifier)) fullKey += "Ctrl+";
        if (mods.testFlag(Qt::AltModifier)) fullKey += "Alt+";
        if (mods.testFlag(Qt::ShiftModifier)) fullKey += "Shift+";
        fullKey += name;
        finishCapture(fullKey);
    }
}

void HotkeyCaptureButton::mousePressEvent(QMouseEvent *event)
{
    if (m_capturing) {
        QString name;
        switch (event->button()) {
        case Qt::LeftButton: name = "LButton"; break;
        case Qt::RightButton: name = "RButton"; break;
        case Qt::MiddleButton: name = "MButton"; break;
        case Qt::ExtraButton1: name = "XButton1"; break;
        case Qt::ExtraButton2: name = "XButton2"; break;
        default: break;
        }
        if (!name.isEmpty()) finishCapture(name);
        return;
    }
    startCapture();
}

void HotkeyCaptureButton::focusOutEvent(QFocusEvent *event)
{
    if (m_capturing) cancelCapture();
    QPushButton::focusOutEvent(event);
}

void HotkeyCaptureButton::onHookCaptureComplete()
{
    // Unused - we use Qt keyboard events directly now
}

void HotkeyCaptureButton::finishCapture(const QString &keyName)
{
    // Parse the hotkey to check for conflicts
    Hotkey newHk;
    std::string keyStr = keyName.toStdString();
    size_t plusPos = keyStr.rfind('+');
    newHk.name = keyStr;
    if (plusPos != std::string::npos) {
        std::string modPart = keyStr.substr(0, plusPos);
        size_t start = 0;
        while (start < modPart.size()) {
            size_t next = modPart.find('+', start);
            std::string mod = (next == std::string::npos) ? modPart.substr(start) : modPart.substr(start, next - start);
            if (!mod.empty()) newHk.modifiers.push_back(mod);
            if (next == std::string::npos) break;
            start = next + 1;
        }
        newHk.name = keyStr.substr(plusPos + 1);
    }
    // Set type based on main key
    if (newHk.name == "LButton" || newHk.name == "RButton" || newHk.name == "MButton" ||
        newHk.name == "XButton1" || newHk.name == "XButton2") {
        newHk.type = Hotkey::Mouse;
    } else {
        newHk.type = Hotkey::Keyboard;
    }

    // Check for conflicts (exclude current hotkey to avoid self-conflict)
    std::string conflict = GetHotkeyConflictName(newHk, m_targetHotkey);
    if (!conflict.empty()) {
        // Release keyboard and reset state BEFORE showing dialog to avoid re-entrant crash
        m_capturing = false;
        g_HotkeyCapturing.store(false);
        releaseKeyboard();

        // Show conflict dialog
        QMessageBox box(QMessageBox::Warning,
            QString::fromUtf8("热键冲突"),
            QString::fromUtf8("热键 \"%1\" 已被 \"%2\" 使用。\n是否继续使用？").arg(keyName, QString::fromStdString(conflict)),
            QMessageBox::Yes | QMessageBox::No,
            this);
        box.setStyleSheet("QMessageBox { background: white; } QLabel { background: transparent; }");
        box.button(QMessageBox::Yes)->setText(QString::fromUtf8("继续使用"));
        box.button(QMessageBox::No)->setText(QString::fromUtf8("取消"));
        int ret = box.exec();

        if (ret != QMessageBox::Yes) {
            // User cancelled - restore state and don't set the hotkey
            g_GlobalEnabledAtomic.store(m_wasGlobalEnabled);
            setText(m_hotkeyName.isEmpty() ? QString::fromUtf8("未设置") : getDisplayName(m_hotkeyName));
            updateStyle();
            return;
        }
    }

    m_capturing = false;
    g_HotkeyCapturing.store(false);
    releaseKeyboard();

    // Restore global switch state
    g_GlobalEnabledAtomic.store(m_wasGlobalEnabled);

    m_hotkeyName = keyName;
    // Update the target hotkey struct
    if (m_targetHotkey) {
        *m_targetHotkey = newHk;
    }
    setText(getDisplayName(keyName));
    updateStyle();
    emit hotkeyCaptured(keyName);
}

void HotkeyCaptureButton::updateStyle()
{
    setStyleSheet(
        "QPushButton { background: #F5F5FA; color: #212126; "
        "border: 1px solid #E8E8ED; border-radius: 5px; padding: 8px 12px; font-size: 16px; }"
        "QPushButton:hover { border-color: #4D73F2; }"
    );
}

QString HotkeyCaptureButton::vkToKeyName(int vk)
{
    if (vk >= 'A' && vk <= 'Z') return QChar((char)vk);
    if (vk >= '0' && vk <= '9') return QChar((char)vk);
    if (vk >= 0x70 && vk <= 0x87) return QString("F%1").arg(vk - 0x6F);
    return QString();
}

QString HotkeyCaptureButton::getDisplayName(const QString &keyName)
{
    static const QMap<QString, QString> displayMap = {
        {"LButton", QString::fromUtf8("鼠标左键")},
        {"RButton", QString::fromUtf8("鼠标右键")},
        {"MButton", QString::fromUtf8("滚轮按下")},
        {"XButton1", QString::fromUtf8("鼠标下侧键")},
        {"XButton2", QString::fromUtf8("鼠标上侧键")},
        {"CapsLock", QString::fromUtf8("大写锁定")},
        {"NumLock", QString::fromUtf8("数字锁定")},
        {"ScrollLock", QString::fromUtf8("滚动锁定")},
        {"PrintScreen", QString::fromUtf8("截屏")},
        {"Pause", QString::fromUtf8("暂停")},
        {"Space", QString::fromUtf8("空格")},
        {"Enter", QString::fromUtf8("回车")},
        {"NumEnter", QString::fromUtf8("小键盘回车")},
        {"Backspace", QString::fromUtf8("退格")},
        {"Delete", QString::fromUtf8("删除")},
        {"Insert", QString::fromUtf8("插入")},
        {"Home", QString::fromUtf8("Home")},
        {"End", QString::fromUtf8("End")},
        {"PgUp", QString::fromUtf8("PageUp")},
        {"PgDn", QString::fromUtf8("PageDown")},
        {"Up", QString::fromUtf8("方向键上")},
        {"Down", QString::fromUtf8("方向键下")},
        {"Left", QString::fromUtf8("方向键左")},
        {"Right", QString::fromUtf8("方向键右")},
        {"Num*", QString::fromUtf8("小键盘*")},
        {"Num+", QString::fromUtf8("小键盘+")},
        {"Num-", QString::fromUtf8("小键盘-")},
        {"Num.", QString::fromUtf8("小键盘.")},
        {"Num/", QString::fromUtf8("小键盘/")},
    };

    // Handle combined hotkeys like "Ctrl+Shift+F1"
    if (keyName.contains("+")) {
        QStringList parts = keyName.split("+");
        QStringList displayParts;
        for (const QString &part : parts) {
            QString trimmed = part.trimmed();
            auto it = displayMap.find(trimmed);
            if (it != displayMap.end()) {
                displayParts.append(*it);
            } else if (trimmed.startsWith("Num") && trimmed.size() == 4 &&
                       trimmed[3] >= '0' && trimmed[3] <= '9') {
                displayParts.append(QString::fromUtf8("小键盘%1").arg(trimmed[3]));
            } else {
                displayParts.append(trimmed);
            }
        }
        return displayParts.join("+");
    }

    auto it = displayMap.find(keyName);
    if (it != displayMap.end()) return *it;

    if (keyName.startsWith("Num") && keyName.size() == 4 && keyName[3] >= '0' && keyName[3] <= '9') {
        return QString::fromUtf8("小键盘%1").arg(keyName[3]);
    }

    return keyName;
}
