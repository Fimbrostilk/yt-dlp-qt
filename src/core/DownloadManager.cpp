#include "core/DownloadManager.h"

#include "core/YtDlpRunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <algorithm>

namespace ytdlp {

DownloadManager::DownloadManager(QObject *parent)
    : QObject(parent) {
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    m_historyFilePath = QDir(dataDir).filePath(QStringLiteral("history.json"));
}

DownloadManager::~DownloadManager() {
    shutdown();
}

void DownloadManager::setYtDlpPath(const QString &path) {
    m_ytDlpPath = path.trimmed();
}

void DownloadManager::setFfmpegPath(const QString &path) {
    m_ffmpegPath = path.trimmed();
}

void DownloadManager::setMaxConcurrent(int maxConcurrent) {
    m_maxConcurrent = std::clamp(maxConcurrent, 1, 8);
    processQueue();
}

void DownloadManager::setHistoryFilePath(const QString &filePath) {
    m_historyFilePath = filePath;
}

void DownloadManager::loadHistory() {
    m_history.clear();
    QFile f(m_historyFilePath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        emit historyChanged();
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray()) {
        emit historyChanged();
        return;
    }

    const QJsonArray arr = doc.array();
    for (const auto &v : arr) {
        if (v.isObject()) {
            m_history.append(DownloadTask::fromJson(v.toObject()));
        }
    }
    emit historyChanged();
}

void DownloadManager::saveHistory() const {
    if (m_historyFilePath.isEmpty()) {
        return;
    }
    QFileInfo fi(m_historyFilePath);
    QDir().mkpath(fi.absolutePath());

    QJsonArray arr;
    // Keep up to 500 most recent history entries
    const int limit = std::min(static_cast<int>(m_history.size()), 500);
    for (int i = 0; i < limit; ++i) {
        arr.append(m_history[i].toJson());
    }

    QFile f(m_historyFilePath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    }
}

QString DownloadManager::enqueue(const QString &url,
                                 const DownloadOptions &options,
                                 const QString &title,
                                 const QString &uploader,
                                 const QString &thumbnailUrl) {
    DownloadTask task;
    task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    task.url = url.trimmed();
    task.title = title.trimmed().isEmpty() ? task.url : title.trimmed();
    task.uploader = uploader.trimmed();
    task.thumbnailUrl = thumbnailUrl.trimmed();
    task.status = TaskStatus::Queued;
    task.options = options;
    task.createdAt = QDateTime::currentDateTime();

    if (task.options.outputDir.trimmed().isEmpty()) {
        task.options.outputDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    }

    m_tasks.append(task);
    emit taskAdded(task);
    emitStats();
    processQueue();
    return task.id;
}

void DownloadManager::pauseTask(const QString &taskId) {
    const int idx = findTaskIndex(taskId);
    if (idx < 0) return;

    auto &task = m_tasks[idx];
    if (task.status == TaskStatus::Queued) {
        task.status = TaskStatus::Paused;
        task.statusDetail = QStringLiteral("Pausado");
        emit taskUpdated(task);
        emitStats();
        return;
    }

    if (task.status == TaskStatus::Running && m_running.contains(taskId)) {
        auto &rp = m_running[taskId];
        rp.stopReason = StopReason::Pause;
        task.statusDetail = QStringLiteral("Pausando...");
        emit taskUpdated(task);

        QProcess *proc = rp.process;
        if (proc && proc->state() != QProcess::NotRunning) {
            proc->terminate();
            QTimer::singleShot(3000, proc, [proc]() {
                if (proc->state() != QProcess::NotRunning) {
                    proc->kill();
                }
            });
        }
    }
}

void DownloadManager::resumeTask(const QString &taskId) {
    const int idx = findTaskIndex(taskId);
    if (idx < 0) return;

    auto &task = m_tasks[idx];
    if (task.status == TaskStatus::Paused) {
        task.status = TaskStatus::Queued;
        task.statusDetail = QStringLiteral("En cola para reanudar...");
        emit taskUpdated(task);
        emitStats();
        processQueue();
    }
}

void DownloadManager::cancelTask(const QString &taskId) {
    const int idx = findTaskIndex(taskId);
    if (idx < 0) return;

    auto &task = m_tasks[idx];
    if (task.status == TaskStatus::Running && m_running.contains(taskId)) {
        auto &rp = m_running[taskId];
        rp.stopReason = StopReason::Cancel;
        task.statusDetail = QStringLiteral("Cancelando...");
        emit taskUpdated(task);

        QProcess *proc = rp.process;
        if (proc && proc->state() != QProcess::NotRunning) {
            proc->terminate();
            QTimer::singleShot(2500, proc, [proc]() {
                if (proc->state() != QProcess::NotRunning) {
                    proc->kill();
                }
            });
        }
        return;
    }

    if (task.status == TaskStatus::Queued || task.status == TaskStatus::Paused) {
        task.status = TaskStatus::Cancelled;
        task.speed.clear();
        task.eta.clear();
        task.statusDetail = QStringLiteral("Cancelado");
        task.finishedAt = QDateTime::currentDateTime();
        emit taskUpdated(task);
        addToHistory(task);
        emitStats();
    }
}

void DownloadManager::retryTask(const QString &taskId) {
    const int idx = findTaskIndex(taskId);
    if (idx < 0) return;

    auto &task = m_tasks[idx];
    if (task.status == TaskStatus::Running) return;

    const bool resetProgress = (task.status == TaskStatus::Completed || task.status == TaskStatus::Cancelled);
    task.status = TaskStatus::Queued;
    task.errorMessage.clear();
    task.speed.clear();
    task.eta.clear();
    task.statusDetail = QStringLiteral("Reintentando...");
    task.finishedAt = QDateTime();
    if (resetProgress) {
        task.progress = 0.0;
    }
    emit taskUpdated(task);
    emitStats();
    processQueue();
}

void DownloadManager::removeTask(const QString &taskId) {
    const int idx = findTaskIndex(taskId);
    if (idx < 0) return;

    if (m_running.contains(taskId)) {
        auto rp = m_running.take(taskId);
        if (rp.process) {
            rp.process->disconnect(this);
            if (rp.process->state() != QProcess::NotRunning) {
                rp.process->kill();
                rp.process->waitForFinished(1000);
            }
            rp.process->deleteLater();
        }
    }

    m_tasks.removeAt(idx);
    emit taskRemoved(taskId);
    emitStats();
    processQueue();
}

void DownloadManager::clearFinishedTasks() {
    QStringList toRemove;
    for (const auto &t : m_tasks) {
        if (t.status == TaskStatus::Completed ||
            t.status == TaskStatus::Failed ||
            t.status == TaskStatus::Cancelled) {
            toRemove.append(t.id);
        }
    }
    for (const auto &id : toRemove) {
        removeTask(id);
    }
}

void DownloadManager::pauseAll() {
    for (const auto &t : m_tasks) {
        if (t.status == TaskStatus::Running || t.status == TaskStatus::Queued) {
            pauseTask(t.id);
        }
    }
}

void DownloadManager::resumeAll() {
    for (const auto &t : m_tasks) {
        if (t.status == TaskStatus::Paused) {
            resumeTask(t.id);
        }
    }
}

void DownloadManager::removeHistoryEntry(const QString &taskId) {
    auto it = std::remove_if(m_history.begin(), m_history.end(),
                             [&](const DownloadTask &t) { return t.id == taskId; });
    if (it != m_history.end()) {
        m_history.erase(it, m_history.end());
        saveHistory();
        emit historyChanged();
    }
}

void DownloadManager::clearHistory() {
    if (m_history.isEmpty()) return;
    m_history.clear();
    saveHistory();
    emit historyChanged();
}

std::optional<DownloadTask> DownloadManager::taskById(const QString &taskId) const {
    const int idx = findTaskIndex(taskId);
    if (idx < 0) return std::nullopt;
    return m_tasks[idx];
}

int DownloadManager::activeDownloadCount() const {
    return m_running.size();
}

int DownloadManager::pendingQueueCount() const {
    int count = 0;
    for (const auto &t : m_tasks) {
        if (t.status == TaskStatus::Queued) {
            ++count;
        }
    }
    return count;
}

void DownloadManager::shutdown() {
    for (auto it = m_running.begin(); it != m_running.end(); ++it) {
        if (it->process) {
            it->process->disconnect(this);
            if (it->process->state() != QProcess::NotRunning) {
                it->process->terminate();
                if (!it->process->waitForFinished(1500)) {
                    it->process->kill();
                    it->process->waitForFinished(1000);
                }
            }
            it->process->deleteLater();
        }
    }
    m_running.clear();
}

int DownloadManager::findTaskIndex(const QString &taskId) const {
    for (int i = 0; i < m_tasks.size(); ++i) {
        if (m_tasks[i].id == taskId) {
            return i;
        }
    }
    return -1;
}

void DownloadManager::processQueue() {
    while (m_running.size() < m_maxConcurrent) {
        int nextIdx = -1;
        for (int i = 0; i < m_tasks.size(); ++i) {
            if (m_tasks[i].status == TaskStatus::Queued) {
                nextIdx = i;
                break;
            }
        }
        if (nextIdx < 0) {
            break;
        }
        startTask(nextIdx);
    }
    emitStats();
}

void DownloadManager::startTask(int index) {
    auto &task = m_tasks[index];
    const QString taskId = task.id;

    if (m_ytDlpPath.isEmpty()) {
        task.status = TaskStatus::Failed;
        task.errorMessage = QStringLiteral("No se encontró yt-dlp. Configura la ruta en Ajustes.");
        task.statusDetail = task.errorMessage;
        task.finishedAt = QDateTime::currentDateTime();
        emit taskUpdated(task);
        emit taskFinished(task);
        addToHistory(task);
        return;
    }

    // Ensure output directory exists
    if (!task.options.outputDir.isEmpty()) {
        QDir().mkpath(task.options.outputDir);
    }

    const QStringList args = YtDlpRunner::buildCommandArgs(
        task.url, task.options, m_ffmpegPath, /*includeInternalTemplates=*/true);

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);

