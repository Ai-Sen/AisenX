#include "CustomSpinBox.h"

#include <QHBoxLayout>
#include <QIntValidator>
#include <QApplication>

CustomSpinBox::CustomSpinBox(int value, int minVal, int maxVal, QWidget *parent)
    : QWidget(parent), m_value(value), m_min(minVal), m_max(maxVal)
{
    setFixedHeight(28);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Minus button
    m_minusBtn = new QPushButton(QString::fromUtf8("−"));
    m_minusBtn->setFixedSize(24, 28);
    m_minusBtn->setCursor(Qt::PointingHandCursor);
    m_minusBtn->setObjectName("spinMinus");
    m_minusBtn->setStyleSheet(
        "QPushButton#spinMinus { background: #E0E0E8; border: none; "
        "border-radius: 4px; font-size: 16px; font-weight: 600; color: #212126; padding: 0; }"
        "QPushButton#spinMinus:hover { background: #D0D0D8; }"
        "QPushButton#spinMinus:pressed { background: #C0C0C8; }"
    );
    layout->addWidget(m_minusBtn);

    // Line edit
    m_edit = new QLineEdit(QString::number(m_value));
    m_edit->setFixedHeight(28);
    m_edit->setAlignment(Qt::AlignCenter);
    m_edit->setValidator(new QIntValidator(m_min, m_max, this));
    m_edit->setStyleSheet(
        "QLineEdit { background: #F0F0F5; border: 2px solid #C0C0C8; border-radius: 5px; "
        "padding: 4px 8px; color: #212126; font-size: 16px; }"
        "QLineEdit:focus { border-color: #4D73F2; }"
    );
    layout->addWidget(m_edit, 1);

    // Plus button
    m_plusBtn = new QPushButton(QString::fromUtf8("+"));
    m_plusBtn->setFixedSize(24, 28);
    m_plusBtn->setCursor(Qt::PointingHandCursor);
    m_plusBtn->setObjectName("spinPlus");
    m_plusBtn->setStyleSheet(
        "QPushButton#spinPlus { background: #E0E0E8; border: none; "
        "border-radius: 4px; font-size: 16px; font-weight: 600; color: #212126; padding: 0; }"
        "QPushButton#spinPlus:hover { background: #D0D0D8; }"
        "QPushButton#spinPlus:pressed { background: #C0C0C8; }"
    );
    layout->addWidget(m_plusBtn);

    // Connections — Shift 加速 ×10（与 ImGui 一致）
    connect(m_minusBtn, &QPushButton::clicked, this, [this]() {
        int step = (QApplication::queryKeyboardModifiers() & Qt::ShiftModifier) ? 10 : 1;
        setValue(m_value - step);
    });

    connect(m_plusBtn, &QPushButton::clicked, this, [this]() {
        int step = (QApplication::queryKeyboardModifiers() & Qt::ShiftModifier) ? 10 : 1;
        setValue(m_value + step);
    });

    connect(m_edit, &QLineEdit::editingFinished, this, [this]() {
        bool ok;
        int val = m_edit->text().toInt(&ok);
        if (ok) setValue(val);
        else updateDisplay(); // revert
    });
}

void CustomSpinBox::setValue(int val)
{
    int old = m_value;
    m_value = qBound(m_min, val, m_max);
    if (m_value != old) {
        updateDisplay();
        emit valueChanged(m_value);
    }
}

void CustomSpinBox::setRange(int min, int max)
{
    m_min = min;
    m_max = max;
    m_edit->setValidator(new QIntValidator(m_min, m_max, this));
    clampValue();
}

void CustomSpinBox::updateDisplay()
{
    m_edit->setText(QString::number(m_value));
}

void CustomSpinBox::clampValue()
{
    m_value = qBound(m_min, m_value, m_max);
    updateDisplay();
}
