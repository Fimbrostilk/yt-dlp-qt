#include "ui/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace ytdlp {

namespace {

constexpr int kColQueueTitle = 0;
constexpr int kColQueueStatus = 1;
constexpr int kColQueueProgress = 2;
constexpr int kColQueueSpeed = 3;
constexpr int kColQueueEta = 4;
constexpr int kColQueueSize = 5;
constexpr int kColQueueDetail = 6;

constexpr int kColHistDate = 0;
constexpr int kColHistTitle = 1;
constexpr int kColHistStatus = 2;
constexpr int kColHistSize = 3;
constexpr int kColHistFile = 4;

QIcon themeIcon(const QString &name, QStyle::StandardPixmap fallback = QStyle::SP_CustomBase) {
    QIcon icon = QIcon::fromTheme(name);
    if (icon.isNull() && fallback != QStyle::SP_CustomBase) {
        icon = QApplication::style()->standardIcon(fallback);
    }
    return icon;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_settings(AppSettings::load())
    , m_runner(new YtDlpRunner(this))
    , m_manager(new DownloadManager(this))
    , m_netManager(new QNetworkAccessManager(this)) {
    setWindowTitle(QStringLiteral("yt-dlp Qt"));
    setWindowIcon(QIcon(QStringLiteral(":/app_icon.svg")));
    resize(1060, 760);

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_trayIcon = new QSystemTrayIcon(QIcon(QStringLiteral(":/app_icon.svg")), this);
        m_trayIcon->setToolTip(QStringLiteral("yt-dlp Qt"));
        m_trayIcon->show();
    }

    setupMenus();
    setupUi();

    // Connect core signals
    connect(m_runner, &YtDlpRunner::metadataFetched, this, &MainWindow::onMetadataFetched);
    connect(m_runner, &YtDlpRunner::metadataFetchFailed, this, &MainWindow::onMetadataFetchFailed);
    connect(m_runner, &YtDlpRunner::versionChecked, this, &MainWindow::onVersionChecked);

    connect(m_manager, &DownloadManager::taskAdded, this, &MainWindow::onTaskAdded);
    connect(m_manager, &DownloadManager::taskUpdated, this, &MainWindow::onTaskUpdated);
    connect(m_manager, &DownloadManager::taskRemoved, this, &MainWindow::onTaskRemoved);
    connect(m_manager, &DownloadManager::taskLogAppended, this, &MainWindow::onTaskLogAppended);
    connect(m_manager, &DownloadManager::taskFinished, this, &MainWindow::onTaskFinished);
    connect(m_manager, &DownloadManager::historyChanged, this, &MainWindow::refreshHistoryTable);
    connect(m_manager, &DownloadManager::queueStatsChanged, this, &MainWindow::onQueueStatsChanged);

    applySettings();
    m_manager->loadHistory();
    updateModeWidgets();
    updateSponsorBlockWidgets();
    updateSubtitleWidgets();
    updateCommandPreview();
    updateQueueActionButtons();

    // Restore window geometry if saved
    QSettings s;
    if (s.contains(QStringLiteral("window/geometry"))) {
        restoreGeometry(s.value(QStringLiteral("window/geometry")).toByteArray());
    }
}

MainWindow::~MainWindow() = default;

void MainWindow::setInitialUrl(const QString &url) {
    if (!url.trimmed().isEmpty()) {
        m_urlEdit->setText(url.trimmed());
        analyzeUrl();
    }
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_manager->activeDownloadCount() > 0) {
        const auto reply = QMessageBox::question(
            this,
            QStringLiteral("Descargas en curso"),
            QStringLiteral("Hay %1 descarga(s) activa(s). ¿Seguro que deseas salir y detenerlas?")
                .arg(m_manager->activeDownloadCount()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (reply != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }

    QSettings s;
    s.setValue(QStringLiteral("window/geometry"), saveGeometry());

    m_runner->cancelMetadataFetch();
    m_manager->shutdown();
    if (m_trayIcon) {
        m_trayIcon->hide();
    }
    event->accept();
}

void MainWindow::setupMenus() {
    auto *fileMenu = menuBar()->addMenu(QStringLiteral("&Archivo"));

    auto *pasteAct = fileMenu->addAction(
        themeIcon(QStringLiteral("edit-paste")), QStringLiteral("Pegar URL y analizar"),
        QKeySequence(QStringLiteral("Ctrl+Shift+V")), this, &MainWindow::pasteUrl);
    Q_UNUSED(pasteAct);

    fileMenu->addAction(
        themeIcon(QStringLiteral("configure"), QStyle::SP_FileDialogDetailedView),
        QStringLiteral("&Ajustes..."), QKeySequence::Preferences, this, &MainWindow::openSettings);
    fileMenu->addSeparator();
    fileMenu->addAction(
        themeIcon(QStringLiteral("application-exit"), QStyle::SP_DialogCloseButton),
        QStringLiteral("&Salir"), QKeySequence::Quit, this, &QWidget::close);

    auto *dlMenu = menuBar()->addMenu(QStringLiteral("&Descargas"));
    dlMenu->addAction(
        themeIcon(QStringLiteral("media-playback-pause"), QStyle::SP_MediaPause),
        QStringLiteral("Pausar todo"), this, [this]() { m_manager->pauseAll(); });
    dlMenu->addAction(
        themeIcon(QStringLiteral("media-playback-start"), QStyle::SP_MediaPlay),
        QStringLiteral("Reanudar todo"), this, [this]() { m_manager->resumeAll(); });
    dlMenu->addSeparator();
    dlMenu->addAction(
        themeIcon(QStringLiteral("edit-clear"), QStyle::SP_DialogResetButton),
        QStringLiteral("Limpiar finalizados de la cola"), this, [this]() { m_manager->clearFinishedTasks(); });

    auto *helpMenu = menuBar()->addMenu(QStringLiteral("A&yuda"));
    helpMenu->addAction(
        themeIcon(QStringLiteral("view-refresh"), QStyle::SP_BrowserReload),
        QStringLiteral("Comprobar versión de yt-dlp"),
        this, [this]() { m_runner->checkVersion(m_settings.ytDlpPath); });
    helpMenu->addAction(
        themeIcon(QStringLiteral("help-about"), QStyle::SP_MessageBoxInformation),
        QStringLiteral("Acerca de yt-dlp Qt"), this, &MainWindow::showAboutDialog);
}

void MainWindow::setupUi() {
    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(10, 10, 10, 6);
    rootLayout->setSpacing(8);

    // Warning banner shown when yt-dlp executable is missing
    m_missingBanner = new QFrame(this);
    m_missingBanner->setFrameShape(QFrame::StyledPanel);
    m_missingBanner->setAutoFillBackground(true);
    {
        QPalette pal = m_missingBanner->palette();
        pal.setColor(QPalette::Window, QColor(180, 95, 20, 45));
        m_missingBanner->setPalette(pal);
    }
    auto *bannerLayout = new QHBoxLayout(m_missingBanner);
    bannerLayout->setContentsMargins(12, 8, 12, 8);
    auto *warnIcon = new QLabel(m_missingBanner);
    warnIcon->setPixmap(QApplication::style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(22, 22));
#ifdef Q_OS_WIN
    auto *warnText = new QLabel(
        QStringLiteral("<b>No se encontró yt-dlp en el sistema.</b> Instálalo (ej. <code>winget install yt-dlp.yt-dlp</code>), colócalo junto al ejecutable o selecciona su ruta en Ajustes."),
        m_missingBanner);
#else
    auto *warnText = new QLabel(
        QStringLiteral("<b>No se encontró yt-dlp en el sistema.</b> Instálalo (ej. <code>sudo pacman -S yt-dlp</code>) o selecciona su ruta en Ajustes."),
        m_missingBanner);
#endif
    warnText->setWordWrap(true);
    auto *copyInstallBtn = new QPushButton(QStringLiteral("Copiar comando"), m_missingBanner);
    auto *openSettingsBtn = new QPushButton(QStringLiteral("Ajustes..."), m_missingBanner);
    connect(copyInstallBtn, &QPushButton::clicked, this, &MainWindow::copyInstallCommand);
    connect(openSettingsBtn, &QPushButton::clicked, this, &MainWindow::openSettings);
    bannerLayout->addWidget(warnIcon);
    bannerLayout->addWidget(warnText, 1);
    bannerLayout->addWidget(copyInstallBtn);
    bannerLayout->addWidget(openSettingsBtn);
    m_missingBanner->hide();
    rootLayout->addWidget(m_missingBanner);

    // Main tab widget
    m_mainTabs = new QTabWidget(this);
    m_mainTabs->setDocumentMode(true);
    m_mainTabs->addTab(createDownloadTab(), themeIcon(QStringLiteral("download"), QStyle::SP_ArrowDown),
                       QStringLiteral("Nueva descarga"));
    m_mainTabs->addTab(createQueueTab(), themeIcon(QStringLiteral("view-list-details"), QStyle::SP_FileDialogListView),
                       QStringLiteral("Cola de descargas"));
    m_mainTabs->addTab(createHistoryTab(), themeIcon(QStringLiteral("view-history"), QStyle::SP_FileDialogInfoView),
                       QStringLiteral("Historial"));

    rootLayout->addWidget(m_mainTabs, 1);
    setCentralWidget(central);

    // Status bar
    m_statusVersionLabel = new QLabel(QStringLiteral("Comprobando yt-dlp..."), this);
    m_statusQueueLabel = new QLabel(QStringLiteral("Activas: 0 | En cola: 0"), this);
    statusBar()->addPermanentWidget(m_statusQueueLabel);
    statusBar()->addPermanentWidget(m_statusVersionLabel);
}

QWidget *MainWindow::createDownloadTab() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(6, 10, 6, 6);
    layout->setSpacing(10);

    // 1. URL bar
    auto *urlRow = new QHBoxLayout();
    urlRow->setSpacing(6);

    m_urlEdit = new QLineEdit(page);
    m_urlEdit->setPlaceholderText(QStringLiteral("Pega aquí la URL de YouTube, Twitch, Vimeo, playlist o cualquier sitio compatible..."));
    m_urlEdit->setClearButtonEnabled(true);
    m_urlEdit->setMinimumHeight(34);

    m_pasteBtn = new QPushButton(themeIcon(QStringLiteral("edit-paste")), QStringLiteral("Pegar"), page);
    m_pasteBtn->setMinimumHeight(34);

    m_analyzeBtn = new QPushButton(themeIcon(QStringLiteral("edit-find"), QStyle::SP_FileDialogContentsView),
                                   QStringLiteral("Analizar"), page);
    m_analyzeBtn->setMinimumHeight(34);

    m_enqueueBtn = new QPushButton(themeIcon(QStringLiteral("list-add"), QStyle::SP_ArrowDown),
                                   QStringLiteral("Añadir a la cola"), page);
    m_enqueueBtn->setMinimumHeight(34);
    m_enqueueBtn->setDefault(true);
    {
        QFont f = m_enqueueBtn->font();
        f.setBold(true);
        m_enqueueBtn->setFont(f);
    }

    urlRow->addWidget(m_urlEdit, 1);
    urlRow->addWidget(m_pasteBtn);
    urlRow->addWidget(m_analyzeBtn);
    urlRow->addWidget(m_enqueueBtn);
    layout->addLayout(urlRow);

    m_fetchProgress = new QProgressBar(page);
    m_fetchProgress->setRange(0, 0);
    m_fetchProgress->setMaximumHeight(4);
    m_fetchProgress->setTextVisible(false);
    m_fetchProgress->hide();
    layout->addWidget(m_fetchProgress);

    connect(m_urlEdit, &QLineEdit::returnPressed, this, &MainWindow::analyzeUrl);
    connect(m_urlEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);
    connect(m_pasteBtn, &QPushButton::clicked, this, &MainWindow::pasteUrl);
    connect(m_analyzeBtn, &QPushButton::clicked, this, &MainWindow::analyzeUrl);
    connect(m_enqueueBtn, &QPushButton::clicked, this, &MainWindow::enqueueCurrentUrl);

    // 2. Preview Card
    auto *previewFrame = new QFrame(page);
    previewFrame->setFrameShape(QFrame::StyledPanel);
    auto *previewLayout = new QHBoxLayout(previewFrame);
    previewLayout->setContentsMargins(10, 10, 10, 10);
    previewLayout->setSpacing(14);

    m_thumbLabel = new QLabel(previewFrame);
    m_thumbLabel->setFixedSize(224, 126);
    m_thumbLabel->setAlignment(Qt::AlignCenter);
    m_thumbLabel->setFrameShape(QFrame::StyledPanel);
    m_thumbLabel->setText(QStringLiteral("Vista previa"));
    previewLayout->addWidget(m_thumbLabel);

    auto *infoCol = new QVBoxLayout();
    infoCol->setSpacing(4);

    m_titleLabel = new QLabel(QStringLiteral("Pega una URL y pulsa «Analizar» para ver los detalles (o añade directamente a la cola)."), previewFrame);
    m_titleLabel->setWordWrap(true);
    {
        QFont f = m_titleLabel->font();
        f.setPointSize(f.pointSize() + 2);
        f.setBold(true);
        m_titleLabel->setFont(f);
    }

    m_metaSubLabel = new QLabel(previewFrame);
    m_metaSubLabel->setWordWrap(true);

    m_playlistBadge = new QLabel(previewFrame);
    m_playlistBadge->hide();

    // Playlist options widget (shown when a playlist is detected or manually enabled)
    m_playlistControls = new QWidget(previewFrame);
    auto *plLayout = new QVBoxLayout(m_playlistControls);
    plLayout->setContentsMargins(0, 4, 0, 0);
    plLayout->setSpacing(4);

    auto *plTopRow = new QHBoxLayout();
    m_downloadPlaylistCheck = new QCheckBox(QStringLiteral("Descargar playlist completa"), m_playlistControls);
    m_playlistItemsEdit = new QLineEdit(m_playlistControls);
    m_playlistItemsEdit->setPlaceholderText(QStringLiteral("Elementos (ej. 1-5,8 o vacío = todos)"));
    m_playlistItemsEdit->setEnabled(false);
    plTopRow->addWidget(m_downloadPlaylistCheck);
    plTopRow->addWidget(m_playlistItemsEdit, 1);
    plLayout->addLayout(plTopRow);

    m_playlistList = new QListWidget(m_playlistControls);
    m_playlistList->setMaximumHeight(90);
    m_playlistList->hide();
    plLayout->addWidget(m_playlistList);

    connect(m_downloadPlaylistCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_playlistItemsEdit->setEnabled(checked);
        updateCommandPreview();
    });
    connect(m_playlistItemsEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);

    infoCol->addWidget(m_titleLabel);
    infoCol->addWidget(m_metaSubLabel);
    infoCol->addWidget(m_playlistBadge);
    infoCol->addWidget(m_playlistControls);
    infoCol->addStretch();

    previewLayout->addLayout(infoCol, 1);
    layout->addWidget(previewFrame);

    // 3. Options sub-tabs
    auto *optTabs = new QTabWidget(page);

    // --- Sub-tab A: Calidad y destino ---
    auto *basicTab = new QWidget(optTabs);
    auto *basicLayout = new QVBoxLayout(basicTab);
    basicLayout->setSpacing(10);

    // Mode radio buttons
    auto *modeGroup = new QGroupBox(QStringLiteral("Modo de descarga"), basicTab);
    auto *modeRow = new QHBoxLayout(modeGroup);
    m_modeVideoRadio = new QRadioButton(QStringLiteral("Video + Audio"), modeGroup);
    m_modeAudioRadio = new QRadioButton(QStringLiteral("Solo Audio (extraer)"), modeGroup);
    m_modeCustomRadio = new QRadioButton(QStringLiteral("Formato específico (ID)"), modeGroup);
    m_modeVideoRadio->setChecked(true);

    auto *modeBtnGroup = new QButtonGroup(this);
    modeBtnGroup->addButton(m_modeVideoRadio);
    modeBtnGroup->addButton(m_modeAudioRadio);
    modeBtnGroup->addButton(m_modeCustomRadio);
    modeRow->addWidget(m_modeVideoRadio);
    modeRow->addWidget(m_modeAudioRadio);
    modeRow->addWidget(m_modeCustomRadio);
    modeRow->addStretch();
    basicLayout->addWidget(modeGroup);

    // Stacked mode settings
    m_modeStack = new QStackedWidget(basicTab);

    // Page 0: Video + Audio
    auto *videoPage = new QWidget(m_modeStack);
    auto *videoForm = new QFormLayout(videoPage);
    videoForm->setContentsMargins(0, 0, 0, 0);
    m_resolutionCombo = new QComboBox(videoPage);
    m_resolutionCombo->addItem(QStringLiteral("Mejor calidad disponible"), QStringLiteral("best"));
    m_resolutionCombo->addItem(QStringLiteral("4K Ultra HD (2160p)"), QStringLiteral("2160"));
    m_resolutionCombo->addItem(QStringLiteral("2K QHD (1440p)"), QStringLiteral("1440"));
    m_resolutionCombo->addItem(QStringLiteral("Full HD (1080p)"), QStringLiteral("1080"));
    m_resolutionCombo->addItem(QStringLiteral("HD (720p)"), QStringLiteral("720"));
    m_resolutionCombo->addItem(QStringLiteral("SD (480p)"), QStringLiteral("480"));
    m_resolutionCombo->addItem(QStringLiteral("Baja (360p)"), QStringLiteral("360"));

    m_containerCombo = new QComboBox(videoPage);
    m_containerCombo->addItem(QStringLiteral("MP4 (máxima compatibilidad)"), QStringLiteral("mp4"));
    m_containerCombo->addItem(QStringLiteral("MKV (Matroska)"), QStringLiteral("mkv"));
    m_containerCombo->addItem(QStringLiteral("WebM"), QStringLiteral("webm"));
    m_containerCombo->addItem(QStringLiteral("Automático (sin reempaquetar)"), QStringLiteral("auto"));

    videoForm->addRow(QStringLiteral("Resolución máxima:"), m_resolutionCombo);
    videoForm->addRow(QStringLiteral("Contenedor de salida:"), m_containerCombo);
    m_modeStack->addWidget(videoPage);

    // Page 1: Audio only
    auto *audioPage = new QWidget(m_modeStack);
    auto *audioForm = new QFormLayout(audioPage);
    audioForm->setContentsMargins(0, 0, 0, 0);
    m_audioFormatCombo = new QComboBox(audioPage);
    m_audioFormatCombo->addItem(QStringLiteral("MP3"), QStringLiteral("mp3"));
    m_audioFormatCombo->addItem(QStringLiteral("Opus (alta eficiencia)"), QStringLiteral("opus"));
    m_audioFormatCombo->addItem(QStringLiteral("FLAC (sin pérdida)"), QStringLiteral("flac"));
    m_audioFormatCombo->addItem(QStringLiteral("M4A (AAC)"), QStringLiteral("m4a"));
    m_audioFormatCombo->addItem(QStringLiteral("WAV"), QStringLiteral("wav"));

    m_audioQualityCombo = new QComboBox(audioPage);
    m_audioQualityCombo->addItem(QStringLiteral("Mejor calidad (VBR 0)"), QStringLiteral("0"));
    m_audioQualityCombo->addItem(QStringLiteral("320 kbps"), QStringLiteral("320K"));
    m_audioQualityCombo->addItem(QStringLiteral("256 kbps"), QStringLiteral("256K"));
    m_audioQualityCombo->addItem(QStringLiteral("192 kbps"), QStringLiteral("192K"));
    m_audioQualityCombo->addItem(QStringLiteral("128 kbps"), QStringLiteral("128K"));

    audioForm->addRow(QStringLiteral("Formato de audio:"), m_audioFormatCombo);
    audioForm->addRow(QStringLiteral("Calidad / Bitrate:"), m_audioQualityCombo);
    m_modeStack->addWidget(audioPage);

    // Page 2: Custom Format ID
    auto *customPage = new QWidget(m_modeStack);
    auto *customForm = new QFormLayout(customPage);
    customForm->setContentsMargins(0, 0, 0, 0);
    m_customFormatEdit = new QLineEdit(customPage);
    m_customFormatEdit->setPlaceholderText(QStringLiteral("Ej: 137+140, 251, o selecciona en la pestaña «Formatos disponibles»"));
    customForm->addRow(QStringLiteral("Selector de formato (-f):"), m_customFormatEdit);
    m_modeStack->addWidget(customPage);

    basicLayout->addWidget(m_modeStack);

    // Metadata checkboxes
    auto *metaRow = new QHBoxLayout();
    m_embedThumbCheck = new QCheckBox(QStringLiteral("Incrustar carátula / miniatura"), basicTab);
    m_embedThumbCheck->setChecked(true);
    m_embedMetaCheck = new QCheckBox(QStringLiteral("Incrustar metadatos (título, autor, capítulos)"), basicTab);
    m_embedMetaCheck->setChecked(true);
    metaRow->addWidget(m_embedThumbCheck);
    metaRow->addWidget(m_embedMetaCheck);
    metaRow->addStretch();
    basicLayout->addLayout(metaRow);

    // Destination group
    auto *destGroup = new QGroupBox(QStringLiteral("Destino"), basicTab);
    auto *destForm = new QFormLayout(destGroup);

    auto *dirRow = new QHBoxLayout();
    m_outputDirEdit = new QLineEdit(destGroup);
    auto *browseDirBtn = new QPushButton(themeIcon(QStringLiteral("folder-open"), QStyle::SP_DirOpenIcon),
                                         QStringLiteral("Explorar..."), destGroup);
    auto *openDirBtn = new QPushButton(QStringLiteral("Abrir"), destGroup);
    dirRow->addWidget(m_outputDirEdit, 1);
    dirRow->addWidget(browseDirBtn);
    dirRow->addWidget(openDirBtn);
    destForm->addRow(QStringLiteral("Carpeta:"), dirRow);

    m_outputTemplateCombo = new QComboBox(destGroup);
    m_outputTemplateCombo->setEditable(true);
    m_outputTemplateCombo->addItems({
        QStringLiteral("%(title)s [%(id)s].%(ext)s"),
        QStringLiteral("%(title)s.%(ext)s"),
        QStringLiteral("%(uploader)s - %(title)s.%(ext)s"),
        QStringLiteral("%(playlist_index)02d - %(title)s.%(ext)s")
    });
    destForm->addRow(QStringLiteral("Nombre de archivo:"), m_outputTemplateCombo);

    basicLayout->addWidget(destGroup);
    basicLayout->addStretch();

    connect(m_modeVideoRadio, &QRadioButton::toggled, this, &MainWindow::updateModeWidgets);
    connect(m_modeAudioRadio, &QRadioButton::toggled, this, &MainWindow::updateModeWidgets);
    connect(m_modeCustomRadio, &QRadioButton::toggled, this, &MainWindow::updateModeWidgets);
    connect(m_resolutionCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateCommandPreview);
    connect(m_containerCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateCommandPreview);
    connect(m_audioFormatCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateCommandPreview);
    connect(m_audioQualityCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateCommandPreview);
    connect(m_customFormatEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);
    connect(m_embedThumbCheck, &QCheckBox::toggled, this, &MainWindow::updateCommandPreview);
    connect(m_embedMetaCheck, &QCheckBox::toggled, this, &MainWindow::updateCommandPreview);
    connect(m_outputDirEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);
    connect(m_outputTemplateCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateCommandPreview);
    connect(browseDirBtn, &QPushButton::clicked, this, &MainWindow::browseOutputDir);
    connect(openDirBtn, &QPushButton::clicked, this, &MainWindow::openOutputDir);

    optTabs->addTab(basicTab, QStringLiteral("Calidad y destino"));

    // --- Sub-tab B: Formatos disponibles ---
    auto *formatsTab = new QWidget(optTabs);
    auto *formatsLayout = new QVBoxLayout(formatsTab);

    auto *fmtTopRow = new QHBoxLayout();
    m_formatFilterCombo = new QComboBox(formatsTab);
    m_formatFilterCombo->addItem(QStringLiteral("Todos los formatos"), QStringLiteral("all"));
    m_formatFilterCombo->addItem(QStringLiteral("Video + Audio"), QStringLiteral("both"));
    m_formatFilterCombo->addItem(QStringLiteral("Solo Video"), QStringLiteral("video"));
    m_formatFilterCombo->addItem(QStringLiteral("Solo Audio"), QStringLiteral("audio"));

    m_formatSearchEdit = new QLineEdit(formatsTab);
    m_formatSearchEdit->setPlaceholderText(QStringLiteral("Filtrar por codec, resolución, extensión..."));
    m_formatSearchEdit->setClearButtonEnabled(true);

    m_mergeBestAudioCheck = new QCheckBox(QStringLiteral("Combinar con mejor audio (+ba) si es solo video"), formatsTab);
    m_mergeBestAudioCheck->setChecked(true);

    m_useFormatBtn = new QPushButton(QStringLiteral("Usar formato seleccionado"), formatsTab);
    m_useFormatBtn->setEnabled(false);

    fmtTopRow->addWidget(m_formatFilterCombo);
    fmtTopRow->addWidget(m_formatSearchEdit, 1);
    fmtTopRow->addWidget(m_mergeBestAudioCheck);
    fmtTopRow->addWidget(m_useFormatBtn);
    formatsLayout->addLayout(fmtTopRow);

    m_formatsTable = new QTableWidget(0, 9, formatsTab);
    m_formatsTable->setHorizontalHeaderLabels({
        QStringLiteral("ID"), QStringLiteral("Ext"), QStringLiteral("Resolución"),
        QStringLiteral("FPS"), QStringLiteral("Codec Video"), QStringLiteral("Codec Audio"),
        QStringLiteral("Bitrate"), QStringLiteral("Tamaño"), QStringLiteral("Nota")
    });
    m_formatsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_formatsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_formatsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_formatsTable->setAlternatingRowColors(true);
    m_formatsTable->verticalHeader()->setVisible(false);
    m_formatsTable->horizontalHeader()->setStretchLastSection(true);
    formatsLayout->addWidget(m_formatsTable, 1);

    connect(m_formatFilterCombo, &QComboBox::currentIndexChanged, this, &MainWindow::filterFormatsTable);
    connect(m_formatSearchEdit, &QLineEdit::textChanged, this, &MainWindow::filterFormatsTable);
    connect(m_formatsTable, &QTableWidget::itemSelectionChanged, this, [this]() {
        m_useFormatBtn->setEnabled(!m_formatsTable->selectedItems().isEmpty());
    });
    connect(m_formatsTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        applySelectedFormat();
    });
    connect(m_useFormatBtn, &QPushButton::clicked, this, &MainWindow::applySelectedFormat);

