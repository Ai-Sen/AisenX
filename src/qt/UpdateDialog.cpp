#include "UpdateDialog.h"
#include "globals_qt.h"
#include <QDir>
#include <QFile>
#include <QCoreApplication>
#include <QDateTime>
#include <QScrollBar>

UpdateDialog::UpdateDialog(QWidget* parent)
    : QDialog(parent)
    , m_handled(false)
    , m_lastTime(0)
    , m_lastDownloadedBytes(0)
    , m_smoothSpeed(0.0f)
{
    setupUI();
    buildFileList();

    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(200);
    connect(m_pollTimer, &QTimer::timeout, this, &UpdateDialog::pollProgress);
    m_pollTimer->start();
}

void UpdateDialog::setupUI()
{
    setWindowTitle(QString::fromUtf8("检查更新"));
    resize(520, 460);

    QIcon dlgIcon(":/icon_enabled.ico");
    if (dlgIcon.isNull()) {
        QStringList searchPaths;
        searchPaths << QCoreApplication::applicationDirPath()
                    << QCoreApplication::applicationDirPath() + "/.."
                    << QDir::currentPath();
        for (const QString& dir : searchPaths) {
            QString iconPath = dir + "/icon.ico";
            if (QFile::exists(iconPath)) { dlgIcon = QIcon(iconPath); break; }
        }
    }
    setWindowIcon(dlgIcon);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(10);

    // 标题
    QString ver = QString::fromStdString(g_UpdateNewVersion);
    m_titleLabel = new QLabel(QString::fromUtf8("🔄 AisenX 更新 v") + ver);
    m_titleLabel->setStyleSheet("font-size:18px; font-weight:bold; color:#4D73F2;");
    layout->addWidget(m_titleLabel);

    auto* sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet("color:#ddd;");
    layout->addWidget(sep);

    // 更新日志
    QString notes = QString::fromStdString(g_UpdateReleaseNotes);
    if (!notes.isEmpty()) {
        notes.replace("\\n", "\n");
        auto* notesLabel = new QLabel(QString::fromUtf8("更新日志:"));
        notesLabel->setStyleSheet("font-size:13px; color:#666; font-weight:bold;");
        layout->addWidget(notesLabel);

        m_releaseNotes = new QTextEdit;
        m_releaseNotes->setReadOnly(true);
        m_releaseNotes->setPlainText(notes);
        m_releaseNotes->setStyleSheet(
            "QTextEdit { background:#f2f2f2; border:1px solid #E8E8ED; border-radius:4px; "
            "padding:6px; color:#555; font-size:12px; }");
        m_releaseNotes->setMinimumHeight(200);
        m_releaseNotes->setMaximumHeight(200);
        layout->addWidget(m_releaseNotes);
    } else {
        m_releaseNotes = nullptr;
    }

    // 总进度（初始隐藏）
    // 进度容器（点击更新后才显示）
    m_progressWidget = new QWidget;
    auto* progressLayout = new QVBoxLayout(m_progressWidget);
    progressLayout->setContentsMargins(0, 0, 0, 0);
    progressLayout->setSpacing(8);

    // 总进度
    m_totalLabel = new QLabel(QString::fromUtf8("总进度"));
    m_totalLabel->setStyleSheet("font-size:13px; color:#333; font-weight:bold;");
    progressLayout->addWidget(m_totalLabel);

    m_totalProgress = new QProgressBar;
    m_totalProgress->setRange(0, 100);
    m_totalProgress->setValue(0);
    m_totalProgress->setFixedHeight(8);
    m_totalProgress->setTextVisible(false);
    m_totalProgress->setStyleSheet(
        "QProgressBar { border:1px solid #E8E8ED; border-radius:4px; background:#F0F0F3; }"
        "QProgressBar::chunk { background:#4D73F2; border-radius:3px; }");
    progressLayout->addWidget(m_totalProgress);

    // 文件列表
    m_fileListArea = new QScrollArea;
    m_fileListArea->setWidgetResizable(true);
    m_fileListArea->setMaximumHeight(150);
    m_fileListArea->setMinimumHeight(80);
    m_fileListArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_fileListArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_fileListArea->setStyleSheet(
        "QScrollArea { border:1px solid #E8E8ED; border-radius:4px; background:#FAFAFA; }"
        "QScrollBar:vertical { width: 10px; background: #f0f0f0; }"
        "QScrollBar::handle:vertical { background: #888; border-radius: 4px; min-height: 30px; }"
        "QScrollBar::handle:vertical:hover { background: #666; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }");
    m_fileListWidget = new QWidget;
    m_fileListWidget->setStyleSheet("background: transparent;");
    m_fileListLayout = new QVBoxLayout(m_fileListWidget);
    m_fileListLayout->setContentsMargins(8, 8, 8, 8);
    m_fileListLayout->setSpacing(6);
    m_fileListLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_fileListArea->setWidget(m_fileListWidget);
    progressLayout->addWidget(m_fileListArea);

    // 当前文件进度
    m_currentFileLabel = new QLabel(QString::fromUtf8("等待开始..."));
    m_currentFileLabel->setStyleSheet("font-size:13px; color:#666;");
    progressLayout->addWidget(m_currentFileLabel);

    m_currentProgress = new QProgressBar;
    m_currentProgress->setRange(0, 100);
    m_currentProgress->setValue(0);
    m_currentProgress->setFixedHeight(6);
    m_currentProgress->setTextVisible(false);
    m_currentProgress->setStyleSheet(
        "QProgressBar { border:1px solid #E8E8ED; border-radius:3px; background:#F0F0F3; }"
        "QProgressBar::chunk { background:#33B85A; border-radius:2px; }");
    progressLayout->addWidget(m_currentProgress);

    // 速度 + ETA
    m_speedLabel = new QLabel;
    m_speedLabel->setStyleSheet("font-size:12px; color:#8C8C99;");
    progressLayout->addWidget(m_speedLabel);

    // 提示区（下载完成后显示）
    m_tipLabel = new QLabel(QString::fromUtf8("⚠ 请勿关闭此窗口！点击立即重启后新版软件会自动打开。"));
    m_tipLabel->setWordWrap(true);
    m_tipLabel->setStyleSheet(
        "font-size:13px; color:#B8860B; font-weight:bold; background:#FFF8DC; "
        "border:1px solid #DAA520; border-radius:4px; padding:8px;");
    m_tipLabel->setVisible(false);
    progressLayout->addWidget(m_tipLabel);

    m_progressWidget->setVisible(false);
    layout->addWidget(m_progressWidget);

    // 按钮区 - 初始（更新/取消）
    m_btnLayout1 = new QHBoxLayout;
    m_btnLayout1->setSpacing(12);

    m_updateBtn = new QPushButton(QString::fromUtf8("现在更新"));
    m_updateBtn->setFixedHeight(36);
    m_updateBtn->setStyleSheet(
        "QPushButton { background:#33A64D; color:white; border:none; border-radius:6px; "
        "font-size:14px; font-weight:bold; padding:0 24px; }"
        "QPushButton:hover { background:#3BBF5A; }"
        "QPushButton:pressed { background:#2A8F3F; }"
        "QPushButton:disabled { background:#aaa; }");

    m_cancelBtn = new QPushButton(QString::fromUtf8("暂不更新"));
    m_cancelBtn->setFixedHeight(36);
    m_cancelBtn->setStyleSheet(
        "QPushButton { background:#999; color:white; border:none; border-radius:6px; "
        "font-size:14px; padding:0 24px; }"
        "QPushButton:hover { background:#aaa; }"
        "QPushButton:pressed { background:#888; }");

    m_btnLayout1->addStretch();
    m_btnLayout1->addWidget(m_updateBtn);
    m_btnLayout1->addWidget(m_cancelBtn);
    m_btnLayout1->addStretch();
    layout->addLayout(m_btnLayout1);

    // 按钮区 - 完成后（重启/取消更新）
    m_btnLayout2 = new QHBoxLayout;
    m_btnLayout2->setSpacing(12);

    m_restartBtn = new QPushButton(QString::fromUtf8("立即重启软件"));
    m_restartBtn->setFixedHeight(36);
    m_restartBtn->setStyleSheet(
        "QPushButton { background:#33A64D; color:white; border:none; border-radius:6px; "
        "font-size:14px; font-weight:bold; padding:0 24px; }"
        "QPushButton:hover { background:#3BBF5A; }"
        "QPushButton:pressed { background:#2A8F3F; }");

    m_cancelUpdateBtn = new QPushButton(QString::fromUtf8("取消更新"));
    m_cancelUpdateBtn->setFixedHeight(36);
    m_cancelUpdateBtn->setStyleSheet(
        "QPushButton { background:#999; color:white; border:none; border-radius:6px; "
        "font-size:14px; padding:0 24px; }"
        "QPushButton:hover { background:#aaa; }"
        "QPushButton:pressed { background:#888; }");

    m_btnLayout2->addStretch();
    m_btnLayout2->addWidget(m_restartBtn);
    m_btnLayout2->addWidget(m_cancelUpdateBtn);
    m_btnLayout2->addStretch();

    auto* btnWidget2 = new QWidget;
    btnWidget2->setLayout(m_btnLayout2);
    btnWidget2->setObjectName("btnWidget2");
    btnWidget2->setVisible(false);
    layout->addWidget(btnWidget2);

    connect(m_updateBtn, &QPushButton::clicked, this, &UpdateDialog::onStartUpdate);
    connect(m_cancelBtn, &QPushButton::clicked, this, &UpdateDialog::onCancelUpdate);
    connect(m_restartBtn, &QPushButton::clicked, this, &UpdateDialog::onRestart);
    connect(m_cancelUpdateBtn, &QPushButton::clicked, this, &UpdateDialog::onCancelAfterComplete);
}

