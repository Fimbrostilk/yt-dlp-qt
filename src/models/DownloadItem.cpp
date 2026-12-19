#include "models/DownloadItem.h"

#include <QJsonArray>
#include <cmath>

namespace ytdlp {

QString formatBytes(qint64 bytes) {
    if (bytes <= 0) {
        return QStringLiteral("-");
    }
    constexpr double kb = 1024.0;
    constexpr double mb = kb * 1024.0;
    constexpr double gb = mb * 1024.0;

    if (bytes >= gb) {
        return QString::number(bytes / gb, 'f', 2) + QStringLiteral(" GiB");
    }
    if (bytes >= mb) {
        return QString::number(bytes / mb, 'f', 1) + QStringLiteral(" MiB");
    }
    if (bytes >= kb) {
        return QString::number(bytes / kb, 'f', 1) + QStringLiteral(" KiB");
    }
    return QString::number(bytes) + QStringLiteral(" B");
}

QString formatDuration(double seconds) {
    if (seconds <= 0.0 || std::isnan(seconds)) {
        return QStringLiteral("--:--");
    }
    const auto totalSec = static_cast<qint64>(std::llround(seconds));
    const qint64 hours = totalSec / 3600;
    const qint64 minutes = (totalSec % 3600) / 60;
    const qint64 secs = totalSec % 60;

    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

bool VideoFormat::isAudioOnly() const {
    return (vcodec.isEmpty() || vcodec == QStringLiteral("none")) &&
           (!acodec.isEmpty() && acodec != QStringLiteral("none"));
}

bool VideoFormat::isVideoOnly() const {
    return (!vcodec.isEmpty() && vcodec != QStringLiteral("none")) &&
           (acodec.isEmpty() || acodec == QStringLiteral("none"));
}

QString VideoFormat::humanSize() const {
    return formatBytes(fileSize);
}

QString VideoFormat::summaryLabel() const {
    QStringList parts;
    parts << formatId << ext;
    if (!resolution.isEmpty()) {
        parts << resolution;
    } else if (isAudioOnly()) {
        parts << QStringLiteral("audio");
    }
    if (fps > 0.0) {
        parts << QStringLiteral("%1fps").arg(qRound(fps));
    }
    if (!formatNote.isEmpty()) {
        parts << formatNote;
    }
    if (fileSize > 0) {
        parts << humanSize();
    }
    return parts.join(QStringLiteral(" | "));
}

QString MediaInfo::formattedDuration() const {
    return formatDuration(durationSeconds);
}

QJsonObject DownloadOptions::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("outputDir")] = outputDir;
    obj[QStringLiteral("outputTemplate")] = outputTemplate;
    obj[QStringLiteral("mode")] = static_cast<int>(mode);
    obj[QStringLiteral("maxResolution")] = maxResolution;
    obj[QStringLiteral("videoContainer")] = videoContainer;
    obj[QStringLiteral("audioFormat")] = audioFormat;
    obj[QStringLiteral("audioQuality")] = audioQuality;
    obj[QStringLiteral("customFormatId")] = customFormatId;
    obj[QStringLiteral("embedThumbnail")] = embedThumbnail;
    obj[QStringLiteral("embedMetadata")] = embedMetadata;
    obj[QStringLiteral("downloadSubtitles")] = downloadSubtitles;
    obj[QStringLiteral("downloadAutoSubtitles")] = downloadAutoSubtitles;
    obj[QStringLiteral("embedSubtitles")] = embedSubtitles;
    obj[QStringLiteral("subtitleLanguages")] = subtitleLanguages;
    obj[QStringLiteral("downloadPlaylist")] = downloadPlaylist;
    obj[QStringLiteral("playlistItems")] = playlistItems;
    obj[QStringLiteral("cookiesBrowser")] = cookiesBrowser;
    obj[QStringLiteral("sponsorBlockMode")] = static_cast<int>(sponsorBlockMode);

    QJsonArray sbCats;
    for (const auto &cat : sponsorBlockCategories) {
        sbCats.append(cat);
    }
    obj[QStringLiteral("sponsorBlockCategories")] = sbCats;

    obj[QStringLiteral("clipStart")] = clipStart;
    obj[QStringLiteral("clipEnd")] = clipEnd;
    obj[QStringLiteral("rateLimit")] = rateLimit;
    obj[QStringLiteral("customArgs")] = customArgs;
    return obj;
}

