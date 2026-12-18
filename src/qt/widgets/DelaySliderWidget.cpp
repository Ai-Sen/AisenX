#include "DelaySliderWidget.h"

#include <QHBoxLayout>
#include <QSpinBox>

DelaySliderWidget::DelaySliderWidget(const QString &label, int value,
                                     int minVal, int maxVal, const QString &unit,
                                     int step, QWidget *parent)
    : QWidget(parent), m_updating(false), m_step(step)
{
    setStyleSheet("background: transparent;");

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    // Label
    m_label = new QLabel(label);
    m_label->setStyleSheet("font-size: 16px; color: #666673; background: transparent;");
    layout->addWidget(m_label);

    // Minus button
    m_minusBtn = new QPushButton(QString::fromUtf8("−"));
    m_minusBtn->setFixedSize(28, 28);
    m_minusBtn->setCursor(Qt::PointingHandCursor);
    m_minusBtn->setStyleSheet(
        "QPushButton { background: #E0E0E8; color: #212126; border: none; "
        "border-radius: 4px; font-size: 16px; font-weight: 600; }"
        "QPushButton:hover { background: #D0D0D8; }"
        "QPushButton:pressed { background: #C0C0C8; }"
    );
    connect(m_minusBtn, &QPushButton::clicked, this, &DelaySliderWidget::onMinusClicked);
    layout->addWidget(m_minusBtn);

    // SpinBox
    m_spinBox = new QSpinBox();
    m_spinBox->setRange(minVal, maxVal);
    m_spinBox->setValue(value);
    m_spinBox->setFixedWidth(80);
    m_spinBox->setStyleSheet(
        "QSpinBox { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 4px 8px; font-size: 16px; color: #212126; }"
        "QSpinBox:focus { border-color: #4D73F2; }"
    );
    // Remove up/down arrows from spinbox
    m_spinBox->setButtonSymbols(QAbstractSpinBox::NoButtons);
    connect(m_spinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, &DelaySliderWidget::onValueChanged);
    layout->addWidget(m_spinBox);

    // Plus button
    m_plusBtn = new QPushButton(QString::fromUtf8("+"));
    m_plusBtn->setFixedSize(28, 28);
    m_plusBtn->setCursor(Qt::PointingHandCursor);
    m_plusBtn->setStyleSheet(
        "QPushButton { background: #E0E0E8; color: #212126; border: none; "
        "border-radius: 4px; font-size: 16px; font-weight: 600; }"
        "QPushButton:hover { background: #D0D0D8; }"
        "QPushButton:pressed { background: #C0C0C8; }"
    );
    connect(m_plusBtn, &QPushButton::clicked, this, &DelaySliderWidget::onPlusClicked);
    layout->addWidget(m_plusBtn);

    // Unit label (only show if unit is not empty)
    if (!unit.isEmpty()) {
        auto *unitLabel = new QLabel(unit);
        unitLabel->setStyleSheet("font-size: 13px; color: #8C8C99; background: transparent;");
        layout->addWidget(unitLabel);
    }

    layout->addStretch();
}

void DelaySliderWidget::onValueChanged(int val)
{
    if (m_updating) return;
    emit valueChanged(val);
}

void DelaySliderWidget::onMinusClicked()
{
    int val = m_spinBox->value() - m_step;
    if (val < m_spinBox->minimum()) val = m_spinBox->minimum();
    m_spinBox->setValue(val);
}

void DelaySliderWidget::onPlusClicked()
{
    int val = m_spinBox->value() + m_step;
    if (val > m_spinBox->maximum()) val = m_spinBox->maximum();
    m_spinBox->setValue(val);
}

int DelaySliderWidget::value() const
{
    return m_spinBox->value();
}

void DelaySliderWidget::setValue(int val)
{
    m_updating = true;
    m_spinBox->setValue(val);
    m_updating = false;
}
