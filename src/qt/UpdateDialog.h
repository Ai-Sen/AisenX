#pragma once
#include <QDialog>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTextEdit>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTimer>
#include <QMap>
#include <QString>
#include <vector>
#include <string>

class UpdateDialog : public QDialog
{
    Q_OBJECT
public:
    explicit UpdateDialog(QWidget* parent = nullptr);

signals:
    void updateConfirmed();
    void updateCancelled();

private slots:
    void onStartUpdate();
    void onCancelUpdate();
    void onRestart();
    void onCancelAfterComplete();
    void pollProgress();

private:
    // 标题
    QLabel* m_titleLabel;

    // 发布说明
    QTextEdit* m_releaseNotes;

    // 总进度
    QLabel* m_totalLabel;
    QProgressBar* m_totalProgress;

    // 文件列表
    QScrollArea* m_fileListArea;
    QWidget* m_fileListWidget;
    QVBoxLayout* m_fileListLayout;
    QMap<QString, QLabel*> m_fileLabels; // path → label

    // 进度容器
    QWidget* m_progressWidget;

    // 当前文件
    QLabel* m_currentFileLabel;
    QProgressBar* m_currentProgress;
    QLabel* m_speedLabel;

    // 提示
    QLabel* m_tipLabel;

    // 按钮
    QPushButton* m_updateBtn;
    QPushButton* m_cancelBtn;
    QPushButton* m_restartBtn;
    QPushButton* m_cancelUpdateBtn;

    QHBoxLayout* m_btnLayout1;
    QHBoxLayout* m_btnLayout2;

    QTimer* m_pollTimer;
    bool m_handled;

    // 速度计算
    qint64 m_lastTime;
    uint64_t m_lastDownloadedBytes;
    float m_smoothSpeed;

    void setupUI();
    void buildFileList();
    void showDownloadComplete();
    QString formatSize(uint64_t bytes);
    QString formatSpeed(float bytesPerSec);
    QString formatEta(float seconds);
};
