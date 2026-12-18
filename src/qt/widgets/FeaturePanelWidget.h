#pragma once

#include <QFrame>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <functional>

class HotkeyCaptureButton;
struct Hotkey;

// Collapsible feature card widget (replaces RenderFeaturePanel/EndFeaturePanel)
class FeaturePanelWidget : public QFrame
{
    Q_OBJECT

public:
    explicit FeaturePanelWidget(const QString &name, const QString &description,
                                QWidget *parent = nullptr);

    void setEnabled(bool enabled);
    void setRunning(bool running);
    void setLocked(bool locked);
    void setHotkeyName(const QString &hotkeyName);
    void setTargetHotkey(Hotkey *target);

    // Get the content area for adding custom widgets
    QWidget *contentArea() const { return m_contentArea; }
    QWidget *titleExtraArea() const { return m_titleExtraArea; }

    bool isExpanded() const { return m_expanded; }

    // Force update expand area height (call after changing child visibility)
    void updateExpandHeight();

signals:
    void enabledChanged(bool enabled);
    void expandToggled(bool expanded);
    void hotkeyCaptured(const QString &keyName);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void toggleExpand();
    void updateExpandAnimation();
    void updateStatusDot();

    bool m_expanded = false;
    bool m_enabled = false;
    bool m_running = false;
    bool m_locked = false;

    QLabel *m_titleLabel = nullptr;
    QLabel *m_descLabel = nullptr;
    QLabel *m_statusDot = nullptr;
    QPushButton *m_toggleBtn = nullptr;
    QPushButton *m_expandBtn = nullptr;
    HotkeyCaptureButton *m_hotkeyBtn = nullptr;
    QWidget *m_titleExtraArea = nullptr;
    QWidget *m_expandableArea = nullptr;
    QWidget *m_contentArea = nullptr;
    QPropertyAnimation *m_expandAnim = nullptr;
};
