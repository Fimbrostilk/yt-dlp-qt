#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace ytdlp {

struct AppSettings {
    QString ytDlpPath;
    QString ffmpegPath;
    QString defaultOutputDir;
    QString defaultOutputTemplate;
    int maxConcurrentDownloads = 2;
    QString defaultCookiesBrowser;
    bool autoAnalyzeOnPaste = true;
    bool notifyOnComplete = true;

    static AppSettings load();
    void save() const;
};

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(const AppSettings &current, QWidget *parent = nullptr);
    AppSettings settings() const;

private slots:
    void browseYtDlp();
    void browseFfmpeg();
    void browseOutputDir();
    void autoDetectBinaries();
    void testYtDlpBinary();

private:
    QLineEdit *m_ytDlpEdit = nullptr;
    QLineEdit *m_ffmpegEdit = nullptr;
    QLabel *m_testStatusLabel = nullptr;

    QLineEdit *m_outputDirEdit = nullptr;
    QComboBox *m_templateCombo = nullptr;
    QSpinBox *m_concurrentSpin = nullptr;
    QComboBox *m_cookiesCombo = nullptr;

    QCheckBox *m_autoAnalyzeCheck = nullptr;
    QCheckBox *m_notifyCheck = nullptr;
};

} // namespace ytdlp
