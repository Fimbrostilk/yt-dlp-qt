#include "core/YtDlpRunner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>

namespace ytdlp {

namespace {

QString shellQuote(const QString &arg) {
    static const QRegularExpression safeRe(QStringLiteral("^[A-Za-z0-9_./:@%+=,-]+$"));
    if (safeRe.match(arg).hasMatch()) {
        return arg;
    }
    QString escaped = arg;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString cleanField(const QString &raw) {
    QString s = raw.trimmed();
    if (s == QStringLiteral("NA") || s == QStringLiteral("N/A") || s == QStringLiteral("Unknown")) {
        return QString();
    }
    return s;
}

double parsePercentString(const QString &raw) {
    QString s = raw.trimmed();
    s.remove(QLatin1Char('%'));
    bool ok = false;
    double val = s.toDouble(&ok);
    if (!ok) {
        return -1.0;
    }
    return std::clamp(val, 0.0, 100.0);
}

QString pickBestThumbnail(const QJsonObject &obj) {
    const QString direct = obj[QStringLiteral("thumbnail")].toString();
    if (!direct.isEmpty()) {
        return direct;
    }
    const QJsonArray thumbs = obj[QStringLiteral("thumbnails")].toArray();
    QString bestUrl;
    int bestScore = -1;
    for (const auto &v : thumbs) {
        const auto t = v.toObject();
        const QString u = t[QStringLiteral("url")].toString();
        if (u.isEmpty()) continue;
        int w = t[QStringLiteral("width")].toInt(0);
        int h = t[QStringLiteral("height")].toInt(0);
        int pref = t[QStringLiteral("preference")].toInt(0);
        int score = w * h + pref * 1000;
        if (score >= bestScore) {
            bestScore = score;
            bestUrl = u;
        }
    }
    return bestUrl;
}

} // namespace

YtDlpRunner::YtDlpRunner(QObject *parent)
    : QObject(parent) {}

QString YtDlpRunner::detectYtDlpPath() {
#ifdef Q_OS_WIN
    const QString exeName = QStringLiteral("yt-dlp.exe");
#else
    const QString exeName = QStringLiteral("yt-dlp");
#endif
    if (QCoreApplication::instance()) {
        const QString localBin = QDir(QCoreApplication::applicationDirPath()).filePath(exeName);
        if (QFileInfo::exists(localBin)) {
            return localBin;
        }
    }

    QString found = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
    if (!found.isEmpty()) {
        return found;
    }
#ifndef Q_OS_WIN
    const QStringList fallbacks = {
        QDir::homePath() + QStringLiteral("/.local/bin/yt-dlp"),
        QStringLiteral("/usr/local/bin/yt-dlp"),
        QStringLiteral("/usr/bin/yt-dlp")
    };
    for (const auto &path : fallbacks) {
        QFileInfo fi(path);
        if (fi.exists() && fi.isExecutable()) {
            return path;
        }
    }
#endif
    return QString();
}

QString YtDlpRunner::detectFfmpegPath() {
#ifdef Q_OS_WIN
    const QString exeName = QStringLiteral("ffmpeg.exe");
#else
    const QString exeName = QStringLiteral("ffmpeg");
#endif
    if (QCoreApplication::instance()) {
        const QString localBin = QDir(QCoreApplication::applicationDirPath()).filePath(exeName);
        if (QFileInfo::exists(localBin)) {
            return localBin;
        }
    }

    QString found = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!found.isEmpty()) {
        return found;
    }
#ifndef Q_OS_WIN
    const QStringList fallbacks = {
        QStringLiteral("/usr/bin/ffmpeg"),
        QStringLiteral("/usr/local/bin/ffmpeg")
    };
    for (const auto &path : fallbacks) {
        QFileInfo fi(path);
        if (fi.exists() && fi.isExecutable()) {
            return path;
        }
    }
#endif
    return QString();
}

QStringList YtDlpRunner::buildCommandArgs(const QString &url,
                                          const DownloadOptions &options,
                                          const QString &ffmpegPath,
                                          bool includeInternalTemplates) {
    QStringList args;

    if (includeInternalTemplates) {
        args << QStringLiteral("--newline")
             << QStringLiteral("--continue")
             << QStringLiteral("--no-colors")
             << QStringLiteral("--no-simulate")
             << QStringLiteral("--progress-template")
             << QStringLiteral("download:YTDLP_PROG|%(progress._percent_str)s|%(progress._speed_str)s|%(progress._eta_str)s|%(progress._total_bytes_estimate_str)s|%(progress.status)s")
             << QStringLiteral("--print")
             << QStringLiteral("after_move:YTDLP_DEST|%(filepath)s");
    }

    if (!ffmpegPath.trimmed().isEmpty()) {
        args << QStringLiteral("--ffmpeg-location") << ffmpegPath.trimmed();
    }

    // Format & mode selection
    switch (options.mode) {
        case DownloadMode::VideoAudio: {
            if (options.maxResolution.isEmpty() || options.maxResolution == QStringLiteral("best")) {
                args << QStringLiteral("-f") << QStringLiteral("bv*+ba/b");
            } else {
                const QString res = options.maxResolution;
                args << QStringLiteral("-f")
                     << QStringLiteral("bv*[height<=%1]+ba/b[height<=%1]/b").arg(res);
            }
            if (!options.videoContainer.isEmpty() && options.videoContainer != QStringLiteral("auto")) {
                args << QStringLiteral("--merge-output-format") << options.videoContainer;
            }
            break;
        }
        case DownloadMode::AudioOnly: {
            args << QStringLiteral("-x")
                 << QStringLiteral("--audio-format")
                 << (options.audioFormat.isEmpty() ? QStringLiteral("mp3") : options.audioFormat);
            if (!options.audioQuality.isEmpty()) {
                args << QStringLiteral("--audio-quality") << options.audioQuality;
            }
            break;
        }
        case DownloadMode::CustomFormat: {
            if (!options.customFormatId.trimmed().isEmpty()) {
                args << QStringLiteral("-f") << options.customFormatId.trimmed();
            }
            if (!options.videoContainer.isEmpty() && options.videoContainer != QStringLiteral("auto")) {
                args << QStringLiteral("--merge-output-format") << options.videoContainer;
            }
            break;
        }
    }

    // Output directory & template
    if (!options.outputDir.trimmed().isEmpty()) {
        args << QStringLiteral("-P") << options.outputDir.trimmed();
    }
    const QString tmpl = options.outputTemplate.trimmed().isEmpty()
                             ? QStringLiteral("%(title)s [%(id)s].%(ext)s")
                             : options.outputTemplate.trimmed();
    args << QStringLiteral("-o") << tmpl;

    // Metadata & artwork
    if (options.embedThumbnail) {
        args << QStringLiteral("--embed-thumbnail");
    }
    if (options.embedMetadata) {
        args << QStringLiteral("--embed-metadata");
    }

    // Subtitles
    if (options.downloadSubtitles || options.downloadAutoSubtitles) {
        if (options.downloadSubtitles) {
            args << QStringLiteral("--write-subs");
        }
        if (options.downloadAutoSubtitles) {
            args << QStringLiteral("--write-auto-subs");
        }
        if (!options.subtitleLanguages.trimmed().isEmpty()) {
            args << QStringLiteral("--sub-langs") << options.subtitleLanguages.trimmed();
        }
        if (options.embedSubtitles && options.mode != DownloadMode::AudioOnly) {
            args << QStringLiteral("--embed-subs");
        }
    }

    // Playlist handling
    if (options.downloadPlaylist) {
        args << QStringLiteral("--yes-playlist");
        if (!options.playlistItems.trimmed().isEmpty()) {
            args << QStringLiteral("-I") << options.playlistItems.trimmed();
        }
    } else {
        args << QStringLiteral("--no-playlist");
    }

    // Browser cookies
    if (!options.cookiesBrowser.trimmed().isEmpty()) {
        args << QStringLiteral("--cookies-from-browser") << options.cookiesBrowser.trimmed();
    }

    // SponsorBlock
    if (options.sponsorBlockMode != SponsorBlockMode::Off && !options.sponsorBlockCategories.isEmpty()) {
        const QString cats = options.sponsorBlockCategories.join(QLatin1Char(','));
        if (options.sponsorBlockMode == SponsorBlockMode::Remove) {
            args << QStringLiteral("--sponsorblock-remove") << cats;
        } else if (options.sponsorBlockMode == SponsorBlockMode::Mark) {
            args << QStringLiteral("--sponsorblock-mark") << cats;
        }
    }

    // Time clipping
    const QString start = options.clipStart.trimmed();
    const QString end = options.clipEnd.trimmed();
    if (!start.isEmpty() || !end.isEmpty()) {
        const QString s = start.isEmpty() ? QStringLiteral("00:00:00") : start;
        const QString e = end.isEmpty() ? QStringLiteral("inf") : end;
        args << QStringLiteral("--download-sections") << QStringLiteral("*%1-%2").arg(s, e);
        args << QStringLiteral("--force-keyframes-at-cuts");
    }

    // Rate limit
    if (!options.rateLimit.trimmed().isEmpty()) {
        args << QStringLiteral("-r") << options.rateLimit.trimmed();
    }

    // Custom extra arguments
    if (!options.customArgs.trimmed().isEmpty()) {
        args << QProcess::splitCommand(options.customArgs.trimmed());
    }

    args << QStringLiteral("--") << url.trimmed();
    return args;
}

QString YtDlpRunner::formatCommandForDisplay(const QString &ytDlpPath,
                                             const QString &url,
                                             const DownloadOptions &options,
                                             const QString &ffmpegPath) {
    const QString bin = ytDlpPath.isEmpty() ? QStringLiteral("yt-dlp") : ytDlpPath;
    const QStringList args = buildCommandArgs(
        url.isEmpty() ? QStringLiteral("<URL>") : url,
        options,
        ffmpegPath,
        /*includeInternalTemplates=*/false);

    QStringList parts;
    parts << shellQuote(bin);
    for (const auto &a : args) {
        parts << shellQuote(a);
    }
    return parts.join(QLatin1Char(' '));
}

std::optional<ProgressUpdate> YtDlpRunner::parseProgressLine(const QString &line) {
    const QString trimmed = line.trimmed();
    if (trimmed.startsWith(QStringLiteral("YTDLP_PROG|"))) {
        const QStringList parts = trimmed.split(QLatin1Char('|'));
        if (parts.size() >= 6) {
            ProgressUpdate u;
            u.percent = parsePercentString(parts[1]);
            u.speed = cleanField(parts[2]);
            u.eta = cleanField(parts[3]);
            u.totalSize = cleanField(parts[4]);
            u.status = cleanField(parts[5]);
            return u;
        }
    }

    // Fallback for standard yt-dlp [download] lines
    static const QRegularExpression stdProgRe(
        QStringLiteral(R"(^\[download\]\s+(\d+(?:\.\d+)?)%\s+of\s+~?\s*(\S+)(?:\s+at\s+(\S+))?(?:\s+ETA\s+(\S+))?)"));
    const auto match = stdProgRe.match(trimmed);
    if (match.hasMatch()) {
        ProgressUpdate u;
        u.percent = std::clamp(match.captured(1).toDouble(), 0.0, 100.0);
        u.totalSize = cleanField(match.captured(2));
        u.speed = cleanField(match.captured(3));
        u.eta = cleanField(match.captured(4));
        u.status = QStringLiteral("downloading");
        return u;
    }

    return std::nullopt;
}

std::optional<QString> YtDlpRunner::parseDestinationLine(const QString &line) {
    const QString trimmed = line.trimmed();
    if (trimmed.startsWith(QStringLiteral("YTDLP_DEST|"))) {
        const QString path = trimmed.mid(11).trimmed();
        if (!path.isEmpty() && path != QStringLiteral("NA")) {
            return path;
        }
    }

    static const QRegularExpression mergerRe(QStringLiteral(R"re(^\[Merger\]\s+Merging formats into\s+"(.+)"$)re"));
    if (auto m = mergerRe.match(trimmed); m.hasMatch()) {
        return m.captured(1);
    }

    static const QRegularExpression extractRe(QStringLiteral(R"(^\[ExtractAudio\]\s+Destination:\s+(.+)$)"));
    if (auto m = extractRe.match(trimmed); m.hasMatch()) {
        return m.captured(1).trimmed();
    }

    static const QRegularExpression destRe(QStringLiteral(R"(^\[download\]\s+Destination:\s+(.+)$)"));
    if (auto m = destRe.match(trimmed); m.hasMatch()) {
        return m.captured(1).trimmed();
    }

    static const QRegularExpression alreadyRe(QStringLiteral(R"(^\[download\]\s+(.+)\s+has already been downloaded$)"));
    if (auto m = alreadyRe.match(trimmed); m.hasMatch()) {
        return m.captured(1).trimmed();
    }

    return std::nullopt;
}

std::optional<QString> YtDlpRunner::parseStageDetail(const QString &line) {
    const QString trimmed = line.trimmed();
    if (trimmed.startsWith(QStringLiteral("[Merger]"))) {
        return QStringLiteral("Combinando audio y video...");
    }
    if (trimmed.startsWith(QStringLiteral("[ExtractAudio]"))) {
        return QStringLiteral("Extrayendo audio...");
    }
    if (trimmed.startsWith(QStringLiteral("[EmbedThumbnail]"))) {
        return QStringLiteral("Incrustando carátula...");
    }
    if (trimmed.startsWith(QStringLiteral("[Metadata]"))) {
        return QStringLiteral("Escribiendo metadatos...");
    }
    if (trimmed.startsWith(QStringLiteral("[SponsorBlock]"))) {
        return QStringLiteral("Aplicando SponsorBlock...");
    }
    if (trimmed.startsWith(QStringLiteral("[Subtitles]")) || trimmed.startsWith(QStringLiteral("[EmbedSubtitle]"))) {
        return QStringLiteral("Procesando subtítulos...");
    }
    static const QRegularExpression itemRe(QStringLiteral(R"(^\[download\]\s+Downloading item\s+(\d+)\s+of\s+(\d+))"));
    if (auto m = itemRe.match(trimmed); m.hasMatch()) {
        return QStringLiteral("Elemento %1 de %2").arg(m.captured(1), m.captured(2));
    }
    return std::nullopt;
}

std::optional<MediaInfo> YtDlpRunner::parseMediaInfoJson(const QByteArray &jsonBytes,
                                                         const QString &fallbackUrl,
                                                         QString *errorOut) {
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Error al analizar JSON de yt-dlp: %1").arg(parseErr.errorString());
        }
        return std::nullopt;
    }

    const QJsonObject root = doc.object();
    MediaInfo info;
    info.url = fallbackUrl;
    info.id = root[QStringLiteral("id")].toString();
    info.title = root[QStringLiteral("title")].toString();
    info.uploader = root[QStringLiteral("uploader")].toString();
    if (info.uploader.isEmpty()) {
        info.uploader = root[QStringLiteral("channel")].toString();
    }
    info.durationSeconds = root[QStringLiteral("duration")].toDouble(0.0);
    info.thumbnailUrl = pickBestThumbnail(root);
    info.webpageUrl = root[QStringLiteral("webpage_url")].toString(fallbackUrl);

    const QString type = root[QStringLiteral("_type")].toString();
    const QJsonArray entries = root[QStringLiteral("entries")].toArray();
    if (type == QStringLiteral("playlist") || !entries.isEmpty()) {
        info.isPlaylist = true;
        info.playlistCount = root[QStringLiteral("playlist_count")].toInt(entries.size());
        int idx = 1;
        double totalDuration = 0.0;
        for (const auto &val : entries) {
            if (!val.isObject()) continue;
            const auto eObj = val.toObject();
            PlaylistEntry entry;
            entry.index = idx++;
            entry.id = eObj[QStringLiteral("id")].toString();
            entry.title = eObj[QStringLiteral("title")].toString();
            entry.url = eObj[QStringLiteral("url")].toString();
            if (entry.url.isEmpty()) {
                entry.url = eObj[QStringLiteral("webpage_url")].toString();
            }
            entry.durationSeconds = eObj[QStringLiteral("duration")].toDouble(0.0);
            totalDuration += entry.durationSeconds;
            if (info.thumbnailUrl.isEmpty()) {
                info.thumbnailUrl = pickBestThumbnail(eObj);
            }
            info.playlistEntries.append(entry);
        }
        if (info.durationSeconds <= 0.0 && totalDuration > 0.0) {
            info.durationSeconds = totalDuration;
        }
    }

    // Parse formats
    const QJsonArray formatsArr = root[QStringLiteral("formats")].toArray();
    for (const auto &val : formatsArr) {
        const auto fObj = val.toObject();
        VideoFormat f;
        f.formatId = fObj[QStringLiteral("format_id")].toString();
        f.ext = fObj[QStringLiteral("ext")].toString();
        f.vcodec = fObj[QStringLiteral("vcodec")].toString();
        f.acodec = fObj[QStringLiteral("acodec")].toString();
        f.fps = fObj[QStringLiteral("fps")].toDouble(0.0);
        f.tbr = fObj[QStringLiteral("tbr")].toDouble(0.0);
        f.formatNote = fObj[QStringLiteral("format_note")].toString();

        // Filter out storyboards/images that aren't media formats
        if (f.ext == QStringLiteral("mhtml") || f.formatNote.contains(QStringLiteral("storyboard"), Qt::CaseInsensitive)) {
            continue;
        }

        const int width = fObj[QStringLiteral("width")].toInt(0);
        const int height = fObj[QStringLiteral("height")].toInt(0);
        if (width > 0 && height > 0) {
            f.resolution = QStringLiteral("%1x%2").arg(width).arg(height);
        } else {
            f.resolution = fObj[QStringLiteral("resolution")].toString();
        }

        qint64 sz = static_cast<qint64>(fObj[QStringLiteral("filesize")].toDouble(0.0));
        if (sz <= 0) {
            sz = static_cast<qint64>(fObj[QStringLiteral("filesize_approx")].toDouble(0.0));
        }
        f.fileSize = sz;

        info.formats.append(f);
    }

    // Reverse formats so highest quality typically appears first
    std::reverse(info.formats.begin(), info.formats.end());

    // Subtitles
    const QJsonObject subsObj = root[QStringLiteral("subtitles")].toObject();
    info.subtitleLanguages = subsObj.keys();
    info.subtitleLanguages.sort();

    const QJsonObject autoSubsObj = root[QStringLiteral("automatic_captions")].toObject();
    info.autoSubtitleLanguages = autoSubsObj.keys();
    info.autoSubtitleLanguages.sort();

    return info;
}

