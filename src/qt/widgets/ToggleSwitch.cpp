#include "ToggleSwitch.h"

#include <QPainter>
#include <QMouseEvent>

ToggleSwitch::ToggleSwitch(QWidget *parent)
    : QAbstractButton(parent)
{
    setCheckable(false);
    setFixedSize(44, 20);  // ImGui: toggleW=44, toggleH=20
    setCursor(Qt::PointingHandCursor);
}

void ToggleSwitch::setCheckedState(bool checked)
{
    m_checked = checked;
    update();
}

void ToggleSwitch::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    int toggleW = width();   // 44
    int toggleH = height();  // 20

    // Track — ImGui: pill shape with rounding = toggleH * 0.5
    QColor trackColor = m_checked
        ? QColor(46, 160, 67)    // ImGui IM_COL32(46,160,67) = green
        : QColor(180, 50, 50);   // ImGui IM_COL32(180,50,50) = red
    p.setBrush(trackColor);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(0, 0, toggleW, toggleH, toggleH / 2, toggleH / 2);

    // Knob — ImGui: radius = toggleH * 0.4 = 8, inset = 3px
    int knobDiam = toggleH - 6;  // 14px diameter (3px inset each side)
    int knobX = m_checked ? (toggleW - knobDiam - 3) : 3;
    p.setBrush(QColor(255, 255, 255));
    p.drawEllipse(knobX, 3, knobDiam, knobDiam);

    // Text label — ImGui draws "on"/"off" inside
    p.setPen(QColor(255, 255, 255));
    QFont f = font();
    f.setPixelSize(10);
    p.setFont(f);
    if (m_checked) {
        p.drawText(0, 0, toggleW - knobDiam / 2, toggleH, Qt::AlignCenter, "on");
    } else {
        p.drawText(knobDiam / 2, 0, toggleW - knobDiam / 2, toggleH, Qt::AlignCenter, "off");
    }
}

void ToggleSwitch::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_checked = !m_checked;
        update();
        emit toggled(m_checked);
    }
}

void ToggleSwitch::mouseReleaseEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
}
