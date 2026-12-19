#include "test_core.h"

#include "core/DownloadManager.h"
#include "core/YtDlpRunner.h"
#include "models/DownloadItem.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace ytdlp;

void TestCore::testBuildVideoArgs() {
    DownloadOptions opt;
    opt.mode = DownloadMode::VideoAudio;
    opt.maxResolution = QStringLiteral("1080");
    opt.videoContainer = QStringLiteral("mkv");
    opt.outputDir = QStringLiteral("/tmp/videos");
    opt.outputTemplate = QStringLiteral("%(title)s.%(ext)s");
    opt.embedThumbnail = true;
    opt.embedMetadata = true;
    opt.downloadSubtitles = true;
    opt.downloadAutoSubtitles = true;
    opt.embedSubtitles = true;
    opt.subtitleLanguages = QStringLiteral("es,en");

    const QStringList args = YtDlpRunner::buildCommandArgs(
        QStringLiteral("https://example.com/watch?v=123"), opt, QString(), true);

    QVERIFY(args.contains(QStringLiteral("--no-simulate")));
    QVERIFY(args.contains(QStringLiteral("--continue")));
    QVERIFY(args.contains(QStringLiteral("bv*[height<=1080]+ba/b[height<=1080]/b")));
    QVERIFY(args.contains(QStringLiteral("--merge-output-format")));
    QVERIFY(args.contains(QStringLiteral("mkv")));
    QVERIFY(args.contains(QStringLiteral("--embed-thumbnail")));
    QVERIFY(args.contains(QStringLiteral("--embed-metadata")));
    QVERIFY(args.contains(QStringLiteral("--write-subs")));
    QVERIFY(args.contains(QStringLiteral("--write-auto-subs")));
    QVERIFY(args.contains(QStringLiteral("--embed-subs")));
    QVERIFY(args.contains(QStringLiteral("es,en")));
    QVERIFY(args.contains(QStringLiteral("--no-playlist")));
    QCOMPARE(args.last(), QStringLiteral("https://example.com/watch?v=123"));
}

void TestCore::testBuildAudioArgs() {
    DownloadOptions opt;
    opt.mode = DownloadMode::AudioOnly;
    opt.audioFormat = QStringLiteral("flac");
    opt.audioQuality = QStringLiteral("0");
    opt.embedThumbnail = true;
    opt.embedMetadata = true;
    opt.downloadSubtitles = true;
    opt.embedSubtitles = true; // Should NOT embed subs for audio-only

    const QStringList args = YtDlpRunner::buildCommandArgs(
        QStringLiteral("https://example.com/audio"), opt, QString(), false);

    QVERIFY(args.contains(QStringLiteral("-x")));
    QVERIFY(args.contains(QStringLiteral("--audio-format")));
    QVERIFY(args.contains(QStringLiteral("flac")));
    QVERIFY(args.contains(QStringLiteral("--audio-quality")));
    QVERIFY(!args.contains(QStringLiteral("--embed-subs")));
    QVERIFY(!args.contains(QStringLiteral("--no-simulate")));
}

void TestCore::testBuildAdvancedArgs() {
    DownloadOptions opt;
    opt.mode = DownloadMode::CustomFormat;
    opt.customFormatId = QStringLiteral("137+ba");
    opt.downloadPlaylist = true;
    opt.playlistItems = QStringLiteral("1-3,7");
    opt.cookiesBrowser = QStringLiteral("firefox");
    opt.sponsorBlockMode = SponsorBlockMode::Remove;
    opt.sponsorBlockCategories = {QStringLiteral("sponsor"), QStringLiteral("intro")};
    opt.clipStart = QStringLiteral("00:01:00");
    opt.clipEnd = QStringLiteral("00:02:30");
    opt.rateLimit = QStringLiteral("2M");
    opt.customArgs = QStringLiteral("--split-chapters --geo-bypass");

    const QStringList args = YtDlpRunner::buildCommandArgs(
        QStringLiteral("https://example.com/list"), opt, QStringLiteral("/usr/bin/ffmpeg"), false);

    QVERIFY(args.contains(QStringLiteral("--ffmpeg-location")));
    QVERIFY(args.contains(QStringLiteral("/usr/bin/ffmpeg")));
    QVERIFY(args.contains(QStringLiteral("137+ba")));
    QVERIFY(args.contains(QStringLiteral("--yes-playlist")));
    QVERIFY(args.contains(QStringLiteral("-I")));
    QVERIFY(args.contains(QStringLiteral("1-3,7")));
    QVERIFY(args.contains(QStringLiteral("--cookies-from-browser")));
    QVERIFY(args.contains(QStringLiteral("firefox")));
    QVERIFY(args.contains(QStringLiteral("--sponsorblock-remove")));
    QVERIFY(args.contains(QStringLiteral("sponsor,intro")));
    QVERIFY(args.contains(QStringLiteral("--download-sections")));
    QVERIFY(args.contains(QStringLiteral("*00:01:00-00:02:30")));
    QVERIFY(args.contains(QStringLiteral("--force-keyframes-at-cuts")));
    QVERIFY(args.contains(QStringLiteral("-r")));
    QVERIFY(args.contains(QStringLiteral("2M")));
    QVERIFY(args.contains(QStringLiteral("--split-chapters")));
    QVERIFY(args.contains(QStringLiteral("--geo-bypass")));
}

