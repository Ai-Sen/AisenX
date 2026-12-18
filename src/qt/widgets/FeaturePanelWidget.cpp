#include "FeaturePanelWidget.h"
#include "HotkeyCaptureButton.h"

#include <QPainter>
#include <QGraphicsDropShadowEffect>
#include <QApplication>

FeaturePanelWidget::FeaturePanelWidget(const QString &name, const QString &description,
                                       QWidget *parent)
    : QFrame(parent)
{
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "FeaturePanelWidget { background: #FFFFFF; border: 1px solid #E8E8ED; border-radius: 8px; }"
    );

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(20, 15, 20, 15);  // ImGui WindowPadding=(20,15)
    mainLayout->setSpacing(10);  // ImGui ItemSpacing.y=10

    // --- Header row: title + toggle button ---
    auto *headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(10);

    // Title + description
    auto *textLayout = new QVBoxLayout();
    textLayout->setSpacing(2);

    // Title row: status dot + title label
    auto *titleRow = new QHBoxLayout();
    titleRow->setSpacing(6);

    m_statusDot = new QLabel();
    m_statusDot->setFixedSize(12, 12);
    m_statusDot->setStyleSheet("background: #B43232; border-radius: 6px;");
    titleRow->addWidget(m_statusDot, 0, Qt::AlignVCenter);

    m_titleLabel = new QLabel(name);
    m_titleLabel->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126; background: transparent; border: none;");
    titleRow->addWidget(m_titleLabel);

    // Title extra area (for inline widgets like toggles)
    m_titleExtraArea = new QWidget();
    m_titleExtraArea->setStyleSheet("background: transparent;");
    titleRow->addWidget(m_titleExtraArea);
    titleRow->addStretch();
    textLayout->addLayout(titleRow);

    m_descLabel = new QLabel(description);
    m_descLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent; border: none;");
    m_descLabel->setWordWrap(true);
    if (description.isEmpty()) {
        m_descLabel->setVisible(false);
    } else {
        textLayout->addWidget(m_descLabel);
    }

    headerLayout->addLayout(textLayout, 1);

    // Right side: enable/disable + expand button
    auto *rightLayout = new QVBoxLayout();
    rightLayout->setSpacing(4);

    m_toggleBtn = new QPushButton(QString::fromUtf8("已启用"));
    m_toggleBtn->setObjectName("primary");
    m_toggleBtn->setFixedSize(80, 28);  // ImGui: Button(btnText, ImVec2(80, 0))
    m_toggleBtn->setStyleSheet(
        "QPushButton { background: #29B366; color: white; border: none; border-radius: 7px; "
        "font-size: 16px; font-weight: 600; }"
        "QPushButton:hover { background: #2BB86A; }"
    );
    rightLayout->addWidget(m_toggleBtn, 0, Qt::AlignRight);

    // Expand text — ImGui: always ACCENT color, g_FontLarge=20px
    m_expandBtn = new QPushButton(QString::fromUtf8("展开配置 ▼"));
    m_expandBtn->setStyleSheet(
        "QPushButton { background: transparent; color: #4D73F2; border: none; font-size: 16px; "
        "padding: 2px 6px; }"
        "QPushButton:hover { color: #7394FF; }"
    );
    rightLayout->addWidget(m_expandBtn, 0, Qt::AlignRight);

    headerLayout->addLayout(rightLayout);

    mainLayout->addLayout(headerLayout);

    // --- Expandable area ---
    m_expandableArea = new QWidget();
    m_expandableArea->setStyleSheet("background: transparent; border: none;");
    m_expandableArea->setMaximumHeight(0);
    m_expandableArea->setVisible(false);

    auto *expandLayout = new QVBoxLayout(m_expandableArea);
    expandLayout->setContentsMargins(18, 8, 0, 4);
    expandLayout->setSpacing(10);  // ImGui ItemSpacing.y=10

    // Hotkey row
    auto *hotkeyLayout = new QHBoxLayout();
    hotkeyLayout->setSpacing(10);
    auto *hotkeyLabel = new QLabel(QString::fromUtf8("快捷键:"));
    hotkeyLabel->setStyleSheet("font-size: 16px; color: #666673; background: transparent; border: none;");
    hotkeyLayout->addWidget(hotkeyLabel);
    m_hotkeyBtn = new HotkeyCaptureButton();
    m_hotkeyBtn->setHotkeyName(QString());
    hotkeyLayout->addWidget(m_hotkeyBtn);
    hotkeyLayout->addStretch();
    expandLayout->addLayout(hotkeyLayout);

    // Forward hotkey capture signal
    connect(m_hotkeyBtn, &HotkeyCaptureButton::hotkeyCaptured, this, &FeaturePanelWidget::hotkeyCaptured);

    // Content area for extra widgets
    m_contentArea = new QWidget();
    m_contentArea->setStyleSheet("background: transparent;");
    expandLayout->addWidget(m_contentArea);

    mainLayout->addWidget(m_expandableArea);

    // --- Connections ---
    connect(m_toggleBtn, &QPushButton::clicked, this, [this]() {
        bool newState = !m_enabled;
        setEnabled(newState);
        emit enabledChanged(newState);
    });

    connect(m_expandBtn, &QPushButton::clicked, this, &FeaturePanelWidget::toggleExpand);

    // Animation
    m_expandAnim = new QPropertyAnimation(m_expandableArea, "maximumHeight", this);
    m_expandAnim->setDuration(200);
    m_expandAnim->setEasingCurve(QEasingCurve::OutCubic);
}