    optTabs->addTab(formatsTab, QStringLiteral("Formatos disponibles"));

    // --- Sub-tab C: Subtítulos ---
    auto *subsTab = new QWidget(optTabs);
    auto *subsLayout = new QVBoxLayout(subsTab);

    m_writeSubsCheck = new QCheckBox(QStringLiteral("Descargar subtítulos oficiales"), subsTab);
    m_writeAutoSubsCheck = new QCheckBox(QStringLiteral("Descargar subtítulos generados automáticamente"), subsTab);
    m_embedSubsCheck = new QCheckBox(QStringLiteral("Incrustar subtítulos dentro del video (compatible con MKV/MP4)"), subsTab);

    auto *langRow = new QHBoxLayout();
    langRow->addWidget(new QLabel(QStringLiteral("Idiomas (separados por coma):"), subsTab));
    m_subLangsEdit = new QLineEdit(QStringLiteral("es,en"), subsTab);
    m_subLangsEdit->setPlaceholderText(QStringLiteral("Ej: es,en,es-419,all"));
    langRow->addWidget(m_subLangsEdit, 1);

    subsLayout->addWidget(m_writeSubsCheck);
    subsLayout->addWidget(m_writeAutoSubsCheck);
    subsLayout->addWidget(m_embedSubsCheck);
    subsLayout->addLayout(langRow);

