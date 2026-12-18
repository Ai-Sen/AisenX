#include "ScriptPage.h"
#include "ActionEditorWindow.h"
#include "ScriptCodeEditor.h"
#include "ScriptCardWidget.h"
#include "globals_qt.h"
#include "config.h"
#include "yolo_detect.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QScrollArea>
#include <QDesktopServices>
#include <QUrl>
#include <QFileDialog>
#include <QMessageBox>
#include <QInputDialog>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <QRegularExpression>
#include <QDateTime>
#include <QProcess>
#include <QDebug>
#include <QApplication>
#include <QEvent>
#include <algorithm>
#include <QtConcurrent>

// miniz for ZIP support (C library)
extern "C" {
#include "miniz.h"
}

// Windows Shell for ZIP extraction
#include <shellapi.h>
#include <shlobj.h>

// 文件名清理：移除非法字符
static QString sanitizeFileName(const QString &name) {
    QString result = name;
    // 移除 Windows 文件名非法字符
    result.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "");
    // 移除首尾空格
    result = result.trimmed();
    // 如果为空，使用默认名称
    if (result.isEmpty()) result = "新脚本";
    // 截断到合理长度
    if (result.length() > 50) result = result.left(50);
    return result;
}

// 生成不重复的文件名
static QString generateUniqueFileName(const QString &baseName, const std::string &scriptsDir) {
    QString sanitizedName = sanitizeFileName(baseName);
    QString fileName = sanitizedName + ".json";
    QString fullPath = QString::fromStdString(scriptsDir) + fileName;

    if (!QFile::exists(fullPath)) {
        return fileName;
    }

    // 文件名重复，添加序号
    int counter = 2;
    while (true) {
        fileName = QString("%1(%2).json").arg(sanitizedName).arg(counter);
        fullPath = QString::fromStdString(scriptsDir) + fileName;
        if (!QFile::exists(fullPath)) {
            return fileName;
        }
        counter++;
    }
}

ScriptPage::ScriptPage(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet("background: #F7F7FA;");
    setupUi();

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() {
        // 异步加载触发
        if (g_ScriptPageNeedsLoad && !m_scriptLoading.load()) {
            g_ScriptPageNeedsLoad = false;
            m_scriptLoading = true;
            m_scriptReady = false;
            QtConcurrent::run([this]() {
                AppConfig tmp;
                LoadScripts(tmp);
                m_loadedScripts = std::move(tmp.scripts);
                m_scriptReady = true;
                m_scriptLoading = false;
            });
        }
        // 异步加载完成，更新 UI
        if (m_scriptReady.load()) {
            m_scriptReady = false;
            g_Config.scripts = std::move(m_loadedScripts);
            SaveConfig(g_Config);
            refreshScriptList();
        }
        // Update running states for all cards
        for (auto *card : m_cardWidgets) {
            card->updateState();
        }
    });
    timer->start(300);
}

ScriptPage::~ScriptPage() { delete m_editor; }