void UpdateDialog::buildFileList()
{
    // 显示占位，点击更新后由后台线程填充实际文件列表
    auto* placeholder = new QLabel(QString::fromUtf8("点击\"现在更新\"后将检查文件并开始下载"));
    placeholder->setStyleSheet("font-size:12px; color:#8C8C99; padding:4px;");
    placeholder->setAlignment(Qt::AlignLeft);
    m_fileListLayout->addWidget(placeholder);
}

void UpdateDialog::onStartUpdate()
{
    emit updateConfirmed();

    m_updateBtn->setVisible(false);
    m_cancelBtn->setVisible(false);

    // 显示进度容器
    m_progressWidget->setVisible(true);
    resize(520, 700);

    m_titleLabel->setText(QString::fromUtf8("🔄 AisenX 正在更新 v") + QString::fromStdString(g_UpdateNewVersion));

    m_lastTime = QDateTime::currentMSecsSinceEpoch();
    m_lastDownloadedBytes = 0;
    m_smoothSpeed = 0.0f;
}

void UpdateDialog::onCancelUpdate()
{
    emit updateCancelled();
    reject();
}

void UpdateDialog::onRestart()
{
    ApplyUpdate();
}

void UpdateDialog::onCancelAfterComplete()
{
    g_UpdateReady = false;
    g_UpdateStatus = "更新已取消";
    reject();
}