    subsLayout->addWidget(new QLabel(QStringLiteral("Idiomas detectados en el video (doble clic para añadir):"), subsTab));
    m_availableSubsList = new QListWidget(subsTab);
    m_availableSubsList->setSelectionMode(QAbstractItemView::SingleSelection);
    subsLayout->addWidget(m_availableSubsList, 1);

    connect(m_writeSubsCheck, &QCheckBox::toggled, this, &MainWindow::updateSubtitleWidgets);
    connect(m_writeAutoSubsCheck, &QCheckBox::toggled, this, &MainWindow::updateSubtitleWidgets);
    connect(m_embedSubsCheck, &QCheckBox::toggled, this, &MainWindow::updateCommandPreview);
    connect(m_subLangsEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);
    connect(m_availableSubsList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        if (!item) return;
        const QString lang = item->data(Qt::UserRole).toString();
        if (lang.isEmpty()) return;
        QStringList langs = m_subLangsEdit->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (auto &l : langs) l = l.trimmed();
        if (!langs.contains(lang)) {
            langs.append(lang);
            m_subLangsEdit->setText(langs.join(QLatin1Char(',')));
        }
        if (!m_writeSubsCheck->isChecked() && !m_writeAutoSubsCheck->isChecked()) {
            m_writeSubsCheck->setChecked(true);
        }
    });

    optTabs->addTab(subsTab, QStringLiteral("Subtítulos"));

    // --- Sub-tab D: Avanzado ---
    auto *advScroll = new QScrollArea(optTabs);
    advScroll->setWidgetResizable(true);
    advScroll->setFrameShape(QFrame::NoFrame);
    auto *advTab = new QWidget(advScroll);
    auto *advLayout = new QVBoxLayout(advTab);

    auto *advForm = new QFormLayout();

    // Cookies browser
    m_cookiesCombo = new QComboBox(advTab);
    m_cookiesCombo->addItem(QStringLiteral("Ninguno"), QString());
    const QStringList browsers = {
        QStringLiteral("firefox"), QStringLiteral("chrome"), QStringLiteral("chromium"),
        QStringLiteral("brave"), QStringLiteral("edge"), QStringLiteral("vivaldi"), QStringLiteral("opera")
    };
    for (const auto &b : browsers) {
        m_cookiesCombo->addItem(b, b);
    }
    advForm->addRow(QStringLiteral("Cookies del navegador:"), m_cookiesCombo);

    // SponsorBlock
    m_sponsorBlockCombo = new QComboBox(advTab);
    m_sponsorBlockCombo->addItem(QStringLiteral("Desactivado"), static_cast<int>(SponsorBlockMode::Off));
    m_sponsorBlockCombo->addItem(QStringLiteral("Eliminar segmentos patrocinados"), static_cast<int>(SponsorBlockMode::Remove));
    m_sponsorBlockCombo->addItem(QStringLiteral("Marcar como capítulos"), static_cast<int>(SponsorBlockMode::Mark));
    advForm->addRow(QStringLiteral("SponsorBlock:"), m_sponsorBlockCombo);

    m_sbCategoriesWidget = new QWidget(advTab);
    auto *sbGrid = new QGridLayout(m_sbCategoriesWidget);
    sbGrid->setContentsMargins(0, 0, 0, 0);
    const QList<QPair<QString, QString>> sbCats = {
        {QStringLiteral("sponsor"), QStringLiteral("Patrocinio (sponsor)")},
        {QStringLiteral("selfpromo"), QStringLiteral("Autopromoción (selfpromo)")},
        {QStringLiteral("interaction"), QStringLiteral("Recordatorios (interaction)")},
        {QStringLiteral("intro"), QStringLiteral("Intro")},
        {QStringLiteral("outro"), QStringLiteral("Outro")},
        {QStringLiteral("preview"), QStringLiteral("Avance / Resumen")},
        {QStringLiteral("music_offtopic"), QStringLiteral("Sección no musical")},
        {QStringLiteral("filler"), QStringLiteral("Relleno (filler)")}
    };
    for (int i = 0; i < sbCats.size(); ++i) {
        auto *cb = new QCheckBox(sbCats[i].second, m_sbCategoriesWidget);
        if (i < 3) cb->setChecked(true);
        m_sbCategoryChecks.insert(sbCats[i].first, cb);
        sbGrid->addWidget(cb, i / 4, i % 4);
        connect(cb, &QCheckBox::toggled, this, &MainWindow::updateCommandPreview);
    }
    advForm->addRow(QStringLiteral("Categorías SponsorBlock:"), m_sbCategoriesWidget);

    // Time clipping
    auto *clipRow = new QHBoxLayout();
    m_clipStartEdit = new QLineEdit(advTab);
    m_clipStartEdit->setPlaceholderText(QStringLiteral("Inicio (ej. 00:00:30)"));
    m_clipEndEdit = new QLineEdit(advTab);
    m_clipEndEdit->setPlaceholderText(QStringLiteral("Fin (ej. 00:02:15)"));
    clipRow->addWidget(m_clipStartEdit);
    clipRow->addWidget(new QLabel(QStringLiteral("a"), advTab));
    clipRow->addWidget(m_clipEndEdit);
    advForm->addRow(QStringLiteral("Recorte de tiempo:"), clipRow);

    // Rate limit
    m_rateLimitEdit = new QLineEdit(advTab);
    m_rateLimitEdit->setPlaceholderText(QStringLiteral("Ej: 2M, 500K (vacío = sin límite)"));
    advForm->addRow(QStringLiteral("Límite de velocidad:"), m_rateLimitEdit);

    // Custom args
    m_customArgsEdit = new QLineEdit(advTab);
    m_customArgsEdit->setPlaceholderText(QStringLiteral("Flags adicionales de yt-dlp, ej: --split-chapters --geo-bypass"));
    advForm->addRow(QStringLiteral("Argumentos extra:"), m_customArgsEdit);

    advLayout->addLayout(advForm);

    // Command preview box
    auto *cmdGroup = new QGroupBox(QStringLiteral("Vista previa del comando yt-dlp"), advTab);
    auto *cmdLayout = new QVBoxLayout(cmdGroup);
    m_commandPreviewEdit = new QPlainTextEdit(cmdGroup);
    m_commandPreviewEdit->setReadOnly(true);
    m_commandPreviewEdit->setMaximumHeight(68);
    m_commandPreviewEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto *copyCmdBtn = new QPushButton(themeIcon(QStringLiteral("edit-copy")), QStringLiteral("Copiar comando"), cmdGroup);
    auto *cmdBtnRow = new QHBoxLayout();
    cmdBtnRow->addStretch();
    cmdBtnRow->addWidget(copyCmdBtn);
    cmdLayout->addWidget(m_commandPreviewEdit);
    cmdLayout->addLayout(cmdBtnRow);
    advLayout->addWidget(cmdGroup);
    advLayout->addStretch();

    advScroll->setWidget(advTab);

    connect(m_cookiesCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateCommandPreview);
    connect(m_sponsorBlockCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateSponsorBlockWidgets);
    connect(m_clipStartEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);
    connect(m_clipEndEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);
    connect(m_rateLimitEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);
    connect(m_customArgsEdit, &QLineEdit::textChanged, this, &MainWindow::updateCommandPreview);
    connect(copyCmdBtn, &QPushButton::clicked, this, &MainWindow::copyCommandPreview);

    optTabs->addTab(advScroll, QStringLiteral("Avanzado"));

    layout->addWidget(optTabs, 1);
    return page;
}

