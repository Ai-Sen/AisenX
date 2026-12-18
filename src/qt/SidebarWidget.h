#pragma once

#include <QWidget>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>

class SidebarButton : public QPushButton
{
    Q_OBJECT
public:
    explicit SidebarButton(int pageId, const QString &text, QWidget *parent = nullptr);
    int pageId() const { return m_pageId; }
    void setActive(bool active);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_pageId;
    bool m_active = false;
    bool m_expanded = false;
    friend class SidebarWidget;
};

class SidebarWidget : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(int animWidth READ animWidth WRITE setAnimWidth)

public:
    explicit SidebarWidget(QWidget *parent = nullptr);

    int animWidth() const { return m_animWidth; }
    void setAnimWidth(int w);

    void setSelectedPage(int pageId);
    int selectedPage() const { return m_selectedPage; }

    void drawIcon(QPainter &p, int pageId, const QRect &rect, bool active);

signals:
    void pageSelected(int pageId);

protected:
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void startAnimation(int targetWidth);

    static constexpr int COLLAPSED_WIDTH = 64;
    static constexpr int EXPANDED_WIDTH = 140;
    static constexpr int TITLE_BAR_H = 48;

    int m_animWidth = COLLAPSED_WIDTH;
    int m_selectedPage = 0;
    QPropertyAnimation *m_animation = nullptr;
    QVBoxLayout *m_layout = nullptr;
    QVector<SidebarButton*> m_buttons;
};