void UpdateDialog::pollProgress()
{
    int total = g_UpdateTotalFiles;
    int done = g_UpdateCompletedFiles;

    // 更新文件列表（只在有新文件时更新）
    static int lastFileCount = 0;
    if ((int)g_UpdateFileList.size() != lastFileCount && !g_UpdateFileList.empty()) {
        lastFileCount = (int)g_UpdateFileList.size();

        // 清除旧标签
        QLayoutItem* item;
        while ((item = m_fileListLayout->takeAt(0)) != nullptr) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        m_fileLabels.clear();

        // 添加所有文件
        for (const auto& file : g_UpdateFileList) {
            QString qFile = QString::fromStdString(file);
            auto* fileLabel = new QLabel(qFile);
            fileLabel->setStyleSheet("font-size:11px; color:#666; padding:2px;");
            fileLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            m_fileListLayout->addWidget(fileLabel);
            m_fileLabels[qFile] = fileLabel;
        }

        // 强制更新滚动区域
        m_fileListWidget->adjustSize();
        m_fileListWidget->setMinimumWidth(m_fileListArea->viewport()->width());
    }

    // 更新文件状态（已完成的标记✅）
    static std::string lastCurrentFile;
    if (g_UpdateCurrentFile != lastCurrentFile && !g_UpdateCurrentFile.empty()) {
        lastCurrentFile = g_UpdateCurrentFile;
        QString curQFile = QString::fromStdString(g_UpdateCurrentFile);
        if (m_fileLabels.contains(curQFile)) {
            m_fileLabels[curQFile]->setText(QString::fromUtf8("✅ ") + curQFile);
            m_fileLabels[curQFile]->setStyleSheet("font-size:11px; color:#2ECC40; padding:2px; font-weight:bold;");
        }
    }

    // 更新总进度（字节数 + 文件数）
    if (g_UpdateTotalBytes > 0) {
        uint64_t downloaded = g_UpdateDownloadedBytes;
        // 加上当前文件的进度
        if (g_UpdateCurrentFileProgress > 0 && g_UpdateCurrentFileProgress < 1.0f) {
            downloaded = (uint64_t)(g_UpdateProgress * g_UpdateTotalBytes);
        }

        int pct = static_cast<int>(g_UpdateProgress * 100.0f);
        m_totalProgress->setValue(qBound(0, pct, 100));
        m_totalLabel->setText(QString::fromUtf8("总进度: %1/%2 个文件  %3/%4")
            .arg(done).arg(total)
            .arg(formatSize(downloaded)).arg(formatSize(g_UpdateTotalBytes)));

        // 计算速度和ETA
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        qint64 elapsed = now - m_lastTime;
        if (elapsed > 500 && downloaded > m_lastDownloadedBytes) {
            float speed = (float)(downloaded - m_lastDownloadedBytes) / (elapsed / 1000.0f);
            m_smoothSpeed = m_smoothSpeed * 0.6f + speed * 0.4f; // 平滑
            m_lastDownloadedBytes = downloaded;
            m_lastTime = now;

            // ETA
            float remaining = (g_UpdateTotalBytes > downloaded)
                ? (float)(g_UpdateTotalBytes - downloaded) / m_smoothSpeed
                : 0;

            m_speedLabel->setText(QString::fromUtf8("%1  %2")
                .arg(formatSpeed(m_smoothSpeed))
                .arg(formatEta(remaining)));
        }
    } else if (total > 0) {
        // 还没拿到总字节数，用文件数显示
        m_totalLabel->setText(QString::fromUtf8("总进度: %1/%2 个文件").arg(done).arg(total));
        int totalPct = static_cast<int>(g_UpdateProgress * 100.0f);
        m_totalProgress->setValue(qBound(0, totalPct, 100));
    }

    // 更新当前文件标签和进度
    if (!g_UpdateCurrentFile.empty()) {
        m_currentFileLabel->setText(QString::fromUtf8("正在下载: ") + QString::fromStdString(g_UpdateCurrentFile));
        int filePct = static_cast<int>(g_UpdateCurrentFileProgress * 100.0f);
        m_currentProgress->setValue(qBound(0, filePct, 100));
    }

    // 检查下载失败状态
    static std::string lastStatus;
    if (!g_UpdateStatus.empty() && g_UpdateStatus != lastStatus) {
        lastStatus = g_UpdateStatus;

        // 失败相关状态
        if (g_UpdateStatus.find("失败") != std::string::npos ||
            g_UpdateStatus.find("错误") != std::string::npos ||
            g_UpdateStatus.find("校验") != std::string::npos) {

            m_totalLabel->setText(QString::fromUtf8("❌ %1").arg(QString::fromStdString(g_UpdateStatus)));
            m_totalLabel->setStyleSheet("font-size:13px; color:#E53935; font-weight:bold;");
            m_currentFileLabel->setText(QString::fromUtf8("请检查网络后重试。如果多次尝试仍不成功，建议前往官网直接下载最新完整软件包"));
            m_currentFileLabel->setStyleSheet("font-size:12px; color:#E53935; padding:4px;");
            m_speedLabel->setText(QString::fromUtf8("更新失败，点击取消更新关闭"));
            m_speedLabel->setStyleSheet("font-size:12px; color:#666;");
        }
    }

    // 下载完成
    if (g_UpdateReady && !m_handled) {
        m_handled = true;
        showDownloadComplete();
    }
}

