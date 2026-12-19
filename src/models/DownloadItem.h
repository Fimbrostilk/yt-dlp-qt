#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QUuid>

namespace ytdlp {

enum class DownloadMode {
    VideoAudio = 0,
    AudioOnly = 1,
    CustomFormat = 2
};

enum class SponsorBlockMode {
    Off = 0,
    Remove = 1,
    Mark = 2
};

enum class TaskStatus {
    Queued = 0,
    Running = 1,
    Paused = 2,
    Completed = 3,
    Failed = 4,
    Cancelled = 5
};

struct VideoFormat {
    QString formatId;
    QString ext;
    QString resolution;
    double fps = 0.0;
    QString vcodec;
    QString acodec;
    qint64 fileSize = 0; // bytes (exact or approx)
    double tbr = 0.0;    // total bitrate in kbps
    QString formatNote;

    bool isAudioOnly() const;
    bool isVideoOnly() const;
    QString humanSize() const;
    QString summaryLabel() const;
};

struct PlaylistEntry {
    int index = 0;
    QString id;
    QString title;
    QString url;
    double durationSeconds = 0.0;
};

struct MediaInfo {
    QString url;
    QString id;
    QString title;
    QString uploader;
    double durationSeconds = 0.0;
    QString thumbnailUrl;
    QString webpageUrl;

    bool isPlaylist = false;
    int playlistCount = 0;
    QList<PlaylistEntry> playlistEntries;

    QList<VideoFormat> formats;
    QStringList subtitleLanguages;
    QStringList autoSubtitleLanguages;

    QString formattedDuration() const;
};

struct DownloadOptions {
    QString outputDir;
    QString outputTemplate = QStringLiteral("%(title)s [%(id)s].%(ext)s");

    DownloadMode mode = DownloadMode::VideoAudio;

    // Video options
    QString maxResolution = QStringLiteral("best"); // "best", "2160", "1440", "1080", "720", "480", "360"
    QString videoContainer = QStringLiteral("mp4"); // "auto", "mp4", "mkv", "webm"

    // Audio options
    QString audioFormat = QStringLiteral("mp3"); // "mp3", "opus", "flac", "m4a", "wav"
    QString audioQuality = QStringLiteral("0");  // "0" (best), "128K", "192K", "256K", "320K"

    // Custom format ID (e.g., "137+140" or "bestvideo+bestaudio")
    QString customFormatId;

    // Metadata & artwork
    bool embedThumbnail = true;
    bool embedMetadata = true;

    // Subtitles
    bool downloadSubtitles = false;
    bool downloadAutoSubtitles = false;
    bool embedSubtitles = false;
    QString subtitleLanguages = QStringLiteral("es,en");

    // Playlist
    bool downloadPlaylist = false;
    QString playlistItems; // e.g., "1-5,8"

    // Advanced
    QString cookiesBrowser; // "", "firefox", "chrome", "chromium", "brave", "edge", "vivaldi", "opera"
    SponsorBlockMode sponsorBlockMode = SponsorBlockMode::Off;
    QStringList sponsorBlockCategories = {
        QStringLiteral("sponsor"),
        QStringLiteral("selfpromo"),
        QStringLiteral("interaction")
    };
    QString clipStart; // HH:MM:SS
    QString clipEnd;   // HH:MM:SS
    QString rateLimit; // e.g., "2M", "500K"
    QString customArgs;

    QJsonObject toJson() const;
    static DownloadOptions fromJson(const QJsonObject &obj);
};

struct DownloadTask {
    QString id;
    QString url;
    QString title;
    QString uploader;
    QString thumbnailUrl;
    TaskStatus status = TaskStatus::Queued;

    double progress = 0.0; // 0.0 to 100.0
    QString speed;
    QString eta;
    QString totalSize;
    QString statusDetail;
    QString destinationFile;
    QString errorMessage;
    QString logOutput;

    DownloadOptions options;
    QDateTime createdAt;
    QDateTime finishedAt;

    static QString statusToString(TaskStatus status);
    static QString statusDisplayName(TaskStatus status);
    static TaskStatus statusFromString(const QString &str);

    QJsonObject toJson() const;
    static DownloadTask fromJson(const QJsonObject &obj);
};

QString formatBytes(qint64 bytes);
QString formatDuration(double seconds);

} // namespace ytdlp

Q_DECLARE_METATYPE(ytdlp::MediaInfo)
Q_DECLARE_METATYPE(ytdlp::DownloadTask)
