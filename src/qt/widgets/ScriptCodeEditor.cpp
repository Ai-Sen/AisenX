#include "ScriptCodeEditor.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QPainter>
#include <QTextBlock>
#include <QScrollBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QCloseEvent>
#include <QShortcut>
#include <QAction>
#include <functional>

#include <nlohmann/json.hpp>

using json = nlohmann::json;

// ============================================================
// LineNumberArea
// ============================================================

class LineNumberArea : public QWidget
{
public:
    LineNumberArea(CodeEditor *editor) : QWidget(editor), m_editor(editor) {}

    QSize sizeHint() const override {
        return QSize(m_editor->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        m_editor->lineNumberAreaPaintEvent(event);
    }

private:
    CodeEditor *m_editor;
};

// ============================================================
// CodeEditor
// ============================================================

CodeEditor::CodeEditor(QWidget *parent)
    : QPlainTextEdit(parent)
{
    m_lineNumberArea = new LineNumberArea(this);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();

    // 设置字体
    QFont font("Consolas", 13);
    font.setFixedPitch(true);
    setFont(font);

    // Tab 设置
    setTabStopDistance(QFontMetrics(font).horizontalAdvance(' ') * 4);
}

int CodeEditor::lineNumberAreaWidth()
{
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) {
        max /= 10;
        ++digits;
    }
    int space = 20 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    return space;
}

void CodeEditor::updateLineNumberAreaWidth(int /* newBlockCount */)
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect &rect, int dy)
{
    if (dy)
        m_lineNumberArea->scroll(0, dy);
    else
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());

    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth(0);
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);

    QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height());
}

void CodeEditor::highlightCurrentLine()
{
    QList<QTextEdit::ExtraSelection> extraSelections;

    if (!isReadOnly()) {
        QTextEdit::ExtraSelection selection;
        QColor lineColor = QColor(77, 115, 242, 15);
        selection.format.setBackground(lineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        extraSelections.append(selection);
    }

    setExtraSelections(extraSelections);
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent *event)
{
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), QColor(245, 245, 250));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QString number = QString::number(blockNumber + 1);
            painter.setPen(QColor(140, 140, 153));
            painter.drawText(0, top, m_lineNumberArea->width() - 8, fontMetrics().height(),
                             Qt::AlignRight, number);
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

// ============================================================
// JsonHighlighter
// ============================================================

