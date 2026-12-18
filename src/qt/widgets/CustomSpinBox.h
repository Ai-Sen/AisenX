#pragma once

#include <QWidget>
#include <QLineEdit>
#include <QPushButton>

class CustomSpinBox : public QWidget
{
    Q_OBJECT
public:
    explicit CustomSpinBox(int value = 0, int minVal = 0, int maxVal = 10000,
                           QWidget *parent = nullptr);

    int value() const { return m_value; }
    void setValue(int val);
    void setRange(int min, int max);

signals:
    void valueChanged(int value);

private:
    void updateDisplay();
    void clampValue();

    QLineEdit *m_edit = nullptr;
    QPushButton *m_minusBtn = nullptr;
    QPushButton *m_plusBtn = nullptr;
    int m_value = 0;
    int m_min = 0;
    int m_max = 10000;
};
