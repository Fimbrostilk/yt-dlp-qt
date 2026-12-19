#pragma once

#include "core/DownloadManager.h"
#include "core/YtDlpRunner.h"
#include "models/DownloadItem.h"
#include "ui/SettingsDialog.h"

#include <QCloseEvent>
#include <QHash>
#include <QMainWindow>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSystemTrayIcon>
#include <optional>

class QCheckBox;
class QComboBox;
class QFrame;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkReply;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QStackedWidget;
class QTabWidget;
class QTableWidget;

namespace ytdlp {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void setInitialUrl(const QString &url);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    // URL & Metadata
    void pasteUrl();
    void analyzeUrl();
    void enqueueCurrentUrl();
    void onMetadataFetched(const ytdlp::MediaInfo &info);
    void onMetadataFetchFailed(const QString &error);
    void onVersionChecked(bool available, const QString &versionOrError);

    // Options UI sync
    void updateModeWidgets();
    void updateSponsorBlockWidgets();
    void updateSubtitleWidgets();
    void updateCommandPreview();
    void filterFormatsTable();
    void applySelectedFormat();
    void browseOutputDir();
    void openOutputDir();
    void copyCommandPreview();

    // Queue updates
    void onTaskAdded(const ytdlp::DownloadTask &task);
    void onTaskUpdated(const ytdlp::DownloadTask &task);
    void onTaskRemoved(const QString &taskId);
    void onTaskLogAppended(const QString &taskId, const QString &chunk);
    void onTaskFinished(const ytdlp::DownloadTask &task);
    void onQueueStatsChanged(int runningCount, int queuedCount);
    void onQueueSelectionChanged();
    void showQueueContextMenu(const QPoint &pos);

    // Queue actions
    void pauseSelectedTask();
    void resumeSelectedTask();
    void cancelSelectedTask();
    void retrySelectedTask();
    void removeSelectedTask();
    void openSelectedTaskFolder();
    void openSelectedTaskFile();
    void copySelectedTaskLog();

    // History updates & actions
    void refreshHistoryTable();
    void showHistoryContextMenu(const QPoint &pos);
    void openSelectedHistoryFile();
    void openSelectedHistoryFolder();
    void redownloadSelectedHistory();
    void copySelectedHistoryUrl();
    void deleteSelectedHistoryEntry();

    // App-wide
    void openSettings();
    void showAboutDialog();
    void copyInstallCommand();

private:
    void setupUi();
    void setupMenus();
    QWidget *createDownloadTab();
    QWidget *createQueueTab();
    QWidget *createHistoryTab();

    void applySettings();
    void loadThumbnail(const QString &url);
    void clearPreview();
    DownloadOptions gatherOptions() const;
    QString selectedQueueTaskId() const;
    int findQueueRow(const QString &taskId) const;
    void updateQueueRow(int row, const DownloadTask &task);
    void updateQueueActionButtons();
    std::optional<DownloadTask> selectedHistoryTask() const;

    // Core
    AppSettings m_settings;
    YtDlpRunner *m_runner = nullptr;
    DownloadManager *m_manager = nullptr;
    QNetworkAccessManager *m_netManager = nullptr;
    QPointer<QNetworkReply> m_thumbReply;
    QSystemTrayIcon *m_trayIcon = nullptr;

    std::optional<MediaInfo> m_currentMedia;
    bool m_isFetchingMeta = false;

    // Top banner & main tabs
    QFrame *m_missingBanner = nullptr;
    QTabWidget *m_mainTabs = nullptr;
    QLabel *m_statusVersionLabel = nullptr;
    QLabel *m_statusQueueLabel = nullptr;

    // Download tab: URL bar
    QLineEdit *m_urlEdit = nullptr;
    QPushButton *m_pasteBtn = nullptr;
    QPushButton *m_analyzeBtn = nullptr;
    QPushButton *m_enqueueBtn = nullptr;
    QProgressBar *m_fetchProgress = nullptr;

    // Download tab: Preview card
    QLabel *m_thumbLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_metaSubLabel = nullptr;
    QLabel *m_playlistBadge = nullptr;
    QWidget *m_playlistControls = nullptr;
    QCheckBox *m_downloadPlaylistCheck = nullptr;
    QLineEdit *m_playlistItemsEdit = nullptr;
    QListWidget *m_playlistList = nullptr;

    // Download tab: Basic options
    QRadioButton *m_modeVideoRadio = nullptr;
    QRadioButton *m_modeAudioRadio = nullptr;
    QRadioButton *m_modeCustomRadio = nullptr;
    QStackedWidget *m_modeStack = nullptr;

    QComboBox *m_resolutionCombo = nullptr;
    QComboBox *m_containerCombo = nullptr;
    QComboBox *m_audioFormatCombo = nullptr;
    QComboBox *m_audioQualityCombo = nullptr;
    QLineEdit *m_customFormatEdit = nullptr;

    QCheckBox *m_embedThumbCheck = nullptr;
    QCheckBox *m_embedMetaCheck = nullptr;
    QLineEdit *m_outputDirEdit = nullptr;
    QComboBox *m_outputTemplateCombo = nullptr;

    // Download tab: Formats sub-tab
    QComboBox *m_formatFilterCombo = nullptr;
    QLineEdit *m_formatSearchEdit = nullptr;
    QCheckBox *m_mergeBestAudioCheck = nullptr;
    QTableWidget *m_formatsTable = nullptr;
    QPushButton *m_useFormatBtn = nullptr;

    // Download tab: Subtitles sub-tab
    QCheckBox *m_writeSubsCheck = nullptr;
    QCheckBox *m_writeAutoSubsCheck = nullptr;
    QCheckBox *m_embedSubsCheck = nullptr;
    QLineEdit *m_subLangsEdit = nullptr;
    QListWidget *m_availableSubsList = nullptr;

    // Download tab: Advanced sub-tab
    QComboBox *m_cookiesCombo = nullptr;
    QComboBox *m_sponsorBlockCombo = nullptr;
    QWidget *m_sbCategoriesWidget = nullptr;
    QHash<QString, QCheckBox *> m_sbCategoryChecks;
    QLineEdit *m_clipStartEdit = nullptr;
    QLineEdit *m_clipEndEdit = nullptr;
    QLineEdit *m_rateLimitEdit = nullptr;
    QLineEdit *m_customArgsEdit = nullptr;
    QPlainTextEdit *m_commandPreviewEdit = nullptr;

    // Queue tab
    QTableWidget *m_queueTable = nullptr;
    QPlainTextEdit *m_logView = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QPushButton *m_resumeBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    QPushButton *m_retryBtn = nullptr;
    QPushButton *m_removeBtn = nullptr;
    QPushButton *m_openFolderBtn = nullptr;

    // History tab
    QLineEdit *m_historySearchEdit = nullptr;
    QTableWidget *m_historyTable = nullptr;
};

} // namespace ytdlp