    RunningProcess rp;
    rp.process = proc;
    rp.stopReason = StopReason::None;
    m_running.insert(taskId, rp);

    task.status = TaskStatus::Running;
    task.errorMessage.clear();
    task.statusDetail = QStringLiteral("Iniciando...");
    const QString headerLine = QStringLiteral("$ %1\n")
                                   .arg(YtDlpRunner::formatCommandForDisplay(
                                       m_ytDlpPath, task.url, task.options, m_ffmpegPath));
    task.logOutput.append(headerLine);
    emit taskLogAppended(taskId, headerLine);
    emit taskUpdated(task);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, taskId, proc]() {
        handleProcessOutput(taskId, proc->readAllStandardOutput());
    });

    connect(proc, &QProcess::errorOccurred, this, [this, taskId, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            const QString errStr = QStringLiteral("No se pudo iniciar yt-dlp: %1").arg(proc->errorString());
            const int idx = findTaskIndex(taskId);
            if (idx >= 0) {
                auto &t = m_tasks[idx];
                t.status = TaskStatus::Failed;
                t.errorMessage = errStr;
                t.statusDetail = errStr;
                t.logOutput.append(errStr + QLatin1Char('\n'));
                t.finishedAt = QDateTime::currentDateTime();
                emit taskLogAppended(taskId, errStr + QLatin1Char('\n'));
                emit taskUpdated(t);
                emit taskFinished(t);
                addToHistory(t);
            }
            if (m_running.contains(taskId)) {
                m_running.remove(taskId);
            }
            proc->deleteLater();
            processQueue();
        }
    });

    connect(proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this, taskId](int exitCode, QProcess::ExitStatus exitStatus) {
        handleProcessFinished(taskId, exitCode, exitStatus);
    });

    proc->start(m_ytDlpPath, args);
}