void ScriptPage::setupUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(24, 20, 24, 20);
    mainLayout->setSpacing(16);

    auto *titleRow = new QHBoxLayout();
    auto *titleLabel = new QLabel(QString::fromUtf8("\xe8\x84\x9a\xe6\x9c\xac"));
    titleLabel->setStyleSheet("font-size: 25px; font-weight: 600; color: #212126;");
    titleRow->addWidget(titleLabel);
    titleRow->addStretch();

    auto makeBtn = [](const QString &text, const QColor &bg) -> QPushButton* {
        auto *btn = new QPushButton(text);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedHeight(28);
        btn->setStyleSheet(QString(
            "QPushButton{background:rgba(%1,%2,%3,0.9);color:white;border:none;"
            "border-radius:5px;font-size:13px;padding:4px 12px;font-weight:600}"
            "QPushButton:hover{background:rgba(%4,%5,%6,0.95)}"
        ).arg(bg.red()).arg(bg.green()).arg(bg.blue())
         .arg(qMin(255,bg.red()+20)).arg(qMin(255,bg.green()+20)).arg(qMin(255,bg.blue()+20)));
        return btn;
    };

    auto *btnNew = makeBtn(QString::fromUtf8("\xe6\x96\xb0\xe5\xbb\xba\xe8\x84\x9a\xe6\x9c\xac"), QColor(51,153,77));
    btnNew->setFixedWidth(80);
    auto *btnImport = makeBtn(QString::fromUtf8("\xe5\xaf\xbc\xe5\x85\xa5\xe8\x84\x9a\xe6\x9c\xac(\xe5\x8c\x85)"), QColor(38,128,191));
    btnImport->setFixedWidth(100);
    auto *btnLoad = makeBtn(QString::fromUtf8("\xe5\x8a\xa0\xe8\xbd\xbd\xe8\x84\x9a\xe6\x9c\xac"), QColor(153,102,51));
    btnLoad->setFixedWidth(80);
    auto *btnFolder = makeBtn(QString::fromUtf8("\xe6\x89\x93\xe5\xbc\x80\xe8\x84\x9a\xe6\x9c\xac\xe6\x96\x87\xe4\xbb\xb6\xe5\xa4\xb9"), QColor(242,148,26));
    btnFolder->setFixedWidth(125);

    connect(btnNew, &QPushButton::clicked, this, &ScriptPage::newScript);
    connect(btnImport, &QPushButton::clicked, this, &ScriptPage::importScript);
    connect(btnLoad, &QPushButton::clicked, this, &ScriptPage::loadScripts);
    connect(btnFolder, &QPushButton::clicked, this, &ScriptPage::openScriptFolder);

    titleRow->addWidget(btnNew);
    titleRow->addWidget(btnImport);
    titleRow->addWidget(btnLoad);
    titleRow->addWidget(btnFolder);
    mainLayout->addLayout(titleRow);

    auto *pathRow = new QHBoxLayout();
    auto *pathLabel = new QLabel(QString::fromUtf8("\xe8\x84\x9a\xe6\x9c\xac\xe7\x9b\xae\xe5\xbd\x95: ") + QString::fromStdString(GetScriptsPath()));
    pathLabel->setStyleSheet("font-size:13px;color:#8C8C99;background:transparent");
    pathRow->addWidget(pathLabel);
    pathRow->addStretch();
    mainLayout->addLayout(pathRow);

    auto *scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea{background:transparent;border:none}");

    m_scrollContent = new QWidget();
    m_scrollContent->setStyleSheet("background:transparent");
    m_scrollLayout = new QVBoxLayout(m_scrollContent);
    m_scrollLayout->setContentsMargins(0,0,8,0);
    m_scrollLayout->setSpacing(12);
    scrollArea->setWidget(m_scrollContent);
    mainLayout->addWidget(scrollArea, 1);

    refreshScriptList();
}