void YtDlpRunner::fetchMetadata(const QString &ytDlpPath,
                                const QString &url,
                                const QString &cookiesBrowser) {
    cancelMetadataFetch();

    if (ytDlpPath.isEmpty()) {
        emit metadataFetchFailed(QStringLiteral("No se encontró el ejecutable yt-dlp. Instálalo o configúralo en Ajustes."));
        return;
    }

    m_metaUrl = url.trimmed();
    m_metaStdout.clear();
    m_metaStderr.clear();

    m_metaProcess = new QProcess(this);
    QStringList args;
    args << QStringLiteral("--dump-single-json")
         << QStringLiteral("--flat-playlist")
         << QStringLiteral("--no-warnings")
         << QStringLiteral("--no-colors");

    if (!cookiesBrowser.trimmed().isEmpty()) {
        args << QStringLiteral("--cookies-from-browser") << cookiesBrowser.trimmed();
    }

    args << QStringLiteral("--") << m_metaUrl;

    connect(m_metaProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_metaProcess) {
            m_metaStdout.append(m_metaProcess->readAllStandardOutput());
        }
    });

    connect(m_metaProcess, &QProcess::readyReadStandardError, this, [this]() {
        if (m_metaProcess) {
            m_metaStderr.append(m_metaProcess->readAllStandardError());
        }
    });

    connect(m_metaProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (!m_metaProcess) return;
        if (err == QProcess::FailedToStart) {
            emit metadataFetchFailed(QStringLiteral("No se pudo iniciar yt-dlp: %1").arg(m_metaProcess->errorString()));
            m_metaProcess->deleteLater();
            m_metaProcess = nullptr;
        }
    });

    connect(m_metaProcess, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        if (!m_metaProcess) return;
        m_metaStdout.append(m_metaProcess->readAllStandardOutput());
        m_metaStderr.append(m_metaProcess->readAllStandardError());
        m_metaProcess->deleteLater();
        m_metaProcess = nullptr;

        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            QString errMsg = QString::fromUtf8(m_metaStderr).trimmed();
            if (errMsg.isEmpty()) {
                errMsg = QStringLiteral("yt-dlp finalizó con código %1").arg(exitCode);
            }
            emit metadataFetchFailed(errMsg);
            return;
        }

        QString parseErr;
        auto parsed = parseMediaInfoJson(m_metaStdout, m_metaUrl, &parseErr);
        if (!parsed.has_value()) {
            emit metadataFetchFailed(parseErr);
            return;
        }
        emit metadataFetched(*parsed);
    });

    m_metaProcess->start(ytDlpPath, args);
}

void YtDlpRunner::cancelMetadataFetch() {
    if (m_metaProcess) {
        m_metaProcess->disconnect(this);
        if (m_metaProcess->state() != QProcess::NotRunning) {
            m_metaProcess->kill();
            m_metaProcess->waitForFinished(1000);
        }
        m_metaProcess->deleteLater();
        m_metaProcess = nullptr;
    }
}

void YtDlpRunner::checkVersion(const QString &ytDlpPath) {
    if (ytDlpPath.isEmpty()) {
        emit versionChecked(false, QStringLiteral("No se encontró yt-dlp"));
        return;
    }

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            emit versionChecked(false, proc->errorString());
            proc->deleteLater();
        }
    });
    connect(proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this, proc](int exitCode, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        if (status == QProcess::NormalExit && exitCode == 0 && !out.isEmpty()) {
            emit versionChecked(true, out);
        } else {
            emit versionChecked(false, err.isEmpty() ? QStringLiteral("Error al verificar versión") : err);
        }
    });
    proc->start(ytDlpPath, {QStringLiteral("--version")});
}

} // namespace ytdlp
