#pragma once

#include <QWidget>
#include <QPoint>

// Fullscreen overlay for region capture / point pick
class OverlayWidget : public QWidget
{
    Q_OBJECT
public:
    enum Mode { RegionCapture, PointPick };

    explicit OverlayWidget(Mode mode, QWidget *parent = nullptr);

    // Output results
    QRect selectedRegion() const { return m_region; }
    QPoint pickedPoint() const { return m_pickPoint; }
    bool confirmed() const { return m_confirmed; }

    // For region capture: set output pointers for template path
    void setTemplatePath(const QString &path) { m_templatePath = path; }

signals:
    void finished(bool confirmed);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void finish(bool confirm);

    Mode m_mode;
    bool m_confirmed = false;
    bool m_dragging = false;
    QPoint m_startPoint;
    QPoint m_endPoint;
    QPoint m_currentMouse;
    QRect m_region;
    QPoint m_pickPoint;
    QString m_templatePath;

    // Confirm/cancel button hit areas
    QRect m_confirmBtnRect;
    QRect m_cancelBtnRect;
};
