#include "ui/SettingsDialog.h"

#include "core/YtDlpRunner.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace ytdlp {

AppSettings AppSettings::load() {
    QSettings s;
    AppSettings cfg;
    cfg.ytDlpPath = s.value(QStringLiteral("paths/ytDlp")).toString();
    if (cfg.ytDlpPath.isEmpty()) {
        cfg.ytDlpPath = YtDlpRunner::detectYtDlpPath();
    }
    cfg.ffmpegPath = s.value(QStringLiteral("paths/ffmpeg")).toString();
    if (cfg.ffmpegPath.isEmpty()) {
        cfg.ffmpegPath = YtDlpRunner::detectFfmpegPath();
    }
    cfg.defaultOutputDir = s.value(
        QStringLiteral("downloads/outputDir"),
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString();
    cfg.defaultOutputTemplate = s.value(
        QStringLiteral("downloads/outputTemplate"),
        QStringLiteral("%(title)s [%(id)s].%(ext)s")).toString();
    cfg.maxConcurrentDownloads = s.value(QStringLiteral("downloads/maxConcurrent"), 2).toInt();
    cfg.defaultCookiesBrowser = s.value(QStringLiteral("downloads/cookiesBrowser")).toString();
    cfg.autoAnalyzeOnPaste = s.value(QStringLiteral("ui/autoAnalyzeOnPaste"), true).toBool();
    cfg.notifyOnComplete = s.value(QStringLiteral("ui/notifyOnComplete"), true).toBool();
    return cfg;
}

void AppSettings::save() const {
    QSettings s;
    s.setValue(QStringLiteral("paths/ytDlp"), ytDlpPath);
    s.setValue(QStringLiteral("paths/ffmpeg"), ffmpegPath);
    s.setValue(QStringLiteral("downloads/outputDir"), defaultOutputDir);
    s.setValue(QStringLiteral("downloads/outputTemplate"), defaultOutputTemplate);
    s.setValue(QStringLiteral("downloads/maxConcurrent"), maxConcurrentDownloads);
    s.setValue(QStringLiteral("downloads/cookiesBrowser"), defaultCookiesBrowser);
    s.setValue(QStringLiteral("ui/autoAnalyzeOnPaste"), autoAnalyzeOnPaste);
    s.setValue(QStringLiteral("ui/notifyOnComplete"), notifyOnComplete);
}

SettingsDialog::SettingsDialog(const AppSettings &current, QWidget *parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Ajustes — yt-dlp Qt"));
    setMinimumWidth(560);

    auto *mainLayout = new QVBoxLayout(this);

    // Binaries group
    auto *binGroup = new QGroupBox(QStringLiteral("Herramientas externas"), this);
    auto *binForm = new QFormLayout(binGroup);

    auto *ytRow = new QHBoxLayout();
    m_ytDlpEdit = new QLineEdit(current.ytDlpPath, this);
    m_ytDlpEdit->setPlaceholderText(QStringLiteral("/usr/bin/yt-dlp"));
    auto *ytBrowseBtn = new QPushButton(QStringLiteral("Explorar..."), this);
    auto *ytTestBtn = new QPushButton(QStringLiteral("Probar"), this);
    ytRow->addWidget(m_ytDlpEdit, 1);
    ytRow->addWidget(ytBrowseBtn);
    ytRow->addWidget(ytTestBtn);
    binForm->addRow(QStringLiteral("Ejecutable yt-dlp:"), ytRow);

    auto *ffRow = new QHBoxLayout();
    m_ffmpegEdit = new QLineEdit(current.ffmpegPath, this);
    m_ffmpegEdit->setPlaceholderText(QStringLiteral("/usr/bin/ffmpeg"));
    auto *ffBrowseBtn = new QPushButton(QStringLiteral("Explorar..."), this);
    auto *detectBtn = new QPushButton(QStringLiteral("Auto-detectar"), this);
    ffRow->addWidget(m_ffmpegEdit, 1);
    ffRow->addWidget(ffBrowseBtn);
    ffRow->addWidget(detectBtn);
    binForm->addRow(QStringLiteral("Ejecutable ffmpeg:"), ffRow);

    m_testStatusLabel = new QLabel(this);
    m_testStatusLabel->setWordWrap(true);
    binForm->addRow(QString(), m_testStatusLabel);

    mainLayout->addWidget(binGroup);

    // Downloads group
    auto *dlGroup = new QGroupBox(QStringLiteral("Descargas"), this);
    auto *dlForm = new QFormLayout(dlGroup);

    auto *dirRow = new QHBoxLayout();
    m_outputDirEdit = new QLineEdit(current.defaultOutputDir, this);
    auto *dirBrowseBtn = new QPushButton(QStringLiteral("Explorar..."), this);
    dirRow->addWidget(m_outputDirEdit, 1);
    dirRow->addWidget(dirBrowseBtn);
    dlForm->addRow(QStringLiteral("Carpeta predeterminada:"), dirRow);

    m_templateCombo = new QComboBox(this);
    m_templateCombo->setEditable(true);
    m_templateCombo->addItems({
        QStringLiteral("%(title)s [%(id)s].%(ext)s"),
        QStringLiteral("%(title)s.%(ext)s"),
        QStringLiteral("%(uploader)s - %(title)s.%(ext)s"),
        QStringLiteral("%(playlist_index)02d - %(title)s.%(ext)s")
    });
    m_templateCombo->setCurrentText(current.defaultOutputTemplate);
    dlForm->addRow(QStringLiteral("Plantilla de nombre:"), m_templateCombo);

    m_concurrentSpin = new QSpinBox(this);
    m_concurrentSpin->setRange(1, 8);
    m_concurrentSpin->setValue(current.maxConcurrentDownloads);
    dlForm->addRow(QStringLiteral("Descargas simultáneas:"), m_concurrentSpin);

    m_cookiesCombo = new QComboBox(this);
    m_cookiesCombo->addItem(QStringLiteral("Ninguno"), QString());
    const QStringList browsers = {
        QStringLiteral("firefox"), QStringLiteral("chrome"), QStringLiteral("chromium"),
        QStringLiteral("brave"), QStringLiteral("edge"), QStringLiteral("vivaldi"), QStringLiteral("opera")
    };
    for (const auto &b : browsers) {
        m_cookiesCombo->addItem(b, b);
    }
    const int cookieIdx = m_cookiesCombo->findData(current.defaultCookiesBrowser);
    m_cookiesCombo->setCurrentIndex(cookieIdx >= 0 ? cookieIdx : 0);
    dlForm->addRow(QStringLiteral("Cookies predeterminadas:"), m_cookiesCombo);

    mainLayout->addWidget(dlGroup);

    // UI group
    auto *uiGroup = new QGroupBox(QStringLiteral("Comportamiento"), this);
    auto *uiLayout = new QVBoxLayout(uiGroup);
    m_autoAnalyzeCheck = new QCheckBox(QStringLiteral("Analizar URL automáticamente al pulsar «Pegar»"), this);
    m_autoAnalyzeCheck->setChecked(current.autoAnalyzeOnPaste);
    m_notifyCheck = new QCheckBox(QStringLiteral("Mostrar notificación al finalizar descargas"), this);
    m_notifyCheck->setChecked(current.notifyOnComplete);
    uiLayout->addWidget(m_autoAnalyzeCheck);
    uiLayout->addWidget(m_notifyCheck);
    mainLayout->addWidget(uiGroup);

    // Buttons
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(buttons);

    connect(ytBrowseBtn, &QPushButton::clicked, this, &SettingsDialog::browseYtDlp);
    connect(ffBrowseBtn, &QPushButton::clicked, this, &SettingsDialog::browseFfmpeg);
    connect(dirBrowseBtn, &QPushButton::clicked, this, &SettingsDialog::browseOutputDir);
    connect(detectBtn, &QPushButton::clicked, this, &SettingsDialog::autoDetectBinaries);
    connect(ytTestBtn, &QPushButton::clicked, this, &SettingsDialog::testYtDlpBinary);
}

AppSettings SettingsDialog::settings() const {
    AppSettings cfg;
    cfg.ytDlpPath = m_ytDlpEdit->text().trimmed();
    cfg.ffmpegPath = m_ffmpegEdit->text().trimmed();
    cfg.defaultOutputDir = m_outputDirEdit->text().trimmed();
    cfg.defaultOutputTemplate = m_templateCombo->currentText().trimmed();
    cfg.maxConcurrentDownloads = m_concurrentSpin->value();
    cfg.defaultCookiesBrowser = m_cookiesCombo->currentData().toString();
    cfg.autoAnalyzeOnPaste = m_autoAnalyzeCheck->isChecked();
    cfg.notifyOnComplete = m_notifyCheck->isChecked();
    return cfg;
}

void SettingsDialog::browseYtDlp() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Seleccionar ejecutable yt-dlp"), m_ytDlpEdit->text());
    if (!path.isEmpty()) {
        m_ytDlpEdit->setText(path);
    }
}