void ScriptPage::refreshScriptList()
{
    QLayoutItem *item;
    while ((item = m_scrollLayout->takeAt(0)) != nullptr) {
        if (item->widget()) delete item->widget();
        delete item;
    }
    m_cardWidgets.clear();

    if (g_Config.scripts.empty()) {
        auto *emptyLabel = new QLabel(QString::fromUtf8("暂无脚本。您可以\"新建脚本\"或\"导入脚本\"添加。"));
        emptyLabel->setStyleSheet("font-size: 14px; color: #666673; background: transparent;");
        emptyLabel->setWordWrap(true);
        m_scrollLayout->addWidget(emptyLabel);
        m_scrollLayout->addStretch();
        return;
    }

    OutputDebugStringA("refreshScriptList: current g_Config.scripts order:\n");
    for (size_t i = 0; i < g_Config.scripts.size(); i++) {
        OutputDebugStringA(("  [" + std::to_string(i) + "] " + g_Config.scripts[i].filename + " (group=" + g_Config.scripts[i].group + ")\n").c_str());
    }

    QMap<QString, QVector<int>> groupMap;
    QStringList groupNames;
    for (const auto &g : g_Config.groupOrder) groupNames.append(QString::fromStdString(g));
    for (int i = 0; i < (int)g_Config.scripts.size(); i++) {
        QString g = g_Config.scripts[i].group.empty() ? QString::fromUtf8("未分组") : QString::fromStdString(g_Config.scripts[i].group);
        if (!groupNames.contains(g)) groupNames.append(g);
        groupMap[g].append(i);
    }

    for (int gi = 0; gi < groupNames.size(); gi++) {
        const QString &groupName = groupNames[gi];
        QVector<int> indices = groupMap.value(groupName);
        if (indices.isEmpty()) continue;

        // 检查是否折叠
        std::string gnStr = groupName.toStdString();
        bool isCollapsed = std::find(g_Config.collapsedGroups.begin(), g_Config.collapsedGroups.end(), gnStr) != g_Config.collapsedGroups.end();

        auto *headerWidget = new QWidget();
        headerWidget->setStyleSheet("background: transparent;");
        headerWidget->setCursor(Qt::PointingHandCursor);
        auto *headerLayout = new QHBoxLayout(headerWidget);
        headerLayout->setContentsMargins(0, 0, 0, 0);
        headerLayout->setSpacing(8);

        // 折叠/展开按钮
        auto *toggleBtn = new QPushButton(isCollapsed ? QString::fromUtf8("▶") : QString::fromUtf8("▼"));
        toggleBtn->setFixedSize(24, 24);
        toggleBtn->setStyleSheet("QPushButton { background: #4D73F2; color: white; border: none; border-radius: 4px; font-size: 14px; font-weight: 600; } QPushButton:hover { background: #5A80FF; }");
        connect(toggleBtn, &QPushButton::clicked, this, [this, groupName]() {
            std::string gnStr = groupName.toStdString();
            auto it = std::find(g_Config.collapsedGroups.begin(), g_Config.collapsedGroups.end(), gnStr);
            if (it != g_Config.collapsedGroups.end()) {
                g_Config.collapsedGroups.erase(it);
            } else {
                g_Config.collapsedGroups.push_back(gnStr);
            }
            SaveConfig(g_Config);
            refreshScriptList();
        });
        headerLayout->addWidget(toggleBtn);

        auto *groupLabel = new QLabel(QString("%1 (%2个脚本)").arg(
            groupName, QString::number(indices.size())));
        groupLabel->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; padding: 4px;");
        groupLabel->setCursor(Qt::PointingHandCursor);
        groupLabel->setProperty("groupName", groupName);
        groupLabel->installEventFilter(this);
        headerLayout->addWidget(groupLabel);
        headerLayout->addStretch();

        if (gi > 0) {
            auto *upBtn = new QPushButton(QString::fromUtf8("↑"));
            upBtn->setFixedSize(24, 24);
            upBtn->setStyleSheet("QPushButton { background: #E8E8ED; border: none; border-radius: 4px; font-size: 14px; } QPushButton:hover { background: #D0D0D8; }");
            connect(upBtn, &QPushButton::clicked, this, [this, gi, groupName]() {
                // Ensure groupOrder has all groups
                std::string gn = groupName.toStdString();
                auto it = std::find(g_Config.groupOrder.begin(), g_Config.groupOrder.end(), gn);
                if (it == g_Config.groupOrder.end()) {
                    g_Config.groupOrder.push_back(gn);
                    it = std::find(g_Config.groupOrder.begin(), g_Config.groupOrder.end(), gn);
                }
                int idx = (int)(it - g_Config.groupOrder.begin());
                if (idx > 0) {
                    std::swap(g_Config.groupOrder[idx], g_Config.groupOrder[idx-1]);
                    SaveConfig(g_Config);
                    refreshScriptList();
                }
            });
            headerLayout->addWidget(upBtn);
        }
        // Show down button for all groups except the last one
        if (gi < groupNames.size() - 1) {
            auto *downBtn = new QPushButton(QString::fromUtf8("↓"));
            downBtn->setFixedSize(24, 24);
            downBtn->setStyleSheet("QPushButton { background: #E8E8ED; border: none; border-radius: 4px; font-size: 14px; } QPushButton:hover { background: #D0D0D8; }");
            connect(downBtn, &QPushButton::clicked, this, [this, gi, groupName]() {
                // Ensure groupOrder has all groups
                std::string gn = groupName.toStdString();
                auto it = std::find(g_Config.groupOrder.begin(), g_Config.groupOrder.end(), gn);
                if (it == g_Config.groupOrder.end()) {
                    g_Config.groupOrder.push_back(gn);
                    it = std::find(g_Config.groupOrder.begin(), g_Config.groupOrder.end(), gn);
                }
                int idx = (int)(it - g_Config.groupOrder.begin());
                if (idx < (int)g_Config.groupOrder.size() - 1) {
                    std::swap(g_Config.groupOrder[idx], g_Config.groupOrder[idx+1]);
                    SaveConfig(g_Config);
                    refreshScriptList();
                }
            });
            headerLayout->addWidget(downBtn);
        }

        m_scrollLayout->addWidget(headerWidget);

        // 折叠状态下不显示卡片
        if (isCollapsed) continue;

        for (int idx : indices) {
            auto *card = new ScriptCardWidget(idx, g_Config.scripts[idx]);
            connect(card, &ScriptCardWidget::editRequested, this, &ScriptPage::editScript);
            connect(card, &ScriptCardWidget::editCodeRequested, this, &ScriptPage::editScriptCode);
            connect(card, &ScriptCardWidget::deleteRequested, this, &ScriptPage::deleteScript);
            connect(card, &ScriptCardWidget::exportRequested, this, &ScriptPage::exportScript);
            connect(card, &ScriptCardWidget::moveUpRequested, this, &ScriptPage::moveScriptUp);
            connect(card, &ScriptCardWidget::moveDownRequested, this, &ScriptPage::moveScriptDown);
            connect(card, &ScriptCardWidget::configChanged, this, [this, idx]() {
                // Save both config.ini and script JSON
                if (idx >= 0 && idx < (int)g_Config.scripts.size()) {
                    auto& sc = g_Config.scripts[idx];

                    // 检查是否需要重命名文件（显示名与文件名不一致时）
                    QString currentDisplayName = QString::fromStdString(sc.displayName);
                    QString currentFileName = QString::fromStdString(sc.filename);
                    QString expectedBaseName = sanitizeFileName(currentDisplayName);

                    // 获取当前文件名（不含路径和扩展名）
                    QString currentBaseName = currentFileName;
                    if (currentBaseName.endsWith(".json")) {
                        currentBaseName = currentBaseName.left(currentBaseName.length() - 5);
                    }

                    // 如果显示名与文件名不一致，重命名文件
                    if (!currentDisplayName.isEmpty() && expectedBaseName != currentBaseName) {
                        std::string scriptsDir = GetScriptsPath();
                        QString oldPath = QString::fromStdString(scriptsDir) + currentFileName;
                        QString newFileName = generateUniqueFileName(currentDisplayName, scriptsDir);
                        QString newPath = QString::fromStdString(scriptsDir) + newFileName;

                        // 重命名文件
                        if (QFile::exists(oldPath) && QFile::rename(oldPath, newPath)) {
                            sc.filename = newFileName.toStdString();
                        }
                    }

                    std::string hotkeyStr;
                    if (sc.hotkey.type != Hotkey::None) {
                        for (const auto& m : sc.hotkey.modifiers) {
                            if (!hotkeyStr.empty()) hotkeyStr += "+";
                            hotkeyStr += m;
                        }
                        if (!hotkeyStr.empty()) hotkeyStr += "+";
                        hotkeyStr += sc.hotkey.name;
                    }
                    WriteScriptFullJson(sc.filename, sc.displayName, hotkeyStr,
                        (int)sc.triggerMode, sc.randRange, sc.active, sc.loopCount,
                        sc.actions, sc.group, sc.variables, sc.trigger,
                        sc.recordW, sc.recordH, sc.coordMode, sc.coordProcess);
                }
                SaveConfig(g_Config);
                // No need to refresh - card already updated its own display
            });
            m_scrollLayout->addWidget(card);
            m_cardWidgets.append(card);
        }
    }
    m_scrollLayout->addStretch();
}

