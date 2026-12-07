#ifndef SECURE_IMAGE_GUI_MAINWINDOW_H
#define SECURE_IMAGE_GUI_MAINWINDOW_H

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QMainWindow>
#include <QString>
#include <QStringList>

#include "autodevcfg.h"
#include "configio.h"

class QCheckBox;
class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QProcess;
class QPushButton;
class QTableWidget;

/** GUI for secure image parameters and autodev partition data.
 * The class stores paths, delegates key operations to secure_image.py, and writes JSON/.cfg files.
 * It does not build images or program eFuse.
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    /** @param sdkRoot SDK root; empty selects the nearest valid parent directory. */
    explicit MainWindow(const QString &sdkRoot, QWidget *parent = nullptr);

protected:
    /** Confirm before discarding unsaved edits. */
    void closeEvent(QCloseEvent *event) override;

private slots:
    void importCfg();
    void addPartition();
    void removePartition();
    void savePartitionsToCfg();
    void saveToFile();
    void loadFromFile();
    void browsePrivateKey();
    void browseAesKey();
    void browseAesIv();
    void generateAesKey();
    void cancelTool();
    void onKeySourceChanged();
    void onKeyCfgModeChanged();
    void onToolOutput();
    void onToolFinished();
    void onToolError();

private:
    void buildUi();
    void resolveSdk(const QString &sdkRoot);
    bool applyConfigFile(const QString &path, QString *status);
    bool importCfgPath(const QString &path, const QStringList &protect, QString *note);
    void updateCfgRow();
    void fillTable(const QList<PartitionEntry> &entries, const QStringList &protect);
    void writeRow(int row, const PartitionEntry &entry, bool checked);
    bool collectPartitions(QList<PartitionEntry> *entries, QString *error) const;
    bool parseCellNumber(int row, int column, const QString &label, quint64 *value,
                         QString *error) const;
    QStringList collectProtect() const;
    /** All editable field values, used to tell saved state from edited state. */
    QString uiFingerprint() const;
    QStringList invalidPaths(const QString &configPath) const;
    void browseImageForRow(int row);
    int rowOfButton(const QWidget *button) const;
    QString imageBrowseDir() const;
    void startTool(const QStringList &arguments, const QString &action);
    void parseGeneratedKey(const QByteArray &standardOutput);
    QString pythonPath() const;
    void setToolRunning(bool running);
    void statusMessage(const QString &text);

    QString sdkRoot_;
    QString toolPath_;
    QString currentConfigPath_;
    /** Fingerprint of the last loaded or saved state; differs once the user edits. */
    QString savedFingerprint_;
    QString keyDir_;
    QString imageDir_;
    QStringList pendingProtect_;
    QMap<QString, QString> partitionImages_;
    QTableWidget *table_;
    QLabel *cfgPathLabel_;
    QLineEdit *cfgPathEdit_;
    QLineEdit *privateKeyEdit_;
    QComboBox *aesModeCombo_;
    QComboBox *keyCfgModeCombo_;
    QComboBox *keySourceCombo_;
    QPushButton *generateKeyButton_;
    QPushButton *cancelButton_;
    QLineEdit *aesKeyEdit_;
    QLineEdit *aesIvEdit_;
    QCheckBox *bodyEncryptCheck_;
    QLabel *statusLabel_;
    QLabel *configPathLabel_;
    QProcess *process_;
    QByteArray toolStdout_;
    QByteArray toolStderr_;
    QString runningAction_;
    bool cancelRequested_;
};

#endif