void DownloadManager::handleProcessOutput(const QString &taskId, const QByteArray &data) {
    const int idx = findTaskIndex(taskId);
    if (idx < 0 || !m_running.contains(taskId)) {
        return;
    }

    auto &rp = m_running[taskId];
    QString text = QString::fromUtf8(data);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    rp.lineBuffer.append(text);

    QString visibleLog;
    int nlPos = -1;
    while ((nlPos = rp.lineBuffer.indexOf(QLatin1Char('\n'))) != -1) {
        const QString line = rp.lineBuffer.left(nlPos);
        rp.lineBuffer.remove(0, nlPos + 1);
        if (!line.trimmed().isEmpty()) {
            processOutputLine(idx, line);
            // Keep clean human-readable log (omit noisy internal progress spam)
            if (!line.startsWith(QStringLiteral("YTDLP_PROG|")) &&
                !line.startsWith(QStringLiteral("YTDLP_DEST|"))) {
                visibleLog.append(line + QLatin1Char('\n'));
            }
        }
    }

    if (!visibleLog.isEmpty()) {
        m_tasks[idx].logOutput.append(visibleLog);
        // Prevent unbounded log growth for huge playlists
        if (m_tasks[idx].logOutput.size() > 200000) {
            m_tasks[idx].logOutput = m_tasks[idx].logOutput.right(150000);
        }
        emit taskLogAppended(taskId, visibleLog);
    }
}