void ScriptPage::newScript()
{
    // 弹出输入框让用户输入脚本名称
    bool ok;
    QString scriptName = QInputDialog::getText(this, QString::fromUtf8("新建脚本"),
        QString::fromUtf8("请输入脚本名称:"), QLineEdit::Normal,
        QString::fromUtf8("新脚本"), &ok);
    if (!ok || scriptName.trimmed().isEmpty()) return;
    scriptName = scriptName.trimmed();

    std::string scriptsDir = GetScriptsPath();
    QDir().mkpath(QString::fromStdString(scriptsDir));

    // 使用用户输入的名称作为文件名
    std::string filename = generateUniqueFileName(scriptName, scriptsDir).toStdString();

    // 转换为宽字符路径
    std::string fullPath = scriptsDir + filename;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, fullPath.c_str(), -1, nullptr, 0);
    std::wstring wFullPath(wlen > 0 ? wlen - 1 : 0, L'\0');
    if (wlen > 0) MultiByteToWideChar(CP_UTF8, 0, fullPath.c_str(), -1, &wFullPath[0], wlen);

    FILE* f = _wfopen(wFullPath.c_str(), L"w");
    if (f) {
        std::string nameStr = scriptName.toStdString();
        fprintf(f, "{\"name\":\"%s\",\"hotkey\":\"\",\"triggerMode\":2,\"active\":1,\"randRange\":0,\"loopCount\":0,\"actions\":[{\"type\":\"delay\",\"delay\":100}]}\n", nameStr.c_str());
        fclose(f);

        // 添加新脚本到 scriptOrder
        g_Config.scriptOrder.push_back(filename);

        LoadScripts(g_Config);
        SaveConfig(g_Config);
        refreshScriptList();
    }
}