QWidget *MainWindow::createQueueTab() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(6, 10, 6, 6);
    layout->setSpacing(8);

    // Action bar
    auto *btnRow = new QHBoxLayout();
    m_pauseBtn = new QPushButton(themeIcon(QStringLiteral("media-playback-pause"), QStyle::SP_MediaPause),
                                 QStringLiteral("Pausar"), page);
    m_resumeBtn = new QPushButton(themeIcon(QStringLiteral("media-playback-start"), QStyle::SP_MediaPlay),
                                  QStringLiteral("Reanudar"), page);
    m_cancelBtn = new QPushButton(themeIcon(QStringLiteral("process-stop"), QStyle::SP_MediaStop),
                                  QStringLiteral("Cancelar"), page);
    m_retryBtn = new QPushButton(themeIcon(QStringLiteral("view-refresh"), QStyle::SP_BrowserReload),
                                 QStringLiteral("Reintentar"), page);
    m_removeBtn = new QPushButton(themeIcon(QStringLiteral("list-remove"), QStyle::SP_TrashIcon),
                                  QStringLiteral("Quitar"), page);
    m_openFolderBtn = new QPushButton(themeIcon(QStringLiteral("folder-open"), QStyle::SP_DirOpenIcon),
                                      QStringLiteral("Abrir carpeta"), page);
    auto *clearDoneBtn = new QPushButton(themeIcon(QStringLiteral("edit-clear"), QStyle::SP_DialogResetButton),
                                         QStringLiteral("Limpiar finalizados"), page);

    btnRow->addWidget(m_pauseBtn);
    btnRow->addWidget(m_resumeBtn);
    btnRow->addWidget(m_cancelBtn);
    btnRow->addWidget(m_retryBtn);
    btnRow->addWidget(m_removeBtn);
    btnRow->addWidget(m_openFolderBtn);
    btnRow->addStretch();
    btnRow->addWidget(clearDoneBtn);
    layout->addLayout(btnRow);

    connect(m_pauseBtn, &QPushButton::clicked, this, &MainWindow::pauseSelectedTask);
    connect(m_resumeBtn, &QPushButton::clicked, this, &MainWindow::resumeSelectedTask);
    connect(m_cancelBtn, &QPushButton::clicked, this, &MainWindow::cancelSelectedTask);
    connect(m_retryBtn, &QPushButton::clicked, this, &MainWindow::retrySelectedTask);
    connect(m_removeBtn, &QPushButton::clicked, this, &MainWindow::removeSelectedTask);
    connect(m_openFolderBtn, &QPushButton::clicked, this, &MainWindow::openSelectedTaskFolder);
    connect(clearDoneBtn, &QPushButton::clicked, this, [this]() { m_manager->clearFinishedTasks(); });

    // Splitter with Queue table on top and Log panel on bottom
    auto *splitter = new QSplitter(Qt::Vertical, page);

    m_queueTable = new QTableWidget(0, 7, splitter);
    m_queueTable->setHorizontalHeaderLabels({
        QStringLiteral("Título / URL"), QStringLiteral("Estado"), QStringLiteral("Progreso"),
        QStringLiteral("Velocidad"), QStringLiteral("ETA"), QStringLiteral("Tamaño"), QStringLiteral("Detalle")
    });
    m_queueTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_queueTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_queueTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_queueTable->setAlternatingRowColors(true);
    m_queueTable->setContextMenuPolicy(Qt::CustomContextMenu);
    m_queueTable->verticalHeader()->setVisible(false);
    m_queueTable->horizontalHeader()->setSectionResizeMode(kColQueueTitle, QHeaderView::Stretch);
    m_queueTable->setColumnWidth(kColQueueStatus, 100);
    m_queueTable->setColumnWidth(kColQueueProgress, 140);
    m_queueTable->setColumnWidth(kColQueueSpeed, 95);
    m_queueTable->setColumnWidth(kColQueueEta, 75);
    m_queueTable->setColumnWidth(kColQueueSize, 90);
    m_queueTable->setColumnWidth(kColQueueDetail, 180);

    connect(m_queueTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::onQueueSelectionChanged);
    connect(m_queueTable, &QTableWidget::customContextMenuRequested, this, &MainWindow::showQueueContextMenu);
    connect(m_queueTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        openSelectedTaskFile();
    });

    auto *logContainer = new QWidget(splitter);
    auto *logLayout = new QVBoxLayout(logContainer);
    logLayout->setContentsMargins(0, 4, 0, 0);
    logLayout->setSpacing(4);

    auto *logHeader = new QHBoxLayout();
    logHeader->addWidget(new QLabel(QStringLiteral("Registro de salida de yt-dlp (tarea seleccionada):"), logContainer));
    logHeader->addStretch();
    auto *copyLogBtn = new QPushButton(themeIcon(QStringLiteral("edit-copy")), QStringLiteral("Copiar registro"), logContainer);
    connect(copyLogBtn, &QPushButton::clicked, this, &MainWindow::copySelectedTaskLog);
    logHeader->addWidget(copyLogBtn);
    logLayout->addLayout(logHeader);

    m_logView = new QPlainTextEdit(logContainer);
    m_logView->setReadOnly(true);
    m_logView->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_logView->setPlaceholderText(QStringLiteral("Selecciona una descarga en la cola para ver su salida en vivo..."));
    logLayout->addWidget(m_logView, 1);

    splitter->addWidget(m_queueTable);
    splitter->addWidget(logContainer);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    layout->addWidget(splitter, 1);
    return page;
}

