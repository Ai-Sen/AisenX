#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>

class QSpinBox;

// Labeled spinbox with +/- buttons for delay values
class DelaySliderWidget : public QWidget
{
    Q_OBJECT
public:
    explicit DelaySliderWidget(const QString &label, int value = 0,
                               int minVal = 0, int maxVal = 10000,
                               const QString &unit = "ms", int step = 10,
                               QWidget *parent = nullptr);

    int value() const;
    void setValue(int val);

signals:
    void valueChanged(int value);

private slots:
    void onValueChanged(int val);
    void onMinusClicked();
    void onPlusClicked();

private:
    QLabel *m_label = nullptr;
    QPushButton *m_minusBtn = nullptr;
    QSpinBox *m_spinBox = nullptr;
    QPushButton *m_plusBtn = nullptr;
    bool m_updating = false;
    int m_step = 10;
};
