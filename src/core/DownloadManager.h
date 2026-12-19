#pragma once

#include "models/DownloadItem.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <optional>

namespace ytdlp {

class DownloadManager : public QObject {
    Q_OBJECT

public:
    explicit DownloadManager(QObject *parent = nullptr);
    ~DownloadManager() override;

    void setYtDlpPath(const QString &path);
    QString ytDlpPath() const { return m_ytDlpPath; }

    void setFfmpegPath(const QString &path);
    QString ffmpegPath() const { return m_ffmpegPath; }

    void setMaxConcurrent(int maxConcurrent);
    int maxConcurrent() const { return m_maxConcurrent; }

    void setHistoryFilePath(const QString &filePath);
    QString historyFilePath() const { return m_historyFilePath; }

    void loadHistory();
    void saveHistory() const;

    // Queue API
    QString enqueue(const QString &url,
                    const DownloadOptions &options,
                    const QString &title = QString(),
                    const QString &uploader = QString(),
                    const QString &thumbnailUrl = QString());

    void pauseTask(const QString &taskId);
    void resumeTask(const QString &taskId);
    void cancelTask(const QString &taskId);
    void retryTask(const QString &taskId);
    void removeTask(const QString &taskId);
    void clearFinishedTasks();

    void pauseAll();
    void resumeAll();

    // History API
    void removeHistoryEntry(const QString &taskId);
    void clearHistory();

    // Queries
    const QList<DownloadTask> &tasks() const { return m_tasks; }
    const QList<DownloadTask> &history() const { return m_history; }
    std::optional<DownloadTask> taskById(const QString &taskId) const;
    int activeDownloadCount() const;
    int pendingQueueCount() const;

    void shutdown();

signals:
    void taskAdded(const ytdlp::DownloadTask &task);
    void taskUpdated(const ytdlp::DownloadTask &task);
    void taskRemoved(const QString &taskId);
    void taskLogAppended(const QString &taskId, const QString &chunk);
    void taskFinished(const ytdlp::DownloadTask &task);
    void historyChanged();
    void queueStatsChanged(int runningCount, int queuedCount);

private:
    enum class StopReason {
        None,
        Pause,
        Cancel
    };

    struct RunningProcess {
        QProcess *process = nullptr;
        QString lineBuffer;
        StopReason stopReason = StopReason::None;
    };

    int findTaskIndex(const QString &taskId) const;
    void processQueue();
    void startTask(int index);
    void handleProcessOutput(const QString &taskId, const QByteArray &data);
    void processOutputLine(int index, const QString &line);
    void handleProcessFinished(const QString &taskId, int exitCode, QProcess::ExitStatus exitStatus);
    void addToHistory(const DownloadTask &task);
    void emitStats();

    QString m_ytDlpPath;
    QString m_ffmpegPath;
    QString m_historyFilePath;
    int m_maxConcurrent = 2;

    QList<DownloadTask> m_tasks;
    QList<DownloadTask> m_history;
    QHash<QString, RunningProcess> m_running;
};

} // namespace ytdlp