void FeaturePanelWidget::setEnabled(bool enabled)
{
    m_enabled = enabled;
    if (enabled) {
        m_toggleBtn->setText(QString::fromUtf8("已启用"));
        m_toggleBtn->setStyleSheet(
            "QPushButton { background: #29B366; color: white; border: none; border-radius: 7px; "
            "font-size: 16px; font-weight: 600; }"
            "QPushButton:hover { background: #2BB86A; }"
        );
    } else {
        m_toggleBtn->setText(QString::fromUtf8("已禁用"));
        m_toggleBtn->setStyleSheet(
            "QPushButton { background: #E64040; color: white; border: none; border-radius: 7px; "
            "font-size: 16px; font-weight: 600; }"
            "QPushButton:hover { background: #FF5050; }"
        );
    }
    // Update status dot based on current enabled + running state
    updateStatusDot();
    update();
}

void FeaturePanelWidget::setRunning(bool running)
{
    m_running = running;
    updateStatusDot();
    update();
}

void FeaturePanelWidget::updateStatusDot()
{
    if (!m_statusDot) return;
    if (!m_enabled) {
        m_statusDot->setStyleSheet("background: #A0A0B0; border-radius: 6px;"); // Gray
    } else if (m_running) {
        m_statusDot->setStyleSheet("background: #2ECC40; border-radius: 6px;"); // Green
    } else {
        m_statusDot->setStyleSheet("background: #4D73F2; border-radius: 6px;"); // Blue
    }
}

void FeaturePanelWidget::setLocked(bool locked)
{
    m_locked = locked;
    if (locked) {
        m_toggleBtn->setText(QString::fromUtf8("未启用"));
        m_toggleBtn->setStyleSheet(
            "QPushButton { background: #F0F0F8; color: #8C8C99; border: none; border-radius: 7px; "
            "font-size: 16px; }"
        );
        m_toggleBtn->setEnabled(false);
    }
}

void FeaturePanelWidget::setHotkeyName(const QString &hotkeyName)
{
    if (m_hotkeyBtn) m_hotkeyBtn->setHotkeyName(hotkeyName);
}

void FeaturePanelWidget::setTargetHotkey(Hotkey *target)
{
    if (m_hotkeyBtn) m_hotkeyBtn->setTargetHotkey(target);
}

void FeaturePanelWidget::toggleExpand()
{
    m_expanded = !m_expanded;
    m_expandBtn->setText(m_expanded
        ? QString::fromUtf8("收起配置 ▲")
        : QString::fromUtf8("展开配置 ▼"));

    m_expandableArea->setVisible(true);
    m_expandAnim->stop();

    if (m_expanded) {
        // Calculate proper height by temporarily showing the widget
        m_expandableArea->setMaximumHeight(QWIDGETSIZE_MAX);
        m_expandableArea->show();
        QApplication::processEvents(); // Force layout calculation
        int targetHeight = m_expandableArea->sizeHint().height();
        m_expandAnim->setStartValue(0);
        m_expandAnim->setEndValue(targetHeight);
    } else {
        m_expandAnim->setStartValue(m_expandableArea->height());
        m_expandAnim->setEndValue(0);
    }
    m_expandAnim->start();

    emit expandToggled(m_expanded);
}

void FeaturePanelWidget::updateExpandHeight()
{
    if (!m_expanded) return;
    m_expandAnim->stop();
    m_expandableArea->setMaximumHeight(QWIDGETSIZE_MAX);
    m_expandableArea->show();
    QApplication::processEvents();
    int targetHeight = m_expandableArea->sizeHint().height();
    m_expandAnim->setStartValue(m_expandableArea->height());
    m_expandAnim->setEndValue(targetHeight);
    m_expandAnim->start();
}

void FeaturePanelWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
}