void UpdateDialog::showDownloadComplete()
{
    // 将所有文件标记为完成
    for (auto it = m_fileLabels.begin(); it != m_fileLabels.end(); ++it) {
        it.value()->setText(QString::fromUtf8("✅ ") + it.key());
        it.value()->setStyleSheet("font-size:12px; color:#2ECC40; padding:6px 4px;");
    }

    m_totalProgress->setValue(100);
    m_currentProgress->setValue(100);
    m_currentFileLabel->setText(QString::fromUtf8("✅ 所有文件下载完成！"));
    m_currentFileLabel->setStyleSheet("font-size:14px; color:#33A64D; font-weight:bold;");
    m_speedLabel->setText(QString::fromUtf8("更新已准备就绪，需要重启以生效"));
    m_speedLabel->setStyleSheet("font-size:13px; color:#33A64D;");

    m_tipLabel->setVisible(true);

    m_updateBtn->setVisible(false);
    m_cancelBtn->setVisible(false);
    if (m_btnLayout1->count() > 0) {
        for (int i = 0; i < m_btnLayout1->count(); i++) {
            QLayoutItem* item = m_btnLayout1->itemAt(i);
            if (item && item->widget()) item->widget()->setVisible(false);
        }
    }

    QWidget* btnWidget2 = findChild<QWidget*>("btnWidget2");
    if (btnWidget2) btnWidget2->setVisible(true);

    m_titleLabel->setText(QString::fromUtf8("✅ 更新下载完成"));
    m_titleLabel->setStyleSheet("font-size:18px; font-weight:bold; color:#33A64D;");
}