void ScriptPage::importScript()
{
    QString filePath = QFileDialog::getOpenFileName(this,
        QString::fromUtf8("导入脚本(包)"), QString(),
        "脚本文件 (*.json *.zip)");
    if (filePath.isEmpty()) return;

    QFileInfo fi(filePath);
    std::string scriptsDir = GetScriptsPath();
    QDir().mkpath(QString::fromStdString(scriptsDir));

    if (fi.suffix().toLower() == "zip") {
        // ZIP 解压 - 使用 miniz（支持中文路径）
        QString tempDir = QDir::tempPath() + "/aisenx_import_" + QString::number(QDateTime::currentMSecsSinceEpoch());
        QDir().mkpath(tempDir);

        // 用 miniz 打开 ZIP
        mz_zip_archive zip;
        memset(&zip, 0, sizeof(zip));

        if (!mz_zip_reader_init_file(&zip, filePath.toUtf8().constData(), 0)) {
            QMessageBox::warning(this, QString::fromUtf8("错误"), QString::fromUtf8("无法打开ZIP文件"));
            QDir(tempDir).removeRecursively();
            return;
        }

        int fileCount = (int)mz_zip_reader_get_num_files(&zip);

        // 逐个解压文件
        for (int i = 0; i < fileCount; i++) {
            mz_zip_archive_file_stat stat;
            if (!mz_zip_reader_file_stat(&zip, i, &stat)) continue;

            // 跳过目录条目（以/结尾）
            size_t nameLen = strlen(stat.m_filename);
            if (nameLen > 0 && stat.m_filename[nameLen - 1] == '/') continue;

            // 构建目标路径 - 处理中文文件名编码
            // ZIP 文件名可能是 GBK 或 UTF-8 编码
            QString entryName;
            QByteArray nameData(stat.m_filename, (int)nameLen);

            // 尝试 UTF-8 解码，检查是否有效
            QString utf8Name = QString::fromUtf8(nameData);
            bool isValidUtf8 = true;
            for (int j = 0; j < nameData.size(); j++) {
                unsigned char c = (unsigned char)nameData[j];
                if (c >= 0x80) {
                    // 检查是否是有效的 UTF-8 多字节序列
                    if ((c & 0xE0) == 0xC0) {
                        if (j + 1 >= nameData.size() || ((unsigned char)nameData[j+1] & 0xC0) != 0x80) {
                            isValidUtf8 = false;
                            break;
                        }
                        j += 1;
                    } else if ((c & 0xF0) == 0xE0) {
                        if (j + 2 >= nameData.size() || ((unsigned char)nameData[j+1] & 0xC0) != 0x80 || ((unsigned char)nameData[j+2] & 0xC0) != 0x80) {
                            isValidUtf8 = false;
                            break;
                        }
                        j += 2;
                    } else if ((c & 0xF8) == 0xF0) {
                        if (j + 3 >= nameData.size() || ((unsigned char)nameData[j+1] & 0xC0) != 0x80 || ((unsigned char)nameData[j+2] & 0xC0) != 0x80 || ((unsigned char)nameData[j+3] & 0xC0) != 0x80) {
                            isValidUtf8 = false;
                            break;
                        }
                        j += 3;
                    } else {
                        isValidUtf8 = false;
                        break;
                    }
                }
            }

            if (isValidUtf8) {
                entryName = utf8Name;
            } else {
                // 不是有效 UTF-8，按 GBK 解码
                entryName = QString::fromLocal8Bit(nameData);
            }

            QString dstPath = tempDir + "/" + entryName;
            QDir().mkpath(QFileInfo(dstPath).absolutePath());

            // 解压到内存再写入文件
            size_t uncomp_size = 0;
            void* p = mz_zip_reader_extract_to_heap(&zip, i, &uncomp_size, 0);
            if (p) {
                FILE* fp = fopen(dstPath.toLocal8Bit().constData(), "wb");
                if (fp) {
                    fwrite(p, 1, uncomp_size, fp);
                    fclose(fp);
                }
                mz_free(p);
            }
        }

        mz_zip_reader_end(&zip);

        // 检查第一层：如果只有一个文件夹，且没有其他文件/文件夹，进入该文件夹
        QDir rootDir(tempDir);
        QFileInfoList rootEntries = rootDir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
        if (rootEntries.size() == 1 && rootEntries[0].isDir()) {
            rootDir = QDir(rootEntries[0].filePath());
        }

        int imported = 0;
        QString targetDir = QString::fromStdString(scriptsDir);

        // 递归复制整个目录结构
        std::function<int(const QString&, const QString&)> copyRecursive;
        copyRecursive = [&](const QString& srcPath, const QString& dstPath) -> int {
            int count = 0;
            QDir srcDir(srcPath);
            QDir().mkpath(dstPath);

            QFileInfoList entries = srcDir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
            for (const auto& entry : entries) {
                QString newDst = dstPath + "/" + entry.fileName();
                if (entry.isDir()) {
                    count += copyRecursive(entry.filePath(), newDst);
                } else {
                    // 处理冲突
                    if (QFile::exists(newDst)) {
                        int counter = 1;
                        QFileInfo fi(entry.fileName());
                        QString base = fi.completeBaseName();
                        QString ext = fi.suffix();
                        while (QFile::exists(newDst)) {
                            newDst = dstPath + "/" + QString("%1_%2.%3").arg(base).arg(counter++).arg(ext);
                        }
                    }
                    if (QFile::copy(entry.filePath(), newDst)) {
                        count++;
                    }
                }
            }
            return count;
        };

        imported = copyRecursive(rootDir.path(), targetDir);

        // 清理临时目录
        QDir(tempDir).removeRecursively();

        QMessageBox::information(this, QString::fromUtf8("导入成功"),
            QString::fromUtf8("已导入 %1 个文件").arg(imported));

    } else {
        // 普通 JSON 导入
        QString dstPath = QString::fromStdString(scriptsDir) + fi.fileName();
        if (QFile::exists(dstPath)) {
            int counter = 1;
            while (QFile::exists(dstPath))
                dstPath = QString::fromStdString(scriptsDir) +
                          QString("%1_%2.%3").arg(fi.completeBaseName()).arg(counter++).arg(fi.suffix());
        }
        QFile::copy(filePath, dstPath);
    }

    LoadScripts(g_Config); SaveConfig(g_Config); refreshScriptList();
}