void TestCore::testParseProgressLines() {
    const auto p1 = YtDlpRunner::parseProgressLine(
        QStringLiteral("YTDLP_PROG| 47.3%| 6.20MiB/s|00:12| 120.50MiB|downloading"));
    QVERIFY(p1.has_value());
    QCOMPARE(p1->percent, 47.3);
    QCOMPARE(p1->speed, QStringLiteral("6.20MiB/s"));
    QCOMPARE(p1->eta, QStringLiteral("00:12"));
    QCOMPARE(p1->totalSize, QStringLiteral("120.50MiB"));
    QCOMPARE(p1->status, QStringLiteral("downloading"));

    const auto p2 = YtDlpRunner::parseProgressLine(
        QStringLiteral("[download]  82.5% of ~ 54.10MiB at  3.10MiB/s ETA 00:03"));
    QVERIFY(p2.has_value());
    QCOMPARE(p2->percent, 82.5);
    QCOMPARE(p2->totalSize, QStringLiteral("54.10MiB"));
    QCOMPARE(p2->speed, QStringLiteral("3.10MiB/s"));
    QCOMPARE(p2->eta, QStringLiteral("00:03"));

    QVERIFY(!YtDlpRunner::parseProgressLine(QStringLiteral("[info] Downloading 1 format")).has_value());
}

void TestCore::testParseDestinationAndStage() {
    const auto d1 = YtDlpRunner::parseDestinationLine(QStringLiteral("YTDLP_DEST|/home/user/video.mp4"));
    QVERIFY(d1.has_value());
    QCOMPARE(*d1, QStringLiteral("/home/user/video.mp4"));

    const auto d2 = YtDlpRunner::parseDestinationLine(
        QStringLiteral(R"re([Merger] Merging formats into "/tmp/test movie.mkv")re"));
    QVERIFY(d2.has_value());
    QCOMPARE(*d2, QStringLiteral("/tmp/test movie.mkv"));

    const auto d3 = YtDlpRunner::parseDestinationLine(
        QStringLiteral("[ExtractAudio] Destination: /tmp/song.mp3"));
    QVERIFY(d3.has_value());
    QCOMPARE(*d3, QStringLiteral("/tmp/song.mp3"));

    const auto s1 = YtDlpRunner::parseStageDetail(QStringLiteral("[SponsorBlock] Removing sponsor segments"));
    QVERIFY(s1.has_value());
    QVERIFY(s1->contains(QStringLiteral("SponsorBlock")));

    const auto s2 = YtDlpRunner::parseStageDetail(QStringLiteral("[download] Downloading item 3 of 12"));
    QVERIFY(s2.has_value());
    QCOMPARE(*s2, QStringLiteral("Elemento 3 de 12"));
}

void TestCore::testParseMediaInfoSingleVideo() {
    const QByteArray json = R"json({
        "id": "abc123",
        "title": "Demo Video",
        "uploader": "Test Channel",
        "duration": 185,
        "thumbnail": "https://img.example.com/thumb.jpg",
        "formats": [
            {"format_id": "sb0", "ext": "mhtml", "format_note": "storyboard"},
            {"format_id": "251", "ext": "webm", "vcodec": "none", "acodec": "opus", "tbr": 128.5, "filesize": 3145728},
            {"format_id": "137", "ext": "mp4", "width": 1920, "height": 1080, "fps": 60, "vcodec": "avc1", "acodec": "none", "filesize": 52428800}
        ],
        "subtitles": {"es": [{}], "en": [{}]},
        "automatic_captions": {"fr": [{}]}
    })json";

    QString err;
    const auto info = YtDlpRunner::parseMediaInfoJson(json, QStringLiteral("https://example.com/v"), &err);
    QVERIFY2(info.has_value(), qPrintable(err));
    QCOMPARE(info->title, QStringLiteral("Demo Video"));
    QCOMPARE(info->uploader, QStringLiteral("Test Channel"));
    QCOMPARE(info->formattedDuration(), QStringLiteral("03:05"));
    QVERIFY(!info->isPlaylist);
    QCOMPARE(info->formats.size(), 2); // storyboard skipped
    // Reversed order: 137 first, 251 second
    QCOMPARE(info->formats[0].formatId, QStringLiteral("137"));
    QVERIFY(info->formats[0].isVideoOnly());
    QCOMPARE(info->formats[0].resolution, QStringLiteral("1920x1080"));
    QCOMPARE(info->formats[1].formatId, QStringLiteral("251"));
    QVERIFY(info->formats[1].isAudioOnly());
    QCOMPARE(info->subtitleLanguages, QStringList({QStringLiteral("en"), QStringLiteral("es")}));
    QCOMPARE(info->autoSubtitleLanguages, QStringList({QStringLiteral("fr")}));
}

