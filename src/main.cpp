#include "models/DownloadItem.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("yt-dlp-qt"));
    app.setApplicationDisplayName(QStringLiteral("yt-dlp Qt"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    app.setOrganizationName(QStringLiteral("yt-dlp-qt"));
    app.setWindowIcon(QIcon(QStringLiteral(":/app_icon.svg")));

    qRegisterMetaType<ytdlp::MediaInfo>("ytdlp::MediaInfo");
    qRegisterMetaType<ytdlp::DownloadTask>("ytdlp::DownloadTask");

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Interfaz cómoda en Qt6 para yt-dlp"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("url"), QStringLiteral("URL opcional para analizar al abrir."));
    parser.process(app);

    ytdlp::MainWindow window;
    window.show();

    const QStringList posArgs = parser.positionalArguments();
    if (!posArgs.isEmpty()) {
        window.setInitialUrl(posArgs.first());
    }

    return app.exec();
}