void ScriptPage::loadScripts()
{
    LoadScripts(g_Config); SaveConfig(g_Config); refreshScriptList();
}

void ScriptPage::openScriptFolder()
{
    std::string scriptsPath = GetScriptsPath();
    QDir().mkpath(QString::fromStdString(scriptsPath));
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(scriptsPath)));
}

void ScriptPage::editScript(int index)
{
    if (index < 0 || index >= (int)g_Config.scripts.size()) return;
    g_EditingScriptIdx = index;
    g_ShowActionEditor = true;
    if (!m_editor) {
        m_editor = new ActionEditorWindow(this);
        connect(m_editor, &ActionEditorWindow::actionsChanged, this, [this, index]() {
            // Save script to JSON
            if (index >= 0 && index < (int)g_Config.scripts.size()) {
                auto& sc = g_Config.scripts[index];
                std::string hotkeyStr;
                if (sc.hotkey.type != Hotkey::None) {
                    for (const auto& m : sc.hotkey.modifiers) {
                        if (!hotkeyStr.empty()) hotkeyStr += "+";
                        hotkeyStr += m;
                    }
                    if (!hotkeyStr.empty()) hotkeyStr += "+";
                    hotkeyStr += sc.hotkey.name;
                }
                WriteScriptFullJson(sc.filename, sc.displayName, hotkeyStr,
                    (int)sc.triggerMode, sc.randRange, sc.active, sc.loopCount,
                    sc.actions, sc.group, sc.variables, sc.trigger,
                    sc.recordW, sc.recordH, sc.coordMode, sc.coordProcess);
                WriteLog("[ScriptPage] actionsChanged save: file=" + sc.filename + " coordMode=" + std::to_string(sc.coordMode));
            }
            SaveConfig(g_Config);
            refreshScriptList();
        });
    }
    auto &sc = g_Config.scripts[index];
    QString name = sc.displayName.empty() ? QString::fromStdString(sc.filename) : QString::fromStdString(sc.displayName);
    m_editor->loadScript(name, &sc.actions, (int*)&sc.triggerMode, &sc.randRange, &sc.loopCount,
                         &sc.recordW, &sc.recordH, index);
    m_editor->show();
    m_editor->raise();
    m_editor->activateWindow();
}