void TestCore::testParseMediaInfoPlaylist() {
    const QByteArray json = R"json({
        "_type": "playlist",
        "id": "PL999",
        "title": "Mi Playlist",
        "uploader": "Autor",
        "playlist_count": 2,
        "entries": [
            {"id": "v1", "title": "Primero", "duration": 60, "thumbnail": "https://img/1.jpg"},
            {"id": "v2", "title": "Segundo", "duration": 120}
        ]
    })json";

    const auto info = YtDlpRunner::parseMediaInfoJson(json, QStringLiteral("https://example.com/pl"));
    QVERIFY(info.has_value());
    QVERIFY(info->isPlaylist);
    QCOMPARE(info->playlistCount, 2);
    QCOMPARE(info->playlistEntries.size(), 2);
    QCOMPARE(info->durationSeconds, 180.0);
    QCOMPARE(info->thumbnailUrl, QStringLiteral("https://img/1.jpg"));
}

void TestCore::testDownloadManagerEndToEnd() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString fakeOutFile = tempDir.filePath(QStringLiteral("output.mp4"));
#ifdef Q_OS_WIN
    const QString fakeBin = tempDir.filePath(QStringLiteral("fake-yt-dlp.cmd"));
    {
        QFile script(fakeBin);
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Truncate));
        const QByteArray content = QStringLiteral(
            "@echo off\r\n"
            "echo YTDLP_PROG^| 25.0%%^| 4.0MiB/s^|00:05^| 10.0MiB^|downloading\r\n"
            "echo YTDLP_PROG^|100.0%%^| 5.0MiB/s^|00:00^| 10.0MiB^|finished\r\n"
            "echo [Merger] Merging formats into \"%1\"\r\n"
            "echo YTDLP_DEST^|%1\r\n"
            "exit /b 0\r\n").arg(fakeOutFile).toUtf8();
        script.write(content);
        script.close();
    }
#else
    const QString fakeBin = tempDir.filePath(QStringLiteral("fake-yt-dlp.sh"));
    {
        QFile script(fakeBin);
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Truncate));
        const QByteArray content = QStringLiteral(
            "#!/usr/bin/env bash\n"
            "echo 'YTDLP_PROG| 25.0%| 4.0MiB/s|00:05| 10.0MiB|downloading'\n"
            "echo 'YTDLP_PROG|100.0%| 5.0MiB/s|00:00| 10.0MiB|finished'\n"
            "echo '[Merger] Merging formats into \"%1\"'\n"
            "echo 'YTDLP_DEST|%1'\n"
            "exit 0\n").arg(fakeOutFile).toUtf8();
        script.write(content);
        script.close();
        QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    }
#endif

    const QString histFile = tempDir.filePath(QStringLiteral("history.json"));

    DownloadManager mgr;
    mgr.setYtDlpPath(fakeBin);
    mgr.setHistoryFilePath(histFile);
    mgr.setMaxConcurrent(1);

    QSignalSpy finishedSpy(&mgr, &DownloadManager::taskFinished);

    DownloadOptions opt;
    opt.outputDir = tempDir.path();
    const QString taskId = mgr.enqueue(
        QStringLiteral("https://example.com/video"), opt, QStringLiteral("Test Video"));

    QVERIFY(finishedSpy.wait(5000));
    QCOMPARE(finishedSpy.count(), 1);

    const auto task = mgr.taskById(taskId);
    QVERIFY(task.has_value());
    QCOMPARE(task->status, TaskStatus::Completed);
    QCOMPARE(task->progress, 100.0);
    QCOMPARE(task->destinationFile, fakeOutFile);
    QCOMPARE(mgr.history().size(), 1);

    // Verify history persists across instances
    DownloadManager mgr2;
    mgr2.setHistoryFilePath(histFile);
    mgr2.loadHistory();
    QCOMPARE(mgr2.history().size(), 1);
    QCOMPARE(mgr2.history().first().title, QStringLiteral("Test Video"));
    QCOMPARE(mgr2.history().first().destinationFile, fakeOutFile);
}

QTEST_MAIN(TestCore)