QWidget *MainWindow::createHistoryTab() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(6, 10, 6, 6);
    layout->setSpacing(8);

    auto *topRow = new QHBoxLayout();
    m_historySearchEdit = new QLineEdit(page);
    m_historySearchEdit->setPlaceholderText(QStringLiteral("Buscar en el historial por título, URL o archivo..."));
    m_historySearchEdit->setClearButtonEnabled(true);

    auto *openFileBtn = new QPushButton(themeIcon(QStringLiteral("media-playback-start"), QStyle::SP_MediaPlay),
                                        QStringLiteral("Abrir archivo"), page);
    auto *openDirBtn = new QPushButton(themeIcon(QStringLiteral("folder-open"), QStyle::SP_DirOpenIcon),
                                       QStringLiteral("Abrir carpeta"), page);
    auto *redownloadBtn = new QPushButton(themeIcon(QStringLiteral("view-refresh"), QStyle::SP_BrowserReload),
                                          QStringLiteral("Volver a descargar"), page);
    auto *clearHistBtn = new QPushButton(themeIcon(QStringLiteral("edit-clear"), QStyle::SP_TrashIcon),
                                         QStringLiteral("Limpiar historial"), page);

    topRow->addWidget(m_historySearchEdit, 1);
    topRow->addWidget(openFileBtn);
    topRow->addWidget(openDirBtn);
    topRow->addWidget(redownloadBtn);
    topRow->addWidget(clearHistBtn);
    layout->addLayout(topRow);

    m_historyTable = new QTableWidget(0, 5, page);
    m_historyTable->setHorizontalHeaderLabels({
        QStringLiteral("Fecha"), QStringLiteral("Título"), QStringLiteral("Estado"),
        QStringLiteral("Tamaño"), QStringLiteral("Archivo")
    });
    m_historyTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_historyTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_historyTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_historyTable->setAlternatingRowColors(true);
    m_historyTable->setContextMenuPolicy(Qt::CustomContextMenu);
    m_historyTable->verticalHeader()->setVisible(false);
    m_historyTable->setColumnWidth(kColHistDate, 145);
    m_historyTable->horizontalHeader()->setSectionResizeMode(kColHistTitle, QHeaderView::Stretch);
    m_historyTable->setColumnWidth(kColHistStatus, 100);
    m_historyTable->setColumnWidth(kColHistSize, 90);
    m_historyTable->setColumnWidth(kColHistFile, 240);

    layout->addWidget(m_historyTable, 1);

    connect(m_historySearchEdit, &QLineEdit::textChanged, this, &MainWindow::refreshHistoryTable);
    connect(openFileBtn, &QPushButton::clicked, this, &MainWindow::openSelectedHistoryFile);
    connect(openDirBtn, &QPushButton::clicked, this, &MainWindow::openSelectedHistoryFolder);
    connect(redownloadBtn, &QPushButton::clicked, this, &MainWindow::redownloadSelectedHistory);
    connect(clearHistBtn, &QPushButton::clicked, this, [this]() {
        if (m_manager->history().isEmpty()) return;
        const auto res = QMessageBox::question(
            this, QStringLiteral("Limpiar historial"),
            QStringLiteral("¿Deseas borrar todo el historial de descargas? (No se eliminarán los archivos descargados)."));
        if (res == QMessageBox::Yes) {
            m_manager->clearHistory();
        }
    });
    connect(m_historyTable, &QTableWidget::customContextMenuRequested, this, &MainWindow::showHistoryContextMenu);
    connect(m_historyTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        openSelectedHistoryFile();
    });

    return page;
}

void MainWindow::applySettings() {
    m_manager->setYtDlpPath(m_settings.ytDlpPath);
    m_manager->setFfmpegPath(m_settings.ffmpegPath);
    m_manager->setMaxConcurrent(m_settings.maxConcurrentDownloads);

    if (m_outputDirEdit->text().trimmed().isEmpty()) {
        m_outputDirEdit->setText(m_settings.defaultOutputDir);
    }
    if (!m_settings.defaultOutputTemplate.isEmpty()) {
        m_outputTemplateCombo->setCurrentText(m_settings.defaultOutputTemplate);
    }
    const int cIdx = m_cookiesCombo->findData(m_settings.defaultCookiesBrowser);
    if (cIdx >= 0) {
        m_cookiesCombo->setCurrentIndex(cIdx);
    }

    const bool hasYtDlp = !m_settings.ytDlpPath.isEmpty();
    m_missingBanner->setVisible(!hasYtDlp);
    if (hasYtDlp) {
        m_runner->checkVersion(m_settings.ytDlpPath);
    } else {
        m_statusVersionLabel->setText(QStringLiteral("yt-dlp: no encontrado"));
    }
    updateCommandPreview();
}

void MainWindow::pasteUrl() {
    const QString text = QApplication::clipboard()->text().trimmed();
    if (text.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("El portapapeles está vacío."), 3000);
        return;
    }
    m_urlEdit->setText(text);
    if (m_settings.autoAnalyzeOnPaste &&
        (text.startsWith(QStringLiteral("http://")) || text.startsWith(QStringLiteral("https://")))) {
        analyzeUrl();
    }
}

void MainWindow::analyzeUrl() {
    if (m_isFetchingMeta) {
        m_runner->cancelMetadataFetch();
        m_isFetchingMeta = false;
        m_fetchProgress->hide();
        m_analyzeBtn->setText(QStringLiteral("Analizar"));
        statusBar()->showMessage(QStringLiteral("Análisis cancelado."), 3000);
        return;
    }

    const QString url = m_urlEdit->text().trimmed();
    if (url.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("Introduce una URL primero."), 3000);
        m_urlEdit->setFocus();
        return;
    }

    m_isFetchingMeta = true;
    m_fetchProgress->show();
    m_analyzeBtn->setText(QStringLiteral("Cancelar"));
    m_titleLabel->setText(QStringLiteral("Analizando enlace..."));
    m_metaSubLabel->clear();
    statusBar()->showMessage(QStringLiteral("Obteniendo metadatos con yt-dlp..."));

    m_runner->fetchMetadata(m_settings.ytDlpPath, url, m_cookiesCombo->currentData().toString());
}

void MainWindow::enqueueCurrentUrl() {
    const QString url = m_urlEdit->text().trimmed();
    if (url.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("Introduce una URL para descargar."), 3000);
        m_urlEdit->setFocus();
        return;
    }

    const DownloadOptions opts = gatherOptions();
    if (opts.mode == DownloadMode::CustomFormat && opts.customFormatId.trimmed().isEmpty()) {
        QMessageBox::warning(
            this, QStringLiteral("Formato específico vacío"),
            QStringLiteral("Selecciona un formato en la pestaña «Formatos disponibles» o escribe un selector de formato."));
        return;
    }

    QString title;
    QString uploader;
    QString thumb;
    if (m_currentMedia.has_value() && m_currentMedia->url == url) {
        title = m_currentMedia->title;
        uploader = m_currentMedia->uploader;
        thumb = m_currentMedia->thumbnailUrl;
    }

    m_manager->enqueue(url, opts, title, uploader, thumb);
    statusBar()->showMessage(
        QStringLiteral("Añadido a la cola: %1").arg(title.isEmpty() ? url : title), 4000);
}