void ScriptPage::editScriptCode(int index)
{
    if (index < 0 || index >= (int)g_Config.scripts.size()) return;

    auto &sc = g_Config.scripts[index];
    QString filePath = QString::fromStdString(GetScriptsPath() + sc.filename);
    QString name = sc.displayName.empty() ? QString::fromStdString(sc.filename) : QString::fromStdString(sc.displayName);

    if (!m_codeEditor) {
        m_codeEditor = new ScriptCodeEditor(this);
        connect(m_codeEditor, &ScriptCodeEditor::saved, this, [this]() {
            LoadScripts(g_Config);
            SaveConfig(g_Config);
            refreshScriptList();
        });
    }

    m_codeEditor->loadScript(filePath, name);
    m_codeEditor->show();
    m_codeEditor->raise();
    m_codeEditor->activateWindow();
}

void ScriptPage::deleteScript(int index)
{
    if (index < 0 || index >= (int)g_Config.scripts.size()) return;
    QMessageBox box(QMessageBox::Warning,
        QString::fromUtf8("确认删除"),
        QString::fromUtf8("确定要删除脚本 \"%1\" 吗？").arg(
            QString::fromStdString(g_Config.scripts[index].displayName.empty() ? g_Config.scripts[index].filename : g_Config.scripts[index].displayName)),
        QMessageBox::Yes | QMessageBox::No, this);
    box.button(QMessageBox::Yes)->setText(QString::fromUtf8("确认"));
    box.button(QMessageBox::No)->setText(QString::fromUtf8("取消"));
    int ret = box.exec();
    if (ret != QMessageBox::Yes) return;

    // 同步从 scriptOrder 中删除
    std::string filename = g_Config.scripts[index].filename;
    auto it = std::find(g_Config.scriptOrder.begin(), g_Config.scriptOrder.end(), filename);
    if (it != g_Config.scriptOrder.end()) {
        g_Config.scriptOrder.erase(it);
    }

    QFile::remove(QString::fromStdString(GetScriptsPath() + g_Config.scripts[index].filename));
    g_Config.scripts.erase(g_Config.scripts.begin() + index);
    SaveConfig(g_Config);
    refreshScriptList();
}

