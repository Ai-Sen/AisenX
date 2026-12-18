#pragma once

#include <QWidget>
#include <QPoint>

class QPushButton;

// Full-screen overlay for picking screen coordinates
// Two-click flow: first click places marker, then confirm/cancel buttons appear
// (replaces ImGui's StartOverlayPick)
class CoordPickOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit CoordPickOverlay(QWidget *parent = nullptr);

    // Set the main window to minimize/restore
    void setMainWindow(QWidget *mainWin) { m_mainWindow = mainWin; }
    // Set the editor window to minimize/restore alongside main window
    void setEditorWindow(QWidget *editor) { m_editorWindow = editor; }

    // Start picking mode
    void startPick();

signals:
    // Emitted when user confirms a position
    void positionPicked(int x, int y);
    // Emitted when user cancels (ESC or cancel button)
    void pickCancelled();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void confirmPick();
    void cancelPick();

    QPoint m_cursorPos;
    QWidget *m_mainWindow = nullptr;
    QWidget *m_editorWindow = nullptr;

    // Two-click state
    bool m_markerPlaced = false;   // true after first click
    QPoint m_markerPos;            // position of the placed marker
    QPushButton *m_confirmBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
};
