#pragma once

#include <QWidget>
#include <QLabel>
#include <QVBoxLayout>

// Base page widget with title label
class PageWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PageWidget(const QString &title, QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setObjectName("contentArea");
        setAttribute(Qt::WA_StyledBackground, true);

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(24, 20, 24, 20);

        auto *titleLabel = new QLabel(title);
        titleLabel->setStyleSheet("font-size: 16px; font-weight: 600; color: #212126;");
        layout->addWidget(titleLabel);

        // Content area for subclasses
        m_contentArea = new QWidget();
        layout->addWidget(m_contentArea, 1);
    }

protected:
    QWidget *contentArea() const { return m_contentArea; }

private:
    QWidget *m_contentArea;
};