JsonHighlighter::JsonHighlighter(QTextDocument *parent)
    : QSyntaxHighlighter(parent)
{
    // JSON 键 (字符串后跟冒号)
    m_keyFormat.setForeground(QColor(77, 115, 242));  // 蓝色
    m_keyFormat.setFontWeight(QFont::Bold);

    // 字符串值
    m_stringFormat.setForeground(QColor(46, 204, 64));  // 绿色

    // 数字
    m_numberFormat.setForeground(QColor(242, 115, 38));  // 橙色

    // 关键字 (true, false, null)
    m_keywordFormat.setForeground(QColor(153, 102, 204));  // 紫色
    m_keywordFormat.setFontWeight(QFont::Bold);

    // 注释字段
    m_commentFormat.setForeground(QColor(140, 140, 153));  // 灰色
    m_commentFormat.setFontItalic(true);

    // 错误
    m_errorFormat.setForeground(Qt::red);
    m_errorFormat.setFontUnderline(true);

    // 括号
    m_bracketFormat.setForeground(QColor(100, 100, 115));

    // 特殊键（如 actions）- 更醒目
    m_actionsFormat.setForeground(QColor(242, 115, 38));  // 橙色
    m_actionsFormat.setFontWeight(QFont::Bold);
    m_actionsFormat.setFontPointSize(14);

    // 动作类型值（如 "keyTap", "delay"）- 紫色加粗
    m_typeValueFormat.setForeground(QColor(153, 102, 204));  // 紫色
    m_typeValueFormat.setFontWeight(QFont::Bold);

    // 可编辑值（如按键名 "A", "W"）- 青色
    m_editableValueFormat.setForeground(QColor(38, 166, 166));  // 青色
    m_editableValueFormat.setFontWeight(QFont::Bold);

    // 规则：特殊键 actions（优先级最高，先匹配）
    HighlightRule actionsRule;
    actionsRule.pattern = QRegularExpression("\"actions\"\\s*:");
    actionsRule.format = m_actionsFormat;
    m_rules.append(actionsRule);

    // 规则：动作类型值（type 后面的值）- 匹配 "type" : "value"
    HighlightRule typeValueRule;
    typeValueRule.pattern = QRegularExpression("\"type\"\\s*:\\s*\"[^\"]*\"");
    typeValueRule.format = m_typeValueFormat;
    m_rules.append(typeValueRule);

    // 规则：键值（key 后面的值）- 匹配 "key" : "value"
    HighlightRule keyValueRule;
    keyValueRule.pattern = QRegularExpression("\"key\"\\s*:\\s*\"[^\"]*\"");
    keyValueRule.format = m_editableValueFormat;
    m_rules.append(keyValueRule);

    // 规则：目标脚本值
    HighlightRule targetRule;
    targetRule.pattern = QRegularExpression("\"targetScript\"\\s*:\\s*\"[^\"]*\"");
    targetRule.format = m_editableValueFormat;
    m_rules.append(targetRule);

    // 规则：变量名值
    HighlightRule varRule;
    varRule.pattern = QRegularExpression("\"varName\"\\s*:\\s*\"[^\"]*\"");
    varRule.format = m_editableValueFormat;
    m_rules.append(varRule);

    // 规则：消息内容值
    HighlightRule msgRule;
    msgRule.pattern = QRegularExpression("\"msgContent\"\\s*:\\s*\"[^\"]*\"");
    msgRule.format = m_editableValueFormat;
    m_rules.append(msgRule);

    // 规则：窗口标题值
    HighlightRule windowRule;
    windowRule.pattern = QRegularExpression("\"windowTitle\"\\s*:\\s*\"[^\"]*\"");
    windowRule.format = m_editableValueFormat;
    m_rules.append(windowRule);

    // 规则：键
    HighlightRule keyRule;
    keyRule.pattern = QRegularExpression("\"[^\"]*\"\\s*:");
    keyRule.format = m_keyFormat;
    m_rules.append(keyRule);

    // 规则：字符串值
    HighlightRule stringRule;
    stringRule.pattern = QRegularExpression("\"[^\"]*\"");
    stringRule.format = m_stringFormat;
    m_rules.append(stringRule);

    // 规则：数字
    HighlightRule numberRule;
    numberRule.pattern = QRegularExpression("\\b-?\\d+(\\.\\d+)?\\b");
    numberRule.format = m_numberFormat;
    m_rules.append(numberRule);

    // 规则：关键字
    HighlightRule keywordRule;
    keywordRule.pattern = QRegularExpression("\\b(true|false|null)\\b");
    keywordRule.format = m_keywordFormat;
    m_rules.append(keywordRule);

    // 规则：括号
    HighlightRule bracketRule;
    bracketRule.pattern = QRegularExpression("[{}\\[\\]]");
    bracketRule.format = m_bracketFormat;
    m_rules.append(bracketRule);
}

