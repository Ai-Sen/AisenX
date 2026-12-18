#pragma once

#include <QWidget>
#include <QPlainTextEdit>
#include <QSyntaxHighlighter>
#include <QRegularExpression>
#include <QTimer>
#include <QLabel>

class LineNumberArea;

// JSON 语法高亮器
class JsonHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit JsonHighlighter(QTextDocument *parent = nullptr);

protected:
    void highlightBlock(const QString &text) override;

private:
    struct HighlightRule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    QVector<HighlightRule> m_rules;

    QTextCharFormat m_keyFormat;
    QTextCharFormat m_stringFormat;
    QTextCharFormat m_numberFormat;
    QTextCharFormat m_keywordFormat;
    QTextCharFormat m_commentFormat;
    QTextCharFormat m_errorFormat;
    QTextCharFormat m_bracketFormat;
    QTextCharFormat m_actionsFormat;
    QTextCharFormat m_typeValueFormat;
    QTextCharFormat m_editableValueFormat;
};

// 代码编辑器
class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit CodeEditor(QWidget *parent = nullptr);

    void lineNumberAreaPaintEvent(QPaintEvent *event);
    int lineNumberAreaWidth();

protected:
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void highlightCurrentLine();
    void updateLineNumberArea(const QRect &rect, int dy);

private:
    QWidget *m_lineNumberArea;
};

// 脚本代码编辑器窗口
class ScriptCodeEditor : public QWidget
{
    Q_OBJECT
public:
    explicit ScriptCodeEditor(QWidget *parent = nullptr);

    void loadScript(const QString &filePath, const QString &scriptName);
    void loadFromJson(const QString &json, const QString &scriptName);

signals:
    void saved();
    void closed();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void save();
    void formatJson();
    void minifyJson();
    void checkSyntax();
    void onTextChanged();

private:
    void setupUi();
    void updateStatusBar();
    bool validateJson(const QString &json, QString &errorMsg, int &errorLine);

    CodeEditor *m_editor = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_errorLabel = nullptr;
    QTimer *m_syntaxTimer = nullptr;
    QString m_filePath;
    QString m_scriptName;
    bool m_isValid = true;
};