void MainWindow::onMetadataFetched(const MediaInfo &info) {
    m_isFetchingMeta = false;
    m_fetchProgress->hide();
    m_analyzeBtn->setText(QStringLiteral("Analizar"));
    m_currentMedia = info;

    m_titleLabel->setText(info.title.isEmpty() ? info.url : info.title);

    QStringList metaParts;
    if (!info.uploader.isEmpty()) {
        metaParts << QStringLiteral("Canal: %1").arg(info.uploader);
    }
    if (info.durationSeconds > 0.0) {
        metaParts << QStringLiteral("Duración: %1").arg(info.formattedDuration());
    }
    if (!info.formats.isEmpty()) {
        metaParts << QStringLiteral("%1 formatos").arg(info.formats.size());
    }
    m_metaSubLabel->setText(metaParts.join(QStringLiteral("  •  ")));

    if (info.isPlaylist) {
        m_playlistBadge->setText(QStringLiteral("<b>Playlist detectada (%1 elementos)</b>").arg(info.playlistCount));
        m_playlistBadge->show();
        m_downloadPlaylistCheck->setChecked(true);
        m_playlistList->clear();
        for (const auto &entry : info.playlistEntries) {
            const QString label = QStringLiteral("%1. %2 (%3)")
                                      .arg(entry.index)
                                      .arg(entry.title.isEmpty() ? entry.id : entry.title,
                                           formatDuration(entry.durationSeconds));
            m_playlistList->addItem(label);
        }
        m_playlistList->setVisible(!info.playlistEntries.isEmpty());
    } else {
        m_playlistBadge->hide();
        m_downloadPlaylistCheck->setChecked(false);
        m_playlistList->clear();
        m_playlistList->hide();
    }

    // Populate thumbnail
    if (!info.thumbnailUrl.isEmpty()) {
        loadThumbnail(info.thumbnailUrl);
    } else {
        m_thumbLabel->setPixmap(QPixmap());
        m_thumbLabel->setText(QStringLiteral("Sin miniatura"));
    }

    // Populate formats table
    filterFormatsTable();

    // Populate available subtitles
    m_availableSubsList->clear();
    for (const auto &lang : info.subtitleLanguages) {
        auto *item = new QListWidgetItem(QStringLiteral("%1 (oficial)").arg(lang), m_availableSubsList);
        item->setData(Qt::UserRole, lang);
    }
    for (const auto &lang : info.autoSubtitleLanguages) {
        if (!info.subtitleLanguages.contains(lang)) {
            auto *item = new QListWidgetItem(QStringLiteral("%1 (automático)").arg(lang), m_availableSubsList);
            item->setData(Qt::UserRole, lang);
        }
    }

    statusBar()->showMessage(QStringLiteral("Metadatos obtenidos correctamente."), 4000);
    updateCommandPreview();
}

void MainWindow::onMetadataFetchFailed(const QString &error) {
    m_isFetchingMeta = false;
    m_fetchProgress->hide();
    m_analyzeBtn->setText(QStringLiteral("Analizar"));
    clearPreview();
    m_titleLabel->setText(QStringLiteral("No se pudieron obtener los metadatos"));
    m_metaSubLabel->setText(error);
    statusBar()->showMessage(QStringLiteral("Error al analizar URL."), 5000);
}

void MainWindow::onVersionChecked(bool available, const QString &versionOrError) {
    m_missingBanner->setVisible(!available);
    if (available) {
        m_statusVersionLabel->setText(QStringLiteral("yt-dlp %1").arg(versionOrError));
    } else {
        m_statusVersionLabel->setText(QStringLiteral("yt-dlp no disponible"));
        statusBar()->showMessage(versionOrError, 5000);
    }
}