void ScriptPage::exportScript(int index)
{
    if (index < 0 || index >= (int)g_Config.scripts.size()) return;
    auto& sc = g_Config.scripts[index];
    if (sc.filename.empty()) return;

    QString srcPath = QString::fromStdString(GetScriptsPath() + sc.filename);
    QString savePath = QFileDialog::getSaveFileName(this,
        QString::fromUtf8("导出脚本到"),
        QString::fromStdString(sc.filename),
        "JSON Files (*.json)");
    if (savePath.isEmpty()) return;

    QFile::copy(srcPath, savePath);
}

void ScriptPage::moveScriptUp(int index)
{
    if (index <= 0 || index >= (int)g_Config.scripts.size()) return;

    DebugLog("=== moveScriptUp START index=" + std::to_string(index) + " ===");

    // 打印移动前的状态
    DebugLog("Before move - scripts:");
    for (size_t i = 0; i < g_Config.scripts.size(); i++) {
        DebugLog("  [" + std::to_string(i) + "] " + g_Config.scripts[i].filename);
    }
    DebugLog("Before move - scriptOrder:");
    for (size_t i = 0; i < g_Config.scriptOrder.size(); i++) {
        DebugLog("  [" + std::to_string(i) + "] " + g_Config.scriptOrder[i]);
    }

    // 交换 scripts
    DebugLog("Swapping scripts[" + std::to_string(index) + "] and scripts[" + std::to_string(index-1) + "]");
    std::swap(g_Config.scripts[index], g_Config.scripts[index-1]);

    // 同步更新 scriptOrder
    DebugLog("scriptOrder.size=" + std::to_string(g_Config.scriptOrder.size()));
    if (g_Config.scriptOrder.size() > (size_t)index && g_Config.scriptOrder.size() > (size_t)(index-1)) {
        DebugLog("Swapping scriptOrder[" + std::to_string(index) + "] and scriptOrder[" + std::to_string(index-1) + "]");
        std::swap(g_Config.scriptOrder[index], g_Config.scriptOrder[index-1]);
    } else {
        DebugLog("WARNING: scriptOrder size mismatch, cannot swap!");
    }

    // 打印移动后的状态
    DebugLog("After move - scripts:");
    for (size_t i = 0; i < g_Config.scripts.size(); i++) {
        DebugLog("  [" + std::to_string(i) + "] " + g_Config.scripts[i].filename);
    }
    DebugLog("After move - scriptOrder:");
    for (size_t i = 0; i < g_Config.scriptOrder.size(); i++) {
        DebugLog("  [" + std::to_string(i) + "] " + g_Config.scriptOrder[i]);
    }

    SaveConfig(g_Config);
    refreshScriptList();

    DebugLog("=== moveScriptUp END ===");
}

void ScriptPage::moveScriptDown(int index)
{
    if (index < 0 || index >= (int)g_Config.scripts.size()-1) return;

    // 交换 scripts
    std::swap(g_Config.scripts[index], g_Config.scripts[index+1]);

    // 同步更新 scriptOrder
    if (g_Config.scriptOrder.size() > (size_t)index && g_Config.scriptOrder.size() > (size_t)(index+1)) {
        std::swap(g_Config.scriptOrder[index], g_Config.scriptOrder[index+1]);
    }

    SaveConfig(g_Config);
    refreshScriptList();
}

bool ScriptPage::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        QLabel *label = qobject_cast<QLabel*>(obj);
        if (label) {
            QString groupName = label->property("groupName").toString();
            if (!groupName.isEmpty()) {
                std::string gnStr = groupName.toStdString();
                auto it = std::find(g_Config.collapsedGroups.begin(), g_Config.collapsedGroups.end(), gnStr);
                if (it != g_Config.collapsedGroups.end()) {
                    g_Config.collapsedGroups.erase(it);
                } else {
                    g_Config.collapsedGroups.push_back(gnStr);
                }
                SaveConfig(g_Config);
                refreshScriptList();
                return true;
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}
