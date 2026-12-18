#include "HardwareCheckDialog.h"
#include "globals_qt.h"
#include "stm32_io.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QApplication>
#include <QIcon>
#include <QFile>
#include <QDir>
#include <QCloseEvent>
#include <QTimer>

HardwareCheckDialog::HardwareCheckDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QString::fromUtf8("AisenX - 硬件检测"));
    setFixedSize(400, 220);
    // Allow close button (X) on the title bar
    setWindowFlags(Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint);

    // Set window icon - 优先使用嵌入资源
    QIcon icon(":/icon_enabled.ico");
    if (icon.isNull()) {
        QStringList searchPaths;
        searchPaths << QCoreApplication::applicationDirPath()
                    << QCoreApplication::applicationDirPath() + "/.."
                    << QDir::currentPath();

        for (const QString &dir : searchPaths) {
            QString iconPath = dir + "/icon.ico";
            if (QFile::exists(iconPath)) {
                icon = QIcon(iconPath);
                break;
            }
        }
    }
    setWindowIcon(icon);

    setupUi();

    m_checkTimer = new QTimer(this);
    connect(m_checkTimer, &QTimer::timeout, this, &HardwareCheckDialog::checkHardware);
    m_checkTimer->start(500);
}

void HardwareCheckDialog::closeEvent(QCloseEvent *event)
{
    // User clicked X button or closed from taskbar
    m_userCancelled = true;
    m_checkTimer->stop();
    event->accept();
}

void HardwareCheckDialog::reject()
{
    // ESC key or close
    m_userCancelled = true;
    m_checkTimer->stop();
    QDialog::reject();
}

void HardwareCheckDialog::setupUi()
{
    setStyleSheet(
        "QDialog { background: #FFFFFF; }"
        "QLabel { font-size: 16px; color: #212126; background: transparent; }"
    );

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(40, 30, 40, 30);
    mainLayout->setSpacing(20);

    auto *titleLabel = new QLabel(QString::fromUtf8("正在检测AisenX配套HID硬件..."));
    titleLabel->setStyleSheet("font-size: 22px; font-weight: 600; color: #212126; background: transparent;");
    titleLabel->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(titleLabel);

    auto *statusLayout = new QHBoxLayout();
    statusLayout->setAlignment(Qt::AlignCenter);

    m_dotLabel = new QLabel();
    m_dotLabel->setFixedSize(16, 16);
    m_dotLabel->setStyleSheet("background: #E64040; border-radius: 8px;");
    statusLayout->addWidget(m_dotLabel);

    m_statusLabel = new QLabel(QString::fromUtf8("未检测到AisenX配套HID硬件"));
    m_statusLabel->setStyleSheet("font-size: 18px; color: #E64040; background: transparent;");
    statusLayout->addWidget(m_statusLabel);

    mainLayout->addLayout(statusLayout);

    auto *hintLabel = new QLabel(QString::fromUtf8("请将AisenX配套HID硬件插入USB接口\n软件将自动检测并进入主界面"));
    hintLabel->setStyleSheet("font-size: 14px; color: #8C8C99; background: transparent;");
    hintLabel->setAlignment(Qt::AlignCenter);
    hintLabel->setWordWrap(true);
    mainLayout->addWidget(hintLabel);

    mainLayout->addStretch();

}
void HardwareCheckDialog::checkHardware()
{
    m_hardwareDetected = CheckSTM32Hardware();

    if (m_hardwareDetected) {
        m_dotLabel->setStyleSheet("background: #2ECC40; border-radius: 8px;");
        m_statusLabel->setText(QString::fromUtf8("已检测到AisenX配套HID硬件"));
        m_statusLabel->setStyleSheet("font-size: 18px; color: #2ECC40; background: transparent;");

        m_checkTimer->stop();
        // 延迟1.5秒后关闭，让用户看到检测成功
        QTimer::singleShot(1500, this, &HardwareCheckDialog::accept);
    } else {
        m_dotCount = (m_dotCount + 1) % 4;
        QString dots(m_dotCount, '.');
        m_statusLabel->setText(QString::fromUtf8("未检测到AisenX配套HID硬件") + dots);
    }
}