void JsonHighlighter::highlightBlock(const QString &text)
{
    // 检查是否是注释行
    if (text.trimmed().startsWith("//") || text.trimmed().startsWith("#")) {
        QTextCharFormat commentLineFormat;
        commentLineFormat.setForeground(QColor(140, 140, 153));
        commentLineFormat.setFontItalic(true);
        setFormat(0, text.length(), commentLineFormat);
        return;
    }

    // 先应用其他规则
    for (const HighlightRule &rule : m_rules) {
        QRegularExpressionMatchIterator it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            QRegularExpressionMatch match = it.next();
            int start = match.capturedStart();
            int len = match.capturedLength();

            // 检查这个区域是否是 comment 字段的值
            bool isCommentValue = false;
            QRegularExpression commentCheck("\"comment\"\\s*:\\s*\"");
            QRegularExpressionMatch commentMatch = commentCheck.match(text, 0);
            if (commentMatch.hasMatch()) {
                int commentValueStart = commentMatch.capturedEnd();
                int commentValueEnd = text.indexOf('"', commentValueStart);
                if (commentValueEnd > commentValueStart) {
                    // 检查当前匹配是否在 comment 值范围内
                    if (start >= commentMatch.capturedStart() && start + len <= commentValueEnd + 1) {
                        isCommentValue = true;
                    }
                }
            }

            // 如果是 comment 值，跳过（最后统一处理）
            if (isCommentValue) continue;

            // 如果是通用字符串规则，检查是否是特殊 key 的值
            if (rule.pattern.pattern() == "\"[^\"]*\"") {
                bool isSpecialValue = false;
                static const QStringList specialKeys = {"type", "key", "targetScript", "varName", "msgContent", "windowTitle"};
                for (const QString &key : specialKeys) {
                    QRegularExpression keyPattern("\"" + key + "\"\\s*:\\s*\"" + QRegularExpression::escape(match.captured().mid(1, match.capturedLength() - 2)) + "\"");
                    if (keyPattern.match(text).hasMatch()) {
                        isSpecialValue = true;
                        break;
                    }
                }
                if (isSpecialValue) continue;
            }

            setFormat(start, len, rule.format);
        }
    }

    // 最后应用 comment 格式（覆盖之前的格式）
    QRegularExpression commentPattern("\"comment\"\\s*:\\s*\"[^\"]*\"");
    QRegularExpressionMatchIterator commentIt = commentPattern.globalMatch(text);
    while (commentIt.hasNext()) {
        QRegularExpressionMatch match = commentIt.next();
        setFormat(match.capturedStart(), match.capturedLength(), m_commentFormat);
    }
}

// ============================================================
// ScriptCodeEditor
// ============================================================

ScriptCodeEditor::ScriptCodeEditor(QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setupUi();

    m_syntaxTimer = new QTimer(this);
    m_syntaxTimer->setSingleShot(true);
    m_syntaxTimer->setInterval(500);
    connect(m_syntaxTimer, &QTimer::timeout, this, &ScriptCodeEditor::checkSyntax);
}

void ScriptCodeEditor::setupUi()
{
    setWindowTitle(QString::fromUtf8("脚本代码编辑器"));
    resize(900, 700);
    setMinimumSize(600, 400);

    setStyleSheet(
        "QWidget { background: #F5F5FA; }"
        "QPushButton { background: #4D73F2; color: white; border: none; "
        "border-radius: 5px; font-size: 13px; font-weight: 600; padding: 6px 14px; }"
        "QPushButton:hover { background: #5A80FF; }"
        "QPushButton:pressed { background: #3D63E2; }"
    );

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(8);

    // 工具栏
    auto *toolbar = new QHBoxLayout();
    toolbar->setSpacing(8);

    auto *saveBtn = new QPushButton(QString::fromUtf8("💾 保存"));
    connect(saveBtn, &QPushButton::clicked, this, &ScriptCodeEditor::save);
    toolbar->addWidget(saveBtn);

    toolbar->addStretch();

    // 错误提示
    m_errorLabel = new QLabel();
    m_errorLabel->setStyleSheet("font-size: 13px; color: #E64040; background: transparent;");
    toolbar->addWidget(m_errorLabel);

    mainLayout->addLayout(toolbar);

    // 编辑器
    m_editor = new CodeEditor();
    m_editor->setStyleSheet(
        "QPlainTextEdit { background: #FFFFFF; border: 1px solid #E8E8ED; "
        "border-radius: 6px; padding: 8px; color: #212126; }"
        "QPlainTextEdit:focus { border-color: #4D73F2; }"
    );

    // 语法高亮
    new JsonHighlighter(m_editor->document());

    // 文本变化时触发语法检查
    connect(m_editor, &QPlainTextEdit::textChanged, this, &ScriptCodeEditor::onTextChanged);

    mainLayout->addWidget(m_editor, 1);

    // 状态栏
    auto *statusBar = new QHBoxLayout();
    statusBar->setSpacing(16);

    m_statusLabel = new QLabel(QString::fromUtf8("就绪"));
    m_statusLabel->setStyleSheet("font-size: 12px; color: #8C8C99; background: transparent;");
    statusBar->addWidget(m_statusLabel);

    statusBar->addStretch();

    auto *encodingLabel = new QLabel("UTF-8 | LF");
    encodingLabel->setStyleSheet("font-size: 12px; color: #8C8C99; background: transparent;");
    statusBar->addWidget(encodingLabel);

    mainLayout->addLayout(statusBar);

    // 快捷键
    auto *saveShortcut = new QShortcut(QKeySequence("Ctrl+S"), this);
    connect(saveShortcut, &QShortcut::activated, this, &ScriptCodeEditor::save);
}