DownloadOptions DownloadOptions::fromJson(const QJsonObject &obj) {
    DownloadOptions opt;
    opt.outputDir = obj[QStringLiteral("outputDir")].toString();
    opt.outputTemplate = obj[QStringLiteral("outputTemplate")].toString(opt.outputTemplate);
    opt.mode = static_cast<DownloadMode>(obj[QStringLiteral("mode")].toInt(0));
    opt.maxResolution = obj[QStringLiteral("maxResolution")].toString(opt.maxResolution);
    opt.videoContainer = obj[QStringLiteral("videoContainer")].toString(opt.videoContainer);
    opt.audioFormat = obj[QStringLiteral("audioFormat")].toString(opt.audioFormat);
    opt.audioQuality = obj[QStringLiteral("audioQuality")].toString(opt.audioQuality);
    opt.customFormatId = obj[QStringLiteral("customFormatId")].toString();
    opt.embedThumbnail = obj[QStringLiteral("embedThumbnail")].toBool(true);
    opt.embedMetadata = obj[QStringLiteral("embedMetadata")].toBool(true);
    opt.downloadSubtitles = obj[QStringLiteral("downloadSubtitles")].toBool(false);
    opt.downloadAutoSubtitles = obj[QStringLiteral("downloadAutoSubtitles")].toBool(false);
    opt.embedSubtitles = obj[QStringLiteral("embedSubtitles")].toBool(false);
    opt.subtitleLanguages = obj[QStringLiteral("subtitleLanguages")].toString(opt.subtitleLanguages);
    opt.downloadPlaylist = obj[QStringLiteral("downloadPlaylist")].toBool(false);
    opt.playlistItems = obj[QStringLiteral("playlistItems")].toString();
    opt.cookiesBrowser = obj[QStringLiteral("cookiesBrowser")].toString();
    opt.sponsorBlockMode = static_cast<SponsorBlockMode>(obj[QStringLiteral("sponsorBlockMode")].toInt(0));

    if (obj.contains(QStringLiteral("sponsorBlockCategories"))) {
        opt.sponsorBlockCategories.clear();
        const auto arr = obj[QStringLiteral("sponsorBlockCategories")].toArray();
        for (const auto &v : arr) {
            opt.sponsorBlockCategories.append(v.toString());
        }
    }

    opt.clipStart = obj[QStringLiteral("clipStart")].toString();
    opt.clipEnd = obj[QStringLiteral("clipEnd")].toString();
    opt.rateLimit = obj[QStringLiteral("rateLimit")].toString();
    opt.customArgs = obj[QStringLiteral("customArgs")].toString();
    return opt;
}

QString DownloadTask::statusToString(TaskStatus status) {
    switch (status) {
        case TaskStatus::Queued: return QStringLiteral("queued");
        case TaskStatus::Running: return QStringLiteral("running");
        case TaskStatus::Paused: return QStringLiteral("paused");
        case TaskStatus::Completed: return QStringLiteral("completed");
        case TaskStatus::Failed: return QStringLiteral("failed");
        case TaskStatus::Cancelled: return QStringLiteral("cancelled");
    }
    return QStringLiteral("queued");
}

QString DownloadTask::statusDisplayName(TaskStatus status) {
    switch (status) {
        case TaskStatus::Queued: return QStringLiteral("En cola");
        case TaskStatus::Running: return QStringLiteral("Descargando");
        case TaskStatus::Paused: return QStringLiteral("Pausado");
        case TaskStatus::Completed: return QStringLiteral("Completado");
        case TaskStatus::Failed: return QStringLiteral("Error");
        case TaskStatus::Cancelled: return QStringLiteral("Cancelado");
    }
    return QStringLiteral("Desconocido");
}

TaskStatus DownloadTask::statusFromString(const QString &str) {
    if (str == QStringLiteral("running")) return TaskStatus::Running;
    if (str == QStringLiteral("paused")) return TaskStatus::Paused;
    if (str == QStringLiteral("completed")) return TaskStatus::Completed;
    if (str == QStringLiteral("failed")) return TaskStatus::Failed;
    if (str == QStringLiteral("cancelled")) return TaskStatus::Cancelled;
    return TaskStatus::Queued;
}

QJsonObject DownloadTask::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("id")] = id;
    obj[QStringLiteral("url")] = url;
    obj[QStringLiteral("title")] = title;
    obj[QStringLiteral("uploader")] = uploader;
    obj[QStringLiteral("thumbnailUrl")] = thumbnailUrl;
    obj[QStringLiteral("status")] = statusToString(status);
    obj[QStringLiteral("progress")] = progress;
    obj[QStringLiteral("totalSize")] = totalSize;
    obj[QStringLiteral("destinationFile")] = destinationFile;
    obj[QStringLiteral("errorMessage")] = errorMessage;
    obj[QStringLiteral("options")] = options.toJson();
    obj[QStringLiteral("createdAt")] = createdAt.toString(Qt::ISODate);
    if (finishedAt.isValid()) {
        obj[QStringLiteral("finishedAt")] = finishedAt.toString(Qt::ISODate);
    }
    return obj;
}

DownloadTask DownloadTask::fromJson(const QJsonObject &obj) {
    DownloadTask task;
    task.id = obj[QStringLiteral("id")].toString();
    if (task.id.isEmpty()) {
        task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    task.url = obj[QStringLiteral("url")].toString();
    task.title = obj[QStringLiteral("title")].toString();
    task.uploader = obj[QStringLiteral("uploader")].toString();
    task.thumbnailUrl = obj[QStringLiteral("thumbnailUrl")].toString();
    task.status = statusFromString(obj[QStringLiteral("status")].toString());
    task.progress = obj[QStringLiteral("progress")].toDouble(0.0);
    task.totalSize = obj[QStringLiteral("totalSize")].toString();
    task.destinationFile = obj[QStringLiteral("destinationFile")].toString();
    task.errorMessage = obj[QStringLiteral("errorMessage")].toString();
    task.options = DownloadOptions::fromJson(obj[QStringLiteral("options")].toObject());
    task.createdAt = QDateTime::fromString(obj[QStringLiteral("createdAt")].toString(), Qt::ISODate);
    if (obj.contains(QStringLiteral("finishedAt"))) {
        task.finishedAt = QDateTime::fromString(obj[QStringLiteral("finishedAt")].toString(), Qt::ISODate);
    }
    return task;
}

} // namespace ytdlp
