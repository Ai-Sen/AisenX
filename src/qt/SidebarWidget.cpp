#include "SidebarWidget.h"
#include <QPainter>
#include <QPainterPath>
#include <QEnterEvent>
#include <QResizeEvent>
#include <QtMath>

// ============================================================
// SidebarButton
// ============================================================

SidebarButton::SidebarButton(int pageId, const QString &text, QWidget *parent)
    : QPushButton(parent), m_pageId(pageId)
{
    setText(text);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void SidebarButton::setActive(bool active)
{
    if (m_active != active) {
        m_active = active;
        update();
    }
}

void SidebarButton::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // Background
    if (m_active) {
        p.fillRect(rect(), QColor(77, 115, 242, 20));
        // Left accent bar
        p.fillRect(0, height() * 0.25, 3, height() * 0.5, QColor(77, 115, 242));
    } else if (underMouse()) {
        p.fillRect(rect(), QColor(0, 0, 0, 10));
    }

    bool expanded = m_expanded;
    int centerX = width() / 2;
    int iconY = height() * 0.42;  // ImGui: centered vertically
    int iconSize = 28;

    // Draw icon
    QColor iconColor = m_active ? QColor(77, 115, 242) : QColor(102, 102, 115);
    QRect iconRect(centerX - iconSize / 2, iconY, iconSize, iconSize);
    SidebarWidget *sidebar = qobject_cast<SidebarWidget*>(parentWidget());
    if (sidebar) {
        sidebar->drawIcon(p, m_pageId, iconRect, m_active);
    }

    // Draw text (fades in when expanded)
    if (expanded) {
        QColor textColor = m_active ? QColor(77, 115, 242) : QColor(102, 102, 115);
        p.setPen(textColor);
        QFont f = font();
        f.setPixelSize(20);  // Font size 20px
        if (m_active) f.setBold(true);
        p.setFont(f);
        QRect textRect(0, height() * 0.58 + 15, width(), height() * 0.35);  // Move down 15px
        p.drawText(textRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, text());
    }
}

// ============================================================
// SidebarWidget
// ============================================================

SidebarWidget::SidebarWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("sidebar");
    setFixedWidth(COLLAPSED_WIDTH);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Create nav buttons
    struct NavItem { int id; QString label; };
    NavItem items[] = {
        {0, QString::fromUtf8("首页")},
        {1, QString::fromUtf8("跑图协助")},
        {2, QString::fromUtf8("自动化")},
        {3, QString::fromUtf8("脚本")},
        {6, QString::fromUtf8("自动跑图")},
        {5, QString::fromUtf8("设置")}
    };

    m_layout->addStretch(1);

    for (const auto &item : items) {
        auto *btn = new SidebarButton(item.id, item.label, this);
        btn->m_expanded = false;
        m_buttons.append(btn);
        m_layout->addWidget(btn, 1);

        connect(btn, &QPushButton::clicked, this, [this, id = item.id]() {
            setSelectedPage(id);
            emit pageSelected(id);
        });
    }

    m_layout->addStretch(1);

    // Animation
    m_animation = new QPropertyAnimation(this, "animWidth", this);
    m_animation->setDuration(200);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);

    // Default select home page
    setSelectedPage(0);
}

void SidebarWidget::setAnimWidth(int w)
{
    m_animWidth = w;
    setFixedWidth(w);
    bool expanded = (w > (COLLAPSED_WIDTH + EXPANDED_WIDTH) / 2);
    for (auto *btn : m_buttons) {
        btn->m_expanded = expanded;
        btn->update();
    }
}

void SidebarWidget::setSelectedPage(int pageId)
{
    m_selectedPage = pageId;
    for (auto *btn : m_buttons) {
        btn->setActive(btn->pageId() == pageId);
    }
}

void SidebarWidget::enterEvent(QEnterEvent *event)
{
    Q_UNUSED(event);
    startAnimation(EXPANDED_WIDTH);
}

void SidebarWidget::leaveEvent(QEvent *event)
{
    Q_UNUSED(event);
    startAnimation(COLLAPSED_WIDTH);
}

void SidebarWidget::startAnimation(int targetWidth)
{
    m_animation->stop();
    m_animation->setStartValue(m_animWidth);
    m_animation->setEndValue(targetWidth);
    m_animation->start();
}

void SidebarWidget::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);
}

void SidebarWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
}