void SettingsDialog::browseFfmpeg() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Seleccionar ejecutable ffmpeg"), m_ffmpegEdit->text());
    if (!path.isEmpty()) {
        m_ffmpegEdit->setText(path);
    }
}

void SettingsDialog::browseOutputDir() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Seleccionar carpeta de descargas"), m_outputDirEdit->text());
    if (!dir.isEmpty()) {
        m_outputDirEdit->setText(dir);
    }
}

void SettingsDialog::autoDetectBinaries() {
    const QString yt = YtDlpRunner::detectYtDlpPath();
    const QString ff = YtDlpRunner::detectFfmpegPath();
    if (!yt.isEmpty()) {
        m_ytDlpEdit->setText(yt);
    }
    if (!ff.isEmpty()) {
        m_ffmpegEdit->setText(ff);
    }
    if (yt.isEmpty()) {
        m_testStatusLabel->setText(
            QStringLiteral("No se encontró yt-dlp en PATH. Puedes instalarlo con: sudo pacman -S yt-dlp"));
    } else {
        m_testStatusLabel->setText(QStringLiteral("Detectado yt-dlp en: %1").arg(yt));
    }
}

void SettingsDialog::testYtDlpBinary() {
    const QString bin = m_ytDlpEdit->text().trimmed();
    if (bin.isEmpty()) {
        m_testStatusLabel->setText(QStringLiteral("Especifica la ruta a yt-dlp primero."));
        return;
    }
    QProcess proc;
    proc.start(bin, {QStringLiteral("--version")});
    if (!proc.waitForFinished(5000)) {
        m_testStatusLabel->setText(QStringLiteral("No se pudo ejecutar yt-dlp: %1").arg(proc.errorString()));
        return;
    }
    if (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
        const QString ver = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        m_testStatusLabel->setText(QStringLiteral("yt-dlp funciona correctamente (versión %1)").arg(ver));
    } else {
        m_testStatusLabel->setText(
            QStringLiteral("Error al ejecutar yt-dlp: %1")
                .arg(QString::fromUtf8(proc.readAllStandardError()).trimmed()));
    }
}

} // namespace ytdlp