void ScriptCodeEditor::loadScript(const QString &filePath, const QString &scriptName)
{
    m_filePath = filePath;
    m_scriptName = scriptName;

    setWindowTitle(QString::fromUtf8("脚本代码编辑器 - %1").arg(scriptName));

    QFile file(filePath);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QString content = QString::fromUtf8(file.readAll());
        m_editor->setPlainText(content);
        file.close();
    }

    checkSyntax();
}

void ScriptCodeEditor::loadFromJson(const QString &json, const QString &scriptName)
{
    m_scriptName = scriptName;
    setWindowTitle(QString::fromUtf8("脚本代码编辑器 - %1").arg(scriptName));
    m_editor->setPlainText(json);
    checkSyntax();
}

void ScriptCodeEditor::save()
{
    if (m_filePath.isEmpty()) {
        m_filePath = QFileDialog::getSaveFileName(this,
            QString::fromUtf8("保存脚本"), m_scriptName + ".json", "JSON Files (*.json)");
        if (m_filePath.isEmpty()) return;
    }

    QFile file(m_filePath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        file.write(m_editor->toPlainText().toUtf8());
        file.close();
        m_statusLabel->setText(QString::fromUtf8("✅ 已保存"));
        emit saved();
    } else {
        QMessageBox::warning(this, QString::fromUtf8("保存失败"),
            QString::fromUtf8("无法写入文件: %1").arg(m_filePath));
    }
}

void ScriptCodeEditor::formatJson()
{
    QString text = m_editor->toPlainText();
    try {
        std::string stdJson = text.toStdString();
        auto parsed = json::parse(stdJson);
        std::string formatted = parsed.dump(4);  // 4 spaces indent
        m_editor->setPlainText(QString::fromStdString(formatted));
        m_statusLabel->setText(QString::fromUtf8("✅ 已格式化"));
    } catch (...) {
        QMessageBox::warning(this, QString::fromUtf8("格式化失败"),
            QString::fromUtf8("JSON 语法错误，无法格式化。"));
    }
}

void ScriptCodeEditor::minifyJson()
{
    QString text = m_editor->toPlainText();
    try {
        std::string stdJson = text.toStdString();
        auto parsed = json::parse(stdJson);
        std::string minified = parsed.dump();  // No indent
        m_editor->setPlainText(QString::fromStdString(minified));
        m_statusLabel->setText(QString::fromUtf8("✅ 已压缩"));
    } catch (...) {
        QMessageBox::warning(this, QString::fromUtf8("压缩失败"),
            QString::fromUtf8("JSON 语法错误，无法压缩。"));
    }
}

void ScriptCodeEditor::checkSyntax()
{
    QString text = m_editor->toPlainText();
    QString errorMsg;
    int errorLine = -1;

    if (validateJson(text, errorMsg, errorLine)) {
        m_isValid = true;
        m_errorLabel->setText(QString::fromUtf8("✅ JSON 语法正确"));
        m_errorLabel->setStyleSheet("font-size: 13px; color: #2ECC40; background: transparent;");
        m_statusLabel->setText(QString::fromUtf8("行: %1 | 列: %2 | 有效")
            .arg(m_editor->textCursor().blockNumber() + 1)
            .arg(m_editor->textCursor().columnNumber() + 1));
    } else {
        m_isValid = false;
        m_errorLabel->setText(QString::fromUtf8("❌ %1 (行 %2) [仅供参考]").arg(errorMsg).arg(errorLine));
        m_errorLabel->setStyleSheet("font-size: 13px; color: #E64040; background: transparent;");
        m_statusLabel->setText(QString::fromUtf8("行: %1 | 列: %2 | 错误")
            .arg(m_editor->textCursor().blockNumber() + 1)
            .arg(m_editor->textCursor().columnNumber() + 1));
    }
}

void ScriptCodeEditor::onTextChanged()
{
    m_syntaxTimer->start();
    updateStatusBar();
}