void SidebarWidget::drawIcon(QPainter &p, int pageId, const QRect &rect, bool active)
{
    QColor col = active ? QColor(77, 115, 242) : QColor(102, 102, 115);
    p.setPen(QPen(col, 2.0));
    p.setBrush(Qt::NoBrush);

    float cx = rect.center().x();
    float cy = rect.center().y();
    float s = qMin(rect.width(), rect.height());

    switch (pageId) {
    case 0: { // Home — circle + triangle + rect
        float r = s * 0.42f;
        p.drawEllipse(QPointF(cx, cy), r, r);
        float hr = r * 0.48f;
        QPainterPath tri;
        tri.moveTo(cx, cy - hr * 0.5f);
        tri.lineTo(cx - hr, cy + hr * 0.3f);
        tri.lineTo(cx + hr, cy + hr * 0.3f);
        tri.closeSubpath();
        p.drawPath(tri);
        p.drawRect(QRectF(cx - hr * 0.45, cy + hr * 0.3, hr * 0.9, hr * 0.7));
        break;
    }
    case 1: { // Sliders — 3 lines + dots
        float w = s * 0.38f;
        float gap = s * 0.24f;
        float dotR = s * 0.1f;
        for (int i = -1; i <= 1; i++) {
            float y = cy + i * gap;
            p.drawLine(QPointF(cx - w, y), QPointF(cx + w, y));
        }
        p.setBrush(col);
        p.drawEllipse(QPointF(cx - w * 0.2f, cy - gap), dotR, dotR);
        p.drawEllipse(QPointF(cx + w * 0.5f, cy), dotR, dotR);
        p.drawEllipse(QPointF(cx - w * 0.5f, cy + gap), dotR, dotR);
        break;
    }
    case 2: { // Robot — antenna + head + body
        float aLen = s * 0.18f;
        p.drawLine(QPointF(cx, cy - s * 0.15f), QPointF(cx, cy - s * 0.15f - aLen));
        p.setBrush(col);
        p.drawEllipse(QPointF(cx, cy - s * 0.15f - aLen), s * 0.05f, s * 0.05f);
        p.setBrush(Qt::NoBrush);
        float hw = s * 0.25f, hh = s * 0.18f;
        float hTop = cy - s * 0.15f;
        p.drawRoundedRect(QRectF(cx - hw, hTop, hw * 2, hh * 2), 3, 3);
        float eyeR = s * 0.04f;
        p.setBrush(col);
        p.drawEllipse(QPointF(cx - hw * 0.45f, hTop + hh * 0.7f), eyeR, eyeR);
        p.drawEllipse(QPointF(cx + hw * 0.45f, hTop + hh * 0.7f), eyeR, eyeR);
        p.setBrush(Qt::NoBrush);
        float bTop = hTop + hh * 2 + s * 0.06f;
        float bw = s * 0.30f, bh = s * 0.22f;
        p.drawRect(QRectF(cx - bw, bTop, bw * 2, bh));
        p.drawLine(QPointF(cx - bw, bTop + s * 0.05f), QPointF(cx - bw - s * 0.10f, bTop + bh * 0.6f));
        p.drawLine(QPointF(cx + bw, bTop + s * 0.05f), QPointF(cx + bw + s * 0.10f, bTop + bh * 0.6f));
        break;
    }
    case 3: { // Script — document with lines
        float w = s * 0.28f, h = s * 0.4f;
        p.drawRoundedRect(QRectF(cx - w, cy - h, w * 2, h * 2), 2, 2);
        for (int i = 0; i < 3; i++) {
            float y = cy - h * 0.55f + i * h * 0.45f;
            p.drawLine(QPointF(cx - w * 0.6f, y), QPointF(cx + w * 0.6f, y));
        }
        break;
    }
    case 5: { // Settings — gear
        float r = s * 0.35f;
        float toothR = r * 1.2f;
        int numTeeth = 8;
        QPolygonF gear;
        for (int i = 0; i < numTeeth; i++) {
            float a = i * 2 * M_PI / numTeeth;
            gear << QPointF(cx + cosf(a) * r, cy + sinf(a) * r);
            gear << QPointF(cx + cosf(a + 0.4f / r) * toothR, cy + sinf(a + 0.4f / r) * toothR);
        }
        p.drawPolygon(gear);
        p.drawEllipse(QPointF(cx, cy), r * 0.55f, r * 0.55f);
        break;
    }
    case 6: { // 自动跑图 — map with route
        float w = s * 0.36f, h = s * 0.4f;
        // Map outline
        p.drawRoundedRect(QRectF(cx - w, cy - h, w * 2, h * 2), 2, 2);
        // Route line
        QPainterPath route;
        route.moveTo(cx - w * 0.5f, cy + h * 0.4f);
        route.lineTo(cx - w * 0.1f, cy - h * 0.2f);
        route.lineTo(cx + w * 0.3f, cy + h * 0.1f);
        route.lineTo(cx + w * 0.6f, cy - h * 0.5f);
        p.drawPath(route);
        // Dots on route
        p.setBrush(col);
        p.drawEllipse(QPointF(cx - w * 0.5f, cy + h * 0.4f), s * 0.05f, s * 0.05f);
        p.drawEllipse(QPointF(cx + w * 0.6f, cy - h * 0.5f), s * 0.05f, s * 0.05f);
        break;
    }
    }
}
