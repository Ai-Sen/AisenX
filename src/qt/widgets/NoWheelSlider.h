#pragma once

#include <QSlider>
#include <QWheelEvent>
#include <QScrollArea>
#include <QScrollBar>

// Event filter that blocks wheel events on sliders but forwards to parent scroll area
class NoWheelFilter : public QObject
{
    Q_OBJECT
public:
    explicit NoWheelFilter(QObject *parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() == QEvent::Wheel) {
            QWidget *widget = qobject_cast<QWidget*>(obj);
            if (widget) {
                QWidget *parent = widget->parentWidget();
                while (parent) {
                    QScrollArea *scrollArea = qobject_cast<QScrollArea*>(parent);
                    if (scrollArea && scrollArea->verticalScrollBar()) {
                        QCoreApplication::sendEvent(scrollArea->verticalScrollBar(), event);
                        return true;
                    }
                    parent = parent->parentWidget();
                }
            }
            return true;
        }
        return QObject::eventFilter(obj, event);
    }
};