QString UpdateDialog::formatSize(uint64_t bytes)
{
    if (bytes < 1024ULL) return QString::number(bytes) + " B";
    if (bytes < 1024ULL * 1024) return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    if (bytes < 1024ULL * 1024 * 1024) return QString::number(bytes / (1024.0 * 1024.0), 'f', 1) + " MB";
    return QString::number(bytes / (1024.0 * 1024.0 * 1024.0), 'f', 2) + " GB";
}

QString UpdateDialog::formatSpeed(float bytesPerSec)
{
    if (bytesPerSec < 1024) return QString::number(bytesPerSec, 'f', 0) + " B/s";
    if (bytesPerSec < 1024 * 1024) return QString::number(bytesPerSec / 1024.0, 'f', 1) + " KB/s";
    return QString::number(bytesPerSec / (1024.0 * 1024.0), 'f', 1) + " MB/s";
}

QString UpdateDialog::formatEta(float seconds)
{
    if (seconds < 0 || seconds > 86400) return QString::fromUtf8("");
    if (seconds < 60) return QString::fromUtf8("剩余约 %1 秒").arg((int)seconds);
    if (seconds < 3600) return QString::fromUtf8("剩余约 %1 分 %2 秒").arg((int)seconds / 60).arg((int)seconds % 60);
    return QString::fromUtf8("剩余约 %1 时 %2 分").arg((int)seconds / 3600).arg(((int)seconds % 3600) / 60);
}