void MainWindow::loadThumbnail(const QString &url) {
    if (m_thumbReply) {
        m_thumbReply->abort();
        m_thumbReply->deleteLater();
    }
    m_thumbLabel->setText(QStringLiteral("Cargando..."));

    QNetworkRequest req{QUrl{url}};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    m_thumbReply = m_netManager->get(req);
    connect(m_thumbReply, &QNetworkReply::finished, this, [this]() {
        if (!m_thumbReply) return;
        QPointer<QNetworkReply> reply = m_thumbReply;
        m_thumbReply = nullptr;

        if (reply->error() == QNetworkReply::NoError) {
            QPixmap pix;
            if (pix.loadFromData(reply->readAll())) {
                m_thumbLabel->setPixmap(
                    pix.scaled(m_thumbLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
            } else {
                m_thumbLabel->setText(QStringLiteral("Sin vista previa"));
            }
        } else {
            m_thumbLabel->setText(QStringLiteral("Sin vista previa"));
        }
        reply->deleteLater();
    });
}

void MainWindow::clearPreview() {
    m_currentMedia.reset();
    m_thumbLabel->setPixmap(QPixmap());
    m_thumbLabel->setText(QStringLiteral("Vista previa"));
    m_playlistBadge->hide();
    m_playlistList->clear();
    m_playlistList->hide();
    m_formatsTable->setRowCount(0);
    m_availableSubsList->clear();
}

void MainWindow::updateModeWidgets() {
    if (m_modeVideoRadio->isChecked()) {
        m_modeStack->setCurrentIndex(0);
    } else if (m_modeAudioRadio->isChecked()) {
        m_modeStack->setCurrentIndex(1);
    } else {
        m_modeStack->setCurrentIndex(2);
    }
    updateSubtitleWidgets();
    updateCommandPreview();
}

void MainWindow::updateSponsorBlockWidgets() {
    const auto mode = static_cast<SponsorBlockMode>(m_sponsorBlockCombo->currentData().toInt());
    m_sbCategoriesWidget->setEnabled(mode != SponsorBlockMode::Off);
    updateCommandPreview();
}

void MainWindow::updateSubtitleWidgets() {
    const bool anySub = m_writeSubsCheck->isChecked() || m_writeAutoSubsCheck->isChecked();
    m_subLangsEdit->setEnabled(anySub);
    m_embedSubsCheck->setEnabled(anySub && !m_modeAudioRadio->isChecked());
    updateCommandPreview();
}

DownloadOptions MainWindow::gatherOptions() const {
    DownloadOptions opt;
    opt.outputDir = m_outputDirEdit->text().trimmed();
    opt.outputTemplate = m_outputTemplateCombo->currentText().trimmed();

    if (m_modeAudioRadio->isChecked()) {
        opt.mode = DownloadMode::AudioOnly;
    } else if (m_modeCustomRadio->isChecked()) {
        opt.mode = DownloadMode::CustomFormat;
    } else {
        opt.mode = DownloadMode::VideoAudio;
    }

    opt.maxResolution = m_resolutionCombo->currentData().toString();
    opt.videoContainer = m_containerCombo->currentData().toString();
    opt.audioFormat = m_audioFormatCombo->currentData().toString();
    opt.audioQuality = m_audioQualityCombo->currentData().toString();
    opt.customFormatId = m_customFormatEdit->text().trimmed();

    opt.embedThumbnail = m_embedThumbCheck->isChecked();
    opt.embedMetadata = m_embedMetaCheck->isChecked();

    opt.downloadSubtitles = m_writeSubsCheck->isChecked();
    opt.downloadAutoSubtitles = m_writeAutoSubsCheck->isChecked();
    opt.embedSubtitles = m_embedSubsCheck->isChecked();
    opt.subtitleLanguages = m_subLangsEdit->text().trimmed();

    opt.downloadPlaylist = m_downloadPlaylistCheck->isChecked();
    opt.playlistItems = m_playlistItemsEdit->text().trimmed();

    opt.cookiesBrowser = m_cookiesCombo->currentData().toString();
    opt.sponsorBlockMode = static_cast<SponsorBlockMode>(m_sponsorBlockCombo->currentData().toInt());
    opt.sponsorBlockCategories.clear();
    for (auto it = m_sbCategoryChecks.constBegin(); it != m_sbCategoryChecks.constEnd(); ++it) {
        if (it.value()->isChecked()) {
            opt.sponsorBlockCategories.append(it.key());
        }
    }
    opt.sponsorBlockCategories.sort();

    opt.clipStart = m_clipStartEdit->text().trimmed();
    opt.clipEnd = m_clipEndEdit->text().trimmed();
    opt.rateLimit = m_rateLimitEdit->text().trimmed();
    opt.customArgs = m_customArgsEdit->text().trimmed();
    return opt;
}

void MainWindow::updateCommandPreview() {
    if (!m_commandPreviewEdit) return;
    const QString cmd = YtDlpRunner::formatCommandForDisplay(
        m_settings.ytDlpPath, m_urlEdit->text().trimmed(), gatherOptions(), m_settings.ffmpegPath);
    m_commandPreviewEdit->setPlainText(cmd);
}

void MainWindow::filterFormatsTable() {
    m_formatsTable->setRowCount(0);
    if (!m_currentMedia.has_value()) {
        return;
    }

    const QString filterType = m_formatFilterCombo->currentData().toString();
    const QString query = m_formatSearchEdit->text().trimmed().toLower();

    for (const auto &f : m_currentMedia->formats) {
        if (filterType == QStringLiteral("audio") && !f.isAudioOnly()) continue;
        if (filterType == QStringLiteral("video") && !f.isVideoOnly()) continue;
        if (filterType == QStringLiteral("both") && (f.isAudioOnly() || f.isVideoOnly())) continue;

        if (!query.isEmpty()) {
            const QString hay = (f.formatId + QLatin1Char(' ') + f.ext + QLatin1Char(' ') +
                                 f.resolution + QLatin1Char(' ') + f.vcodec + QLatin1Char(' ') +
                                 f.acodec + QLatin1Char(' ') + f.formatNote).toLower();
            if (!hay.contains(query)) continue;
        }

        const int row = m_formatsTable->rowCount();
        m_formatsTable->insertRow(row);

        auto *idItem = new QTableWidgetItem(f.formatId);
        idItem->setData(Qt::UserRole, f.formatId);
        idItem->setData(Qt::UserRole + 1, f.isVideoOnly());

        m_formatsTable->setItem(row, 0, idItem);
        m_formatsTable->setItem(row, 1, new QTableWidgetItem(f.ext));
        m_formatsTable->setItem(row, 2, new QTableWidgetItem(f.resolution.isEmpty() ? QStringLiteral("audio") : f.resolution));
        m_formatsTable->setItem(row, 3, new QTableWidgetItem(f.fps > 0.0 ? QString::number(qRound(f.fps)) : QStringLiteral("-")));
        m_formatsTable->setItem(row, 4, new QTableWidgetItem(f.vcodec));
        m_formatsTable->setItem(row, 5, new QTableWidgetItem(f.acodec));
        m_formatsTable->setItem(row, 6, new QTableWidgetItem(f.tbr > 0.0 ? QStringLiteral("%1 kbps").arg(qRound(f.tbr)) : QStringLiteral("-")));
        m_formatsTable->setItem(row, 7, new QTableWidgetItem(f.humanSize()));
        m_formatsTable->setItem(row, 8, new QTableWidgetItem(f.formatNote));
    }

    m_formatsTable->resizeColumnsToContents();
    m_formatsTable->horizontalHeader()->setStretchLastSection(true);
}

void MainWindow::applySelectedFormat() {
    const int row = m_formatsTable->currentRow();
    if (row < 0) return;

    auto *idItem = m_formatsTable->item(row, 0);
    if (!idItem) return;

    QString formatSpec = idItem->data(Qt::UserRole).toString();
    const bool isVideoOnly = idItem->data(Qt::UserRole + 1).toBool();
    if (isVideoOnly && m_mergeBestAudioCheck->isChecked()) {
        formatSpec += QStringLiteral("+ba");
    }

    m_customFormatEdit->setText(formatSpec);
    m_modeCustomRadio->setChecked(true);
    updateModeWidgets();
    statusBar()->showMessage(QStringLiteral("Formato seleccionado: %1").arg(formatSpec), 3500);
}

void MainWindow::browseOutputDir() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Seleccionar carpeta de destino"), m_outputDirEdit->text());
    if (!dir.isEmpty()) {
        m_outputDirEdit->setText(dir);
    }
}

void MainWindow::openOutputDir() {
    const QString dir = m_outputDirEdit->text().trimmed();
    if (!dir.isEmpty()) {
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }
}

void MainWindow::copyCommandPreview() {
    QApplication::clipboard()->setText(m_commandPreviewEdit->toPlainText());
    statusBar()->showMessage(QStringLiteral("Comando copiado al portapapeles."), 3000);
}

// --- Queue slots ---

void MainWindow::onTaskAdded(const DownloadTask &task) {
    const int row = m_queueTable->rowCount();
    m_queueTable->insertRow(row);

    auto *titleItem = new QTableWidgetItem();
    titleItem->setData(Qt::UserRole, task.id);
    m_queueTable->setItem(row, kColQueueTitle, titleItem);
    m_queueTable->setItem(row, kColQueueStatus, new QTableWidgetItem());

    auto *bar = new QProgressBar(m_queueTable);
    bar->setRange(0, 100);
    bar->setValue(0);
    bar->setTextVisible(true);
    m_queueTable->setCellWidget(row, kColQueueProgress, bar);

    m_queueTable->setItem(row, kColQueueSpeed, new QTableWidgetItem());
    m_queueTable->setItem(row, kColQueueEta, new QTableWidgetItem());
    m_queueTable->setItem(row, kColQueueSize, new QTableWidgetItem());
    m_queueTable->setItem(row, kColQueueDetail, new QTableWidgetItem());

    updateQueueRow(row, task);
    if (m_queueTable->currentRow() < 0) {
        m_queueTable->selectRow(row);
    }
}

void MainWindow::onTaskUpdated(const DownloadTask &task) {
    const int row = findQueueRow(task.id);
    if (row >= 0) {
        updateQueueRow(row, task);
    }
    if (selectedQueueTaskId() == task.id) {
        updateQueueActionButtons();
    }
}

void MainWindow::onTaskRemoved(const QString &taskId) {
    const int row = findQueueRow(taskId);
    if (row >= 0) {
        m_queueTable->removeRow(row);
    }
    onQueueSelectionChanged();
}

void MainWindow::onTaskLogAppended(const QString &taskId, const QString &chunk) {
    if (selectedQueueTaskId() == taskId) {
        m_logView->moveCursor(QTextCursor::End);
        m_logView->insertPlainText(chunk);
        m_logView->moveCursor(QTextCursor::End);
    }
}

void MainWindow::onTaskFinished(const DownloadTask &task) {
    if (m_settings.notifyOnComplete && m_trayIcon && QSystemTrayIcon::supportsMessages()) {
        if (task.status == TaskStatus::Completed) {
            m_trayIcon->showMessage(
                QStringLiteral("Descarga completada"),
                task.title,
                QSystemTrayIcon::Information,
                4000);
        } else if (task.status == TaskStatus::Failed) {
            m_trayIcon->showMessage(
                QStringLiteral("Error en la descarga"),
                QStringLiteral("%1\n%2").arg(task.title, task.errorMessage),
                QSystemTrayIcon::Warning,
                5000);
        }
    }
}

void MainWindow::onQueueStatsChanged(int runningCount, int queuedCount) {
    const int totalActive = runningCount + queuedCount;
    if (totalActive > 0) {
        m_mainTabs->setTabText(1, QStringLiteral("Cola de descargas (%1)").arg(totalActive));
    } else {
        m_mainTabs->setTabText(1, QStringLiteral("Cola de descargas"));
    }
    m_statusQueueLabel->setText(
        QStringLiteral("Activas: %1 | En cola: %2").arg(runningCount).arg(queuedCount));
}

void MainWindow::onQueueSelectionChanged() {
    updateQueueActionButtons();
    const QString id = selectedQueueTaskId();
    if (id.isEmpty()) {
        m_logView->clear();
        return;
    }
    if (const auto task = m_manager->taskById(id)) {
        m_logView->setPlainText(task->logOutput);
        m_logView->moveCursor(QTextCursor::End);
    }
}

void MainWindow::showQueueContextMenu(const QPoint &pos) {
    const QString id = selectedQueueTaskId();
    if (id.isEmpty()) return;
    const auto task = m_manager->taskById(id);
    if (!task.has_value()) return;

    QMenu menu(this);
    if (task->status == TaskStatus::Running || task->status == TaskStatus::Queued) {
        menu.addAction(themeIcon(QStringLiteral("media-playback-pause"), QStyle::SP_MediaPause),
                       QStringLiteral("Pausar"), this, &MainWindow::pauseSelectedTask);
    }
    if (task->status == TaskStatus::Paused) {
        menu.addAction(themeIcon(QStringLiteral("media-playback-start"), QStyle::SP_MediaPlay),
                       QStringLiteral("Reanudar"), this, &MainWindow::resumeSelectedTask);
    }
    if (task->status == TaskStatus::Running || task->status == TaskStatus::Queued || task->status == TaskStatus::Paused) {
        menu.addAction(themeIcon(QStringLiteral("process-stop"), QStyle::SP_MediaStop),
                       QStringLiteral("Cancelar"), this, &MainWindow::cancelSelectedTask);
    }
    if (task->status == TaskStatus::Failed || task->status == TaskStatus::Cancelled || task->status == TaskStatus::Completed) {
        menu.addAction(themeIcon(QStringLiteral("view-refresh"), QStyle::SP_BrowserReload),
                       QStringLiteral("Reintentar"), this, &MainWindow::retrySelectedTask);
    }
    menu.addSeparator();
    if (!task->destinationFile.isEmpty() && QFileInfo::exists(task->destinationFile)) {
        menu.addAction(QStringLiteral("Abrir archivo"), this, &MainWindow::openSelectedTaskFile);
    }
    menu.addAction(QStringLiteral("Abrir carpeta de destino"), this, &MainWindow::openSelectedTaskFolder);
    menu.addAction(QStringLiteral("Copiar URL"), this, [this, url = task->url]() {
        QApplication::clipboard()->setText(url);
        statusBar()->showMessage(QStringLiteral("URL copiada."), 2500);
    });
    menu.addSeparator();
    menu.addAction(themeIcon(QStringLiteral("list-remove"), QStyle::SP_TrashIcon),
                   QStringLiteral("Quitar de la cola"), this, &MainWindow::removeSelectedTask);

    menu.exec(m_queueTable->viewport()->mapToGlobal(pos));
}

QString MainWindow::selectedQueueTaskId() const {
    const int row = m_queueTable->currentRow();
    if (row < 0) return QString();
    auto *item = m_queueTable->item(row, kColQueueTitle);
    return item ? item->data(Qt::UserRole).toString() : QString();
}

int MainWindow::findQueueRow(const QString &taskId) const {
    for (int r = 0; r < m_queueTable->rowCount(); ++r) {
        auto *item = m_queueTable->item(r, kColQueueTitle);
        if (item && item->data(Qt::UserRole).toString() == taskId) {
            return r;
        }
    }
    return -1;
}

void MainWindow::updateQueueRow(int row, const DownloadTask &task) {
    m_queueTable->item(row, kColQueueTitle)->setText(task.title);
    m_queueTable->item(row, kColQueueTitle)->setToolTip(task.url);
    m_queueTable->item(row, kColQueueStatus)->setText(DownloadTask::statusDisplayName(task.status));

    if (auto *bar = qobject_cast<QProgressBar *>(m_queueTable->cellWidget(row, kColQueueProgress))) {
        bar->setValue(qRound(task.progress));
        bar->setFormat(QStringLiteral("%1%").arg(QString::number(task.progress, 'f', 1)));
    }

    m_queueTable->item(row, kColQueueSpeed)->setText(task.speed);
    m_queueTable->item(row, kColQueueEta)->setText(task.eta);
    m_queueTable->item(row, kColQueueSize)->setText(task.totalSize);
    m_queueTable->item(row, kColQueueDetail)->setText(task.statusDetail);
    m_queueTable->item(row, kColQueueDetail)->setToolTip(task.errorMessage.isEmpty() ? task.destinationFile : task.errorMessage);
}

void MainWindow::updateQueueActionButtons() {
    const QString id = selectedQueueTaskId();
    const auto task = id.isEmpty() ? std::nullopt : m_manager->taskById(id);

    if (!task.has_value()) {
        m_pauseBtn->setEnabled(false);
        m_resumeBtn->setEnabled(false);
        m_cancelBtn->setEnabled(false);
        m_retryBtn->setEnabled(false);
        m_removeBtn->setEnabled(false);
        m_openFolderBtn->setEnabled(false);
        return;
    }

    m_pauseBtn->setEnabled(task->status == TaskStatus::Running || task->status == TaskStatus::Queued);
    m_resumeBtn->setEnabled(task->status == TaskStatus::Paused);
    m_cancelBtn->setEnabled(task->status == TaskStatus::Running ||
                            task->status == TaskStatus::Queued ||
                            task->status == TaskStatus::Paused);
    m_retryBtn->setEnabled(task->status == TaskStatus::Failed ||
                           task->status == TaskStatus::Cancelled ||
                           task->status == TaskStatus::Completed);
    m_removeBtn->setEnabled(true);
    m_openFolderBtn->setEnabled(!task->options.outputDir.isEmpty() || !task->destinationFile.isEmpty());
}

void MainWindow::pauseSelectedTask() {
    const QString id = selectedQueueTaskId();
    if (!id.isEmpty()) m_manager->pauseTask(id);
}

void MainWindow::resumeSelectedTask() {
    const QString id = selectedQueueTaskId();
    if (!id.isEmpty()) m_manager->resumeTask(id);
}

void MainWindow::cancelSelectedTask() {
    const QString id = selectedQueueTaskId();
    if (!id.isEmpty()) m_manager->cancelTask(id);
}

void MainWindow::retrySelectedTask() {
    const QString id = selectedQueueTaskId();
    if (!id.isEmpty()) m_manager->retryTask(id);
}

void MainWindow::removeSelectedTask() {
    const QString id = selectedQueueTaskId();
    if (!id.isEmpty()) m_manager->removeTask(id);
}

void MainWindow::openSelectedTaskFolder() {
    const QString id = selectedQueueTaskId();
    const auto task = m_manager->taskById(id);
    if (!task.has_value()) return;

    QString dir = task->options.outputDir;
    if (!task->destinationFile.isEmpty()) {
        dir = QFileInfo(task->destinationFile).absolutePath();
    }
    if (!dir.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }
}

void MainWindow::openSelectedTaskFile() {
    const QString id = selectedQueueTaskId();
    const auto task = m_manager->taskById(id);
    if (!task.has_value()) return;
    if (!task->destinationFile.isEmpty() && QFileInfo::exists(task->destinationFile)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(task->destinationFile));
    } else {
        openSelectedTaskFolder();
    }
}

