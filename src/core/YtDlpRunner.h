#pragma once

#include "models/DownloadItem.h"

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <optional>

namespace ytdlp {

struct ProgressUpdate {
    double percent = -1.0;
    QString speed;
    QString eta;
    QString totalSize;
    QString status;
};

class YtDlpRunner : public QObject {
    Q_OBJECT

public:
    explicit YtDlpRunner(QObject *parent = nullptr);

    static QString detectYtDlpPath();
    static QString detectFfmpegPath();

    static QStringList buildCommandArgs(const QString &url,
                                        const DownloadOptions &options,
                                        const QString &ffmpegPath = QString(),
                                        bool includeInternalTemplates = true);

    static QString formatCommandForDisplay(const QString &ytDlpPath,
                                           const QString &url,
                                           const DownloadOptions &options,
                                           const QString &ffmpegPath = QString());

    static std::optional<ProgressUpdate> parseProgressLine(const QString &line);
    static std::optional<QString> parseDestinationLine(const QString &line);
    static std::optional<QString> parseStageDetail(const QString &line);
    static std::optional<MediaInfo> parseMediaInfoJson(const QByteArray &jsonBytes,
                                                       const QString &fallbackUrl,
                                                       QString *errorOut = nullptr);

    void fetchMetadata(const QString &ytDlpPath,
                       const QString &url,
                       const QString &cookiesBrowser = QString());
    void cancelMetadataFetch();

    void checkVersion(const QString &ytDlpPath);

signals:
    void metadataFetched(const ytdlp::MediaInfo &info);
    void metadataFetchFailed(const QString &error);
    void versionChecked(bool available, const QString &versionOrError);

private:
    QProcess *m_metaProcess = nullptr;
    QString m_metaUrl;
    QByteArray m_metaStdout;
    QByteArray m_metaStderr;
};

} // namespace ytdlp