void ScriptCodeEditor::updateStatusBar()
{
    QTextCursor cursor = m_editor->textCursor();
    m_statusLabel->setText(QString::fromUtf8("行: %1 | 列: %2 | %3")
        .arg(cursor.blockNumber() + 1)
        .arg(cursor.columnNumber() + 1)
        .arg(m_isValid ? QString::fromUtf8("有效") : QString::fromUtf8("错误")));
}

bool ScriptCodeEditor::validateJson(const QString &json, QString &errorMsg, int &errorLine)
{
    // 检查全角字符（中文标点）
    for (int i = 0; i < json.length(); i++) {
        ushort ch = json[i].unicode();
        QString fullCharName;

        if (ch == 0xFF0C) fullCharName = QString::fromUtf8("，(全角逗号)");
        else if (ch == 0xFF1A) fullCharName = QString::fromUtf8("：(全角冒号)");
        else if (ch == 0xFF1B) fullCharName = QString::fromUtf8("；(全角分号)");
        else if (ch == 0xFF08) fullCharName = QString::fromUtf8("（(全角左括号)");
        else if (ch == 0xFF09) fullCharName = QString::fromUtf8("）(全角右括号)");
        else if (ch == 0xFF0E) fullCharName = QString::fromUtf8("。(全角句号)");
        else if (ch == 0xFF01) fullCharName = QString::fromUtf8("！(全角感叹号)");
        else if (ch == 0xFF1F) fullCharName = QString::fromUtf8("？(全角问号)");
        else if (ch == 0xFF0F) fullCharName = QString::fromUtf8("／(全角斜杠)");
        else if (ch == 0xFF3B) fullCharName = QString::fromUtf8("［(全角左方括号)");
        else if (ch == 0xFF3D) fullCharName = QString::fromUtf8("］(全角右方括号)");
        else if (ch == 0xFF5B) fullCharName = QString::fromUtf8("｛(全角左花括号)");
        else if (ch == 0xFF5D) fullCharName = QString::fromUtf8("｝(全角右花括号)");

        if (!fullCharName.isEmpty()) {
            errorMsg = QString::fromUtf8("发现全角字符: %1，应使用半角").arg(fullCharName);
            int line = 1;
            for (int j = 0; j < i; j++) {
                if (json[j] == '\n') line++;
            }
            errorLine = line;
            return false;
        }
    }

    // 使用 nlohmann/json 解析
    try {
        std::string stdJson = json.toStdString();
        auto parsed = json::parse(stdJson);
        return true;
    } catch (const json::parse_error& e) {
        // 获取错误位置
        size_t bytePos = e.byte;
        std::string errStr = e.what();

        // 计算行号（直接从字节偏移计算）
        int line = 1;
        std::string stdJson = json.toStdString();
        for (size_t i = 0; i < bytePos && i < stdJson.length(); i++) {
            if (stdJson[i] == '\n') line++;
        }
        errorLine = line;

        // 翻译错误信息为中文
        std::string errLower = errStr;
        std::transform(errLower.begin(), errLower.end(), errLower.begin(), ::tolower);

        if (errLower.find("missing comma") != std::string::npos)
            errorMsg = QString::fromUtf8("缺少逗号 ,");
        else if (errLower.find("missing") != std::string::npos && errLower.find(":") != std::string::npos)
            errorMsg = QString::fromUtf8("缺少冒号 :");
        else if (errLower.find("missing") != std::string::npos && errLower.find("}") != std::string::npos)
            errorMsg = QString::fromUtf8("缺少右花括号 }");
        else if (errLower.find("missing") != std::string::npos && errLower.find("]") != std::string::npos)
            errorMsg = QString::fromUtf8("缺少右方括号 ]");
        else if (errLower.find("unexpected end") != std::string::npos)
            errorMsg = QString::fromUtf8("意外的结束");
        else if (errLower.find("unexpected token") != std::string::npos)
            errorMsg = QString::fromUtf8("意外的字符");
        else if (errLower.find("invalid") != std::string::npos)
            errorMsg = QString::fromUtf8("无效的格式");
        else
            errorMsg = QString::fromUtf8("语法错误");

        return false;
    } catch (...) {
        errorMsg = QString::fromUtf8("未知错误");
        errorLine = 1;
        return false;
    }
}

void ScriptCodeEditor::closeEvent(QCloseEvent *event)
{
    // 检查是否有未保存的修改
    // TODO: 添加修改检测
    emit closed();
    event->accept();
}