void MainWindow::copySelectedTaskLog() {
    QApplication::clipboard()->setText(m_logView->toPlainText());
    statusBar()->showMessage(QStringLiteral("Registro copiado al portapapeles."), 2500);
}

// --- History ---

void MainWindow::refreshHistoryTable() {
    m_historyTable->setRowCount(0);
    const QString query = m_historySearchEdit->text().trimmed().toLower();

    for (const auto &h : m_manager->history()) {
        if (!query.isEmpty()) {
            const QString hay = (h.title + QLatin1Char(' ') + h.url + QLatin1Char(' ') + h.destinationFile).toLower();
            if (!hay.contains(query)) continue;
        }

        const int row = m_historyTable->rowCount();
        m_historyTable->insertRow(row);

        const QDateTime dt = h.finishedAt.isValid() ? h.finishedAt : h.createdAt;
        auto *dateItem = new QTableWidgetItem(dt.toString(QStringLiteral("yyyy-MM-dd HH:mm")));
        dateItem->setData(Qt::UserRole, h.id);

        auto *titleItem = new QTableWidgetItem(h.title);
        titleItem->setToolTip(h.url);

        auto *fileItem = new QTableWidgetItem(QFileInfo(h.destinationFile).fileName());
        fileItem->setToolTip(h.destinationFile);

        m_historyTable->setItem(row, kColHistDate, dateItem);
        m_historyTable->setItem(row, kColHistTitle, titleItem);
        m_historyTable->setItem(row, kColHistStatus, new QTableWidgetItem(DownloadTask::statusDisplayName(h.status)));
        m_historyTable->setItem(row, kColHistSize, new QTableWidgetItem(h.totalSize));
        m_historyTable->setItem(row, kColHistFile, fileItem);
    }
}

std::optional<DownloadTask> MainWindow::selectedHistoryTask() const {
    const int row = m_historyTable->currentRow();
    if (row < 0) return std::nullopt;
    auto *item = m_historyTable->item(row, kColHistDate);
    if (!item) return std::nullopt;
    const QString id = item->data(Qt::UserRole).toString();
    for (const auto &h : m_manager->history()) {
        if (h.id == id) return h;
    }
    return std::nullopt;
}

void MainWindow::showHistoryContextMenu(const QPoint &pos) {
    if (!selectedHistoryTask().has_value()) return;
    QMenu menu(this);
    menu.addAction(QStringLiteral("Abrir archivo"), this, &MainWindow::openSelectedHistoryFile);
    menu.addAction(QStringLiteral("Abrir carpeta"), this, &MainWindow::openSelectedHistoryFolder);
    menu.addAction(QStringLiteral("Volver a descargar"), this, &MainWindow::redownloadSelectedHistory);
    menu.addAction(QStringLiteral("Copiar URL"), this, &MainWindow::copySelectedHistoryUrl);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Eliminar del historial"), this, &MainWindow::deleteSelectedHistoryEntry);
    menu.exec(m_historyTable->viewport()->mapToGlobal(pos));
}

void MainWindow::openSelectedHistoryFile() {
    const auto h = selectedHistoryTask();
    if (!h.has_value()) return;
    if (!h->destinationFile.isEmpty() && QFileInfo::exists(h->destinationFile)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(h->destinationFile));
    } else {
        statusBar()->showMessage(QStringLiteral("El archivo ya no existe en disco."), 3500);
    }
}

void MainWindow::openSelectedHistoryFolder() {
    const auto h = selectedHistoryTask();
    if (!h.has_value()) return;
    QString dir = h->options.outputDir;
    if (!h->destinationFile.isEmpty()) {
        dir = QFileInfo(h->destinationFile).absolutePath();
    }
    if (!dir.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }
}

void MainWindow::redownloadSelectedHistory() {
    const auto h = selectedHistoryTask();
    if (!h.has_value()) return;
    m_manager->enqueue(h->url, h->options, h->title, h->uploader, h->thumbnailUrl);
    m_mainTabs->setCurrentIndex(1);
    statusBar()->showMessage(QStringLiteral("Añadido de nuevo a la cola: %1").arg(h->title), 3500);
}

void MainWindow::copySelectedHistoryUrl() {
    const auto h = selectedHistoryTask();
    if (!h.has_value()) return;
    QApplication::clipboard()->setText(h->url);
    statusBar()->showMessage(QStringLiteral("URL copiada al portapapeles."), 2500);
}

void MainWindow::deleteSelectedHistoryEntry() {
    const auto h = selectedHistoryTask();
    if (!h.has_value()) return;
    m_manager->removeHistoryEntry(h->id);
}

// --- App-wide ---

void MainWindow::openSettings() {
    SettingsDialog dlg(m_settings, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_settings = dlg.settings();
        m_settings.save();
        m_outputDirEdit->setText(m_settings.defaultOutputDir);
        applySettings();
        statusBar()->showMessage(QStringLiteral("Ajustes guardados."), 3000);
    }
}

void MainWindow::showAboutDialog() {
    QMessageBox::about(
        this,
        QStringLiteral("Acerca de yt-dlp Qt"),
        QStringLiteral(
            "<h3>yt-dlp Qt 1.0</h3>"
            "<p>Interfaz gráfica nativa en C++ y Qt 6 para <b>yt-dlp</b>.</p>"
            "<p>Soporta vista previa de metadatos, selección de formatos, extracción de audio, "
            "subtítulos, playlists, cola concurrente, historial persistente, cookies del navegador, "
            "SponsorBlock y recorte por tiempo.</p>"));
}

void MainWindow::copyInstallCommand() {
#ifdef Q_OS_WIN
    const QString cmd = QStringLiteral("winget install yt-dlp.yt-dlp");
#else
    const QString cmd = QStringLiteral("sudo pacman -S yt-dlp");
#endif
    QApplication::clipboard()->setText(cmd);
    statusBar()->showMessage(QStringLiteral("Copiado: %1").arg(cmd), 3500);
}

} // namespace ytdlp