void DownloadManager::processOutputLine(int index, const QString &line) {
    auto &task = m_tasks[index];
    bool changed = false;

    if (const auto prog = YtDlpRunner::parseProgressLine(line)) {
        if (prog->percent >= 0.0) {
            task.progress = prog->percent;
        }
        if (!prog->speed.isEmpty()) {
            task.speed = prog->speed;
        }
        if (!prog->eta.isEmpty()) {
            task.eta = prog->eta;
        }
        if (!prog->totalSize.isEmpty()) {
            task.totalSize = prog->totalSize;
        }
        if (prog->status == QStringLiteral("finished")) {
            task.statusDetail = QStringLiteral("Procesando...");
        } else if (task.statusDetail.isEmpty() || task.statusDetail == QStringLiteral("Iniciando...")) {
            task.statusDetail = QStringLiteral("Descargando...");
        }
        changed = true;
    }

    if (const auto dest = YtDlpRunner::parseDestinationLine(line)) {
        task.destinationFile = *dest;
        if (task.title == task.url) {
            const QString base = QFileInfo(*dest).completeBaseName();
            if (!base.isEmpty()) {
                task.title = base;
            }
        }
        changed = true;
    }

    if (const auto stage = YtDlpRunner::parseStageDetail(line)) {
        task.statusDetail = *stage;
        changed = true;
    }

    if (line.trimmed().startsWith(QStringLiteral("ERROR:"))) {
        task.errorMessage = line.trimmed().mid(6).trimmed();
        changed = true;
    }

    if (changed) {
        emit taskUpdated(task);
    }
}

void DownloadManager::handleProcessFinished(const QString &taskId,
                                            int exitCode,
                                            QProcess::ExitStatus exitStatus) {
    if (!m_running.contains(taskId)) {
        return;
    }

    RunningProcess rp = m_running.take(taskId);
    if (rp.process) {
        const QByteArray remaining = rp.process->readAllStandardOutput();
        if (!remaining.isEmpty()) {
            // Re-insert temporarily? No, process line buffer directly:
            const int idx = findTaskIndex(taskId);
            if (idx >= 0) {
                QString text = rp.lineBuffer + QString::fromUtf8(remaining);
                text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
                const auto lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                for (const auto &l : lines) {
                    processOutputLine(idx, l);
                    if (!l.startsWith(QStringLiteral("YTDLP_PROG|")) &&
                        !l.startsWith(QStringLiteral("YTDLP_DEST|"))) {
                        m_tasks[idx].logOutput.append(l + QLatin1Char('\n'));
                        emit taskLogAppended(taskId, l + QLatin1Char('\n'));
                    }
                }
            }
        }
        rp.process->deleteLater();
    }

    const int idx = findTaskIndex(taskId);
    if (idx >= 0) {
        auto &task = m_tasks[idx];
        task.speed.clear();
        task.eta.clear();

        if (rp.stopReason == StopReason::Pause) {
            task.status = TaskStatus::Paused;
            task.statusDetail = QStringLiteral("Pausado");
            emit taskUpdated(task);
        } else if (rp.stopReason == StopReason::Cancel) {
            task.status = TaskStatus::Cancelled;
            task.statusDetail = QStringLiteral("Cancelado");
            task.finishedAt = QDateTime::currentDateTime();
            emit taskUpdated(task);
            addToHistory(task);
        } else if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            task.status = TaskStatus::Completed;
            task.progress = 100.0;
            task.statusDetail = QStringLiteral("Completado");
            task.finishedAt = QDateTime::currentDateTime();
            emit taskUpdated(task);
            emit taskFinished(task);
            addToHistory(task);
        } else {
            task.status = TaskStatus::Failed;
            if (task.errorMessage.isEmpty()) {
                task.errorMessage = QStringLiteral("yt-dlp terminó con error (código %1)").arg(exitCode);
            }
            task.statusDetail = task.errorMessage;
            task.finishedAt = QDateTime::currentDateTime();
            emit taskUpdated(task);
            emit taskFinished(task);
            addToHistory(task);
        }
    }

    processQueue();
}

void DownloadManager::addToHistory(const DownloadTask &task) {
    // Update existing entry if retried, otherwise prepend newest
    for (int i = 0; i < m_history.size(); ++i) {
        if (m_history[i].id == task.id) {
            m_history.removeAt(i);
            break;
        }
    }
    m_history.prepend(task);
    saveHistory();
    emit historyChanged();
}

void DownloadManager::emitStats() {
    emit queueStatsChanged(activeDownloadCount(), pendingQueueCount());
}

} // namespace ytdlp
