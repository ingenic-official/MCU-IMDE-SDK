#include "mainwindow.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>

// Table columns: protect, name, offset, size, input image, and its browse button.
enum TableColumn {
    ColProtect = 0,
    ColName,
    ColOffset,
    ColSize,
    ColImage,
    ColBrowse,
};

// Store source metadata for .cfg write-back; it is not shown in the UI.
constexpr int kSourceIndexRole = Qt::UserRole;
constexpr int kImageSourceRole = Qt::UserRole + 1;

// Helper declarations.
static QString expandTilde(const QString &path);
static QString defaultWorkDir();
static QString fixedConfigPath(const QString &sdkRoot);
static bool parseToolJson(const QByteArray &output, QJsonObject *object, QString *error);
static bool isInsideDirectory(const QString &path, const QString &directory);
static void showConfigPath(QLabel *label, const QString &path);
static QString resolvePathValue(const QString &value, const QString &baseDir);
static qint64 keyFileByteLength(const QString &path);

MainWindow::MainWindow(const QString &sdkRoot, QWidget *parent)
    : QMainWindow(parent),
      process_(nullptr),
      cancelRequested_(false)
{
    process_ = new QProcess(this);
    connect(process_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &MainWindow::onToolFinished);
    connect(process_, &QProcess::errorOccurred, this, &MainWindow::onToolError);
    connect(process_, &QProcess::readyReadStandardOutput, this, &MainWindow::onToolOutput);
    connect(process_, &QProcess::readyReadStandardError, this, &MainWindow::onToolOutput);

    buildUi();
    resolveSdk(sdkRoot);
}

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("Secure Image 配置工具"));
    resize(860, 640);

    // The editable table writes partition data back to the .cfg file.
    table_ = new QTableWidget(this);
    table_->setColumnCount(6);
    table_->setHorizontalHeaderLabels({QStringLiteral("保护"), QStringLiteral("分区名"),
                                       QStringLiteral("偏移 offset"), QStringLiteral("大小 size"),
                                       QStringLiteral("输入镜像"), QStringLiteral("浏览")});
    table_->horizontalHeader()->setSectionResizeMode(ColName, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(ColImage, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(ColBrowse, QHeaderView::ResizeToContents);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setEditTriggers(QAbstractItemView::DoubleClicked |
                            QAbstractItemView::SelectedClicked | QAbstractItemView::EditKeyPressed);

    auto *importButton = new QPushButton(QStringLiteral("导入 .cfg"), this);
    auto *addButton = new QPushButton(QStringLiteral("添加分区"), this);
    auto *removeButton = new QPushButton(QStringLiteral("删除分区"), this);
    auto *savePartitionsButton = new QPushButton(QStringLiteral("保存分区表到 .cfg"), this);
    auto *tableButtons = new QHBoxLayout;
    tableButtons->addWidget(importButton);
    tableButtons->addWidget(addButton);
    tableButtons->addWidget(removeButton);
    tableButtons->addWidget(savePartitionsButton);
    tableButtons->addWidget(new QLabel(
        QStringLiteral("（偏移/大小可写 0x 十六进制；写回 .cfg 时只改分区信息，其余内容不动）"), this));
    tableButtons->addStretch();

    cfgPathEdit_ = new QLineEdit(this);
    cfgPathEdit_->setReadOnly(true);
    privateKeyEdit_ = new QLineEdit(this);

    aesModeCombo_ = new QComboBox(this);
    aesModeCombo_->addItem(QStringLiteral("0: AES128-CBC"));
    aesModeCombo_->addItem(QStringLiteral("1: AES256-CBC"));
    aesModeCombo_->addItem(QStringLiteral("2: AES128-ECB"));
    aesModeCombo_->addItem(QStringLiteral("3: AES256-ECB"));
    // Match the JSON template and secure_image.py default.
    aesModeCombo_->setCurrentIndex(1);

    // Key storage modes of secure_image.py; 3 and 6 need the eFuse material below.
    keyCfgModeCombo_ = new QComboBox(this);
    keyCfgModeCombo_->addItem(QStringLiteral("0: 安全头存放完整密钥"));
    keyCfgModeCombo_->addItem(QStringLiteral("1: eFuse 密钥"));
    keyCfgModeCombo_->addItem(QStringLiteral("2: eFuse 密钥"));
    keyCfgModeCombo_->addItem(QStringLiteral("3: eFuse OS/USER 按位或"));
    keyCfgModeCombo_->addItem(QStringLiteral("4: eFuse 16B + 安全头 16B"));
    keyCfgModeCombo_->addItem(QStringLiteral("5: eFuse 16B + 安全头 16B"));
    keyCfgModeCombo_->addItem(QStringLiteral("6: eFuse 按位或 + 安全头 16B"));
    keyCfgModeCombo_->addItem(QStringLiteral("7: eFuse 密钥"));

    // Body protection switch: it decides whether the SPL body is encrypted
    // and signed. The two always go together -- the BootROM verifies the head
    // before it decrypts, and there is no build in between. The head (0x17)
    // follows CONFIG_SECURE_IMAGE instead, because the firmware always sits
    // behind a security header once packaging is on.
    // It starts off because a new board has the SC_EN and SC_DEC_EN fuses
    // clear and boots only the untouched SPL.
    const QString bootromVerifyHint = QStringLiteral(
        "默认关闭，SPL 原样打包，可在未烧 eFuse 的新板上启动。\n"
        "打开后打包时给 SPL 正文加密并加签名，需要 SC_EN 和 SC_DEC_EN 两颗 eFuse 同时烧写："
        "SC_EN 让 BootROM 验签 SPL 头，SC_DEC_EN 让它解密正文。\n"
        "两块熔丝和镜像要在同一轮操作里完成，中间没有能启动的镜像版本。\n"
        "两种情况都会写 SPL 头：0x17 跟随安全打包开关（CONFIG_SECURE_IMAGE），以便 SPL 校验固件。");
    bodyEncryptCheck_ = new QCheckBox(
        QStringLiteral("加密并签名 SPL 正文（SC_EN + SC_DEC_EN）"), this);
    bodyEncryptCheck_->setToolTip(bootromVerifyHint);
    bodyEncryptCheck_->setChecked(false);
    // Round marker that reads as a button: the hint is available on hover and on click.
    auto *bodyEncryptHelp = new QPushButton(QStringLiteral("?"), this);
    bodyEncryptHelp->setToolTip(bootromVerifyHint);
    bodyEncryptHelp->setCursor(Qt::WhatsThisCursor);
    bodyEncryptHelp->setFocusPolicy(Qt::NoFocus);
    bodyEncryptHelp->setFixedSize(18, 18);
    bodyEncryptHelp->setStyleSheet(QStringLiteral(
        "QPushButton { border: 1px solid palette(mid); border-radius: 9px;"
        " background: palette(base); color: palette(text); padding: 0; }"));
    connect(bodyEncryptHelp, &QPushButton::clicked, this, [this, bootromVerifyHint] {
        QMessageBox::information(this, QStringLiteral("SPL 保护"), bootromVerifyHint);
    });

    // Select an existing key or generate one with generate-key.
    keySourceCombo_ = new QComboBox(this);
    keySourceCombo_->addItem(QStringLiteral("已有密钥"));
    keySourceCombo_->addItem(QStringLiteral("生成新密钥"));

    generateKeyButton_ = new QPushButton(QStringLiteral("生成密钥"), this);
    cancelButton_ = new QPushButton(QStringLiteral("取消"), this);
    cancelButton_->setEnabled(false);
    auto *browsePrivateKeyButton = new QPushButton(QStringLiteral("浏览"), this);
    auto *browseAesKeyButton = new QPushButton(QStringLiteral("浏览"), this);
    auto *browseAesIvButton = new QPushButton(QStringLiteral("浏览"), this);

    // Key fields are populated by file selection or key generation.
    aesKeyEdit_ = new QLineEdit(this);
    aesKeyEdit_->setReadOnly(true);
    aesIvEdit_ = new QLineEdit(this);
    aesIvEdit_->setReadOnly(true);

    auto *form = new QGridLayout;
    // The .cfg only comes from 导入 .cfg, so the row stays hidden until a file is imported.
    cfgPathLabel_ = new QLabel(QStringLiteral("autodev .cfg"), this);
    form->addWidget(cfgPathLabel_, 0, 0);
    form->addWidget(cfgPathEdit_, 0, 1, 1, 3);
    form->addWidget(new QLabel(QStringLiteral("AES 模式")), 1, 0);
    form->addWidget(aesModeCombo_, 1, 1);
    form->addWidget(new QLabel(QStringLiteral("密钥存储方式")), 1, 2);
    form->addWidget(keyCfgModeCombo_, 1, 3);
    form->addWidget(new QLabel(QStringLiteral("密钥获取方式")), 2, 0);
    form->addWidget(keySourceCombo_, 2, 1);
    form->addWidget(generateKeyButton_, 2, 2);
    form->addWidget(cancelButton_, 2, 3);
    form->addWidget(new QLabel(QStringLiteral("RSA 私钥（PEM）")), 3, 0);
    form->addWidget(privateKeyEdit_, 3, 1);
    form->addWidget(browsePrivateKeyButton, 3, 2);
    form->addWidget(new QLabel(QStringLiteral("AES 密钥")), 4, 0);
    form->addWidget(aesKeyEdit_, 4, 1);
    form->addWidget(browseAesKeyButton, 4, 2);
    form->addWidget(new QLabel(QStringLiteral("AES IV")), 5, 0);
    form->addWidget(aesIvEdit_, 5, 1);
    form->addWidget(browseAesIvButton, 5, 2);
    // The help marker sits right after the checkbox text, so keep the row in one layout.
    auto *bootromRow = new QHBoxLayout;
    bootromRow->addWidget(bodyEncryptCheck_);
    bootromRow->addWidget(bodyEncryptHelp);
    bootromRow->addStretch();
    form->addLayout(bootromRow, 6, 0, 1, 2);
    form->setColumnStretch(1, 1);
    form->setColumnStretch(3, 1);

    auto *loadButton = new QPushButton(QStringLiteral("加载配置"), this);
    auto *saveButton = new QPushButton(QStringLiteral("保存配置"), this);
    auto *bottomButtons = new QHBoxLayout;
    bottomButtons->addStretch();
    bottomButtons->addWidget(loadButton);
    bottomButtons->addWidget(saveButton);

    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    configPathLabel_ = new QLabel(this);
    configPathLabel_->setWordWrap(true);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->addWidget(table_);
    layout->addLayout(tableButtons);
    layout->addLayout(form);
    layout->addLayout(bottomButtons);
    layout->addWidget(configPathLabel_);
    layout->addWidget(statusLabel_);
    setCentralWidget(central);

    connect(importButton, &QPushButton::clicked, this, &MainWindow::importCfg);
    connect(addButton, &QPushButton::clicked, this, &MainWindow::addPartition);
    connect(removeButton, &QPushButton::clicked, this, &MainWindow::removePartition);
    connect(savePartitionsButton, &QPushButton::clicked, this, &MainWindow::savePartitionsToCfg);
    connect(saveButton, &QPushButton::clicked, this, &MainWindow::saveToFile);
    connect(loadButton, &QPushButton::clicked, this, &MainWindow::loadFromFile);
    connect(browsePrivateKeyButton, &QPushButton::clicked, this, &MainWindow::browsePrivateKey);
    connect(browseAesKeyButton, &QPushButton::clicked, this, &MainWindow::browseAesKey);
    connect(browseAesIvButton, &QPushButton::clicked, this, &MainWindow::browseAesIv);
    connect(generateKeyButton_, &QPushButton::clicked, this, &MainWindow::generateAesKey);
    connect(cancelButton_, &QPushButton::clicked, this, &MainWindow::cancelTool);
    connect(keySourceCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onKeySourceChanged);
    connect(keyCfgModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onKeyCfgModeChanged);
    // Every new .cfg path comes from 导入 .cfg or from a loaded JSON; both go through setText.
    connect(cfgPathEdit_, &QLineEdit::textChanged, this, [this] { updateCfgRow(); });
    updateCfgRow();
    onKeySourceChanged();
    // Baseline for the unsaved-change check; loading a file moves it to the loaded state.
    savedFingerprint_ = uiFingerprint();
}

// Show the .cfg row only while a profile is configured.
void MainWindow::updateCfgRow()
{
    const bool hasCfg = !cfgPathEdit_->text().trimmed().isEmpty();
    cfgPathLabel_->setVisible(hasCfg);
    cfgPathEdit_->setVisible(hasCfg);
}

// A valid SDK root contains imde.json and tools/secure_image/secure_image.py.
void MainWindow::resolveSdk(const QString &sdkRoot)
{
    QStringList candidates;
    if (!sdkRoot.isEmpty()) {
        candidates.append(QDir(sdkRoot).absolutePath());
    } else {
        QDir dir = QDir::current();
        while (true) {
            candidates.append(dir.absolutePath());
            if (!dir.cdUp()) {
                break;
            }
        }
    }

    for (const QString &candidate : candidates) {
        const QDir root(candidate);
        if (root.exists(QStringLiteral("imde.json")) &&
            root.exists(QStringLiteral("tools/secure_image/secure_image.py"))) {
            sdkRoot_ = candidate;
            toolPath_ = root.absoluteFilePath(QStringLiteral("tools/secure_image/secure_image.py"));
            break;
        }
    }

    // Keep key material in a default directory outside the SDK tree.
    keyDir_ = defaultWorkDir();
    QDir().mkpath(keyDir_);
    // Keep the default JSON beside the tool; secure_image.py uses it when
    // CONFIG_SECURE_IMAGE_CONFIG is empty.
    currentConfigPath_ = fixedConfigPath(sdkRoot_);
    showConfigPath(configPathLabel_, currentConfigPath_);

    if (sdkRoot_.isEmpty()) {
        statusMessage(QStringLiteral(
            "未找到 SDK 根目录（需同时含 imde.json 与 tools/secure_image/secure_image.py）；"
            "可用 --sdk-root 指定。密钥生成与导出已禁用。"));
        return;
    }

    // Load the default JSON at startup so the UI reflects the file used by packaging.
    // A missing file is valid on first run; report read errors.
    statusMessage(QStringLiteral("SDK 根目录 %1").arg(sdkRoot_));

    // Reopen the JSON saved last time; fall back to the build default when it is gone.
    QString lastSavedPath = QSettings().value(QStringLiteral("lastConfigPath")).toString();
    bool restoredLastSave = false;
    if (!lastSavedPath.isEmpty() && QFileInfo::exists(lastSavedPath)) {
        restoredLastSave = QDir::cleanPath(lastSavedPath) != currentConfigPath_;
        currentConfigPath_ = lastSavedPath;
        showConfigPath(configPathLabel_, currentConfigPath_);
    }

    if (!QFileInfo::exists(currentConfigPath_)) {
        return;
    }
    QString status;
    if (applyConfigFile(currentConfigPath_, &status)) {
        if (restoredLastSave) {
            status += QStringLiteral("；该文件是上次保存的配置");
        }
        statusMessage(status);
        return;
    }
    QMessageBox::warning(this, QStringLiteral("配置加载失败"),
                         QStringLiteral("%1\n\n%2\n\n界面按空白配置显示，保存将覆盖该文件。")
                             .arg(currentConfigPath_, status));
}

void MainWindow::importCfg()
{
    const QString startDir = cfgPathEdit_->text().isEmpty()
                                 ? QDir::homePath()
                                 : QFileInfo(cfgPathEdit_->text()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择 autodev .cfg"), startDir,
        QStringLiteral("cfg (*.cfg);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    // Preserve protect entries until the .cfg can be imported.
    QString note;
    if (importCfgPath(path, pendingProtect_, &note)) {
        statusMessage(note.isEmpty()
                          ? QStringLiteral("已导入 %1 个分区").arg(table_->rowCount())
                          : note);
    }
}

// Import a .cfg and restore protect flags by partition name.
bool MainWindow::importCfgPath(const QString &path, const QStringList &protect, QString *note)
{
    if (note) {
        note->clear();
    }
    if (path.isEmpty()) {
        table_->setRowCount(0);
        pendingProtect_ = protect;
        return false;
    }

    QList<PartitionEntry> entries;
    QString error;
    if (!parseAutodevCfg(path, &entries, &error)) {
        if (note) {
            *note = error;
        }
        QMessageBox::warning(this, QStringLiteral("导入 .cfg 失败"), error);
        pendingProtect_ = protect;
        return false;
    }

    cfgPathEdit_->setText(path);
    fillTable(entries, protect);
    pendingProtect_.clear();

    QStringList unmatched;
    for (const QString &name : protect) {
        bool found = false;
        for (const PartitionEntry &entry : entries) {
            if (entry.name == name) {
                found = true;
                break;
            }
        }
        if (!found) {
            unmatched.append(name);
        }
    }
    if (note && !unmatched.isEmpty()) {
        *note = QStringLiteral("警告：保护项 %1 不在该 .cfg 的分区表中，打包会报错。")
                    .arg(unmatched.join(QStringLiteral(", ")));
    }
    return true;
}

void MainWindow::fillTable(const QList<PartitionEntry> &entries, const QStringList &protect)
{
    table_->setRowCount(0);
    for (const PartitionEntry &entry : entries) {
        const int row = table_->rowCount();
        table_->insertRow(row);
        writeRow(row, entry, protect.contains(entry.name));
    }
}

/** Write one partition entry to the table. */
void MainWindow::writeRow(int row, const PartitionEntry &entry, bool checked)
{
    const bool isUboot = (entry.name == QStringLiteral("uboot"));
    auto *check = new QTableWidgetItem;
    check->setFlags(isUboot ? Qt::ItemIsUserCheckable
                            : (Qt::ItemIsUserCheckable | Qt::ItemIsEnabled));
    check->setCheckState((isUboot || checked) ? Qt::Checked : Qt::Unchecked);
    table_->setItem(row, ColProtect, check);

    // uboot is a built-in protected partition; keep its name fixed.
    auto *nameItem = new QTableWidgetItem(entry.name);
    nameItem->setFlags(isUboot ? (Qt::ItemIsEnabled | Qt::ItemIsSelectable)
                              : (Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable));
    nameItem->setData(kSourceIndexRole, entry.sourceIndex);
    nameItem->setData(kImageSourceRole, entry.imageSource);
    table_->setItem(row, ColName, nameItem);

    const Qt::ItemFlags editable = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable;
    auto *offsetItem = new QTableWidgetItem(formatCfgNumber(entry.offset));
    auto *sizeItem = new QTableWidgetItem(formatCfgNumber(entry.size));
    auto *imageItem = new QTableWidgetItem(entry.image);
    offsetItem->setFlags(editable);
    sizeItem->setFlags(editable);
    imageItem->setFlags(editable);
    table_->setItem(row, ColOffset, offsetItem);
    table_->setItem(row, ColSize, sizeItem);
    table_->setItem(row, ColImage, imageItem);

    // Each row picks its image with a dialog; the row is resolved from the button so that
    // removing rows cannot leave a button pointing at another partition.
    auto *browseButton = new QPushButton(QStringLiteral("浏览…"));
    connect(browseButton, &QPushButton::clicked, this,
            [this, browseButton]() { browseImageForRow(rowOfButton(browseButton)); });
    table_->setCellWidget(row, ColBrowse, browseButton);
}

/** Row owning a browse button; -1 when the button is no longer in the table. */
int MainWindow::rowOfButton(const QWidget *button) const
{
    for (int row = 0; row < table_->rowCount(); ++row) {
        if (table_->cellWidget(row, ColBrowse) == button) {
            return row;
        }
    }
    return -1;
}

/** Parse a decimal or 0x-prefixed table value. */
bool MainWindow::parseCellNumber(int row, int column, const QString &label, quint64 *value,
                                 QString *error) const
{
    const QTableWidgetItem *item = table_->item(row, column);
    const QString text = item ? item->text().trimmed() : QString();
    bool ok = false;
    const quint64 parsed = text.toULongLong(&ok, 0);
    if (!ok) {
        *error = QStringLiteral("第 %1 行的「%2」无法解析：%3（可写 0x 十六进制或十进制）")
                     .arg(row + 1)
                     .arg(label, text.isEmpty() ? QStringLiteral("空") : text);
        return false;
    }
    *value = parsed;
    return true;
}

/** Collect and validate the table, including input images for protected partitions. */
bool MainWindow::collectPartitions(QList<PartitionEntry> *entries, QString *error) const
{
    entries->clear();
    if (table_->rowCount() == 0) {
        *error = QStringLiteral("分区表为空：请先「导入 .cfg」，或「添加分区」自行填写。");
        return false;
    }

    for (int row = 0; row < table_->rowCount(); ++row) {
        const QTableWidgetItem *nameItem = table_->item(row, ColName);
        const QTableWidgetItem *checkItem = table_->item(row, ColProtect);
        const QTableWidgetItem *imageItem = table_->item(row, ColImage);

        PartitionEntry entry;
        entry.name = nameItem ? nameItem->text().trimmed() : QString();
        if (entry.name.isEmpty()) {
            *error = QStringLiteral("第 %1 行的分区名为空。").arg(row + 1);
            return false;
        }
        const QVariant sourceIndex = nameItem->data(kSourceIndexRole);
        entry.sourceIndex = sourceIndex.isValid() ? sourceIndex.toInt() : -1;
        entry.imageSource = nameItem->data(kImageSourceRole).toString();
        entry.image = imageItem ? imageItem->text().trimmed() : QString();
        if (!parseCellNumber(row, ColOffset, QStringLiteral("偏移 offset"), &entry.offset, error) ||
            !parseCellNumber(row, ColSize, QStringLiteral("大小 size"), &entry.size, error)) {
            return false;
        }

        const bool checked = checkItem && checkItem->checkState() == Qt::Checked;
        if (checked && entry.name != QStringLiteral("uboot") && entry.image.isEmpty()) {
            *error = QStringLiteral("分区 %1 勾了保护但没有输入镜像：secure_image.py 按 .cfg 里 "
                                    "该分区的 attribute 取载荷，缺了打包会失败。")
                         .arg(entry.name);
            return false;
        }
        entries->append(entry);
    }
    return validateAutodevPartitions(*entries, error);
}

/** Add an empty partition row and focus its name cell. */
void MainWindow::addPartition()
{
    const int row = table_->rowCount();
    table_->insertRow(row);
    writeRow(row, PartitionEntry(), false);
    table_->setCurrentCell(row, ColName);
    table_->editItem(table_->item(row, ColName));
    statusMessage(QStringLiteral("已添加一行：填分区名、偏移、大小；勾了保护的还要填输入镜像。"));
}

/** Remove the selected partition; uboot cannot be removed. */
void MainWindow::removePartition()
{
    const int row = table_->currentRow();
    const QTableWidgetItem *nameItem = row >= 0 ? table_->item(row, ColName) : nullptr;
    if (!nameItem) {
        statusMessage(QStringLiteral("先选中要删除的分区行。"));
        return;
    }
    const QString name = nameItem->text().trimmed();
    if (name == QStringLiteral("uboot")) {
        QMessageBox::warning(this, QStringLiteral("删除分区"),
                             QStringLiteral("uboot 是 secure_image.py 固定的保护分区，不能删除。"));
        return;
    }
    table_->removeRow(row);
    statusMessage(QStringLiteral("已删除分区 %1；「保存分区表到 .cfg」后它在 .cfg 里的 "
                                 "[storage.*] 分区行与 [firmware] 镜像项会一并移除。")
                      .arg(name.isEmpty() ? QStringLiteral("(未命名)") : name));
}

// Start the image dialog in the packaging output directory on first use.
QString MainWindow::imageBrowseDir() const
{
    if (sdkRoot_.isEmpty()) {
        return QDir::currentPath();
    }
    const QString artifacts = QDir(sdkRoot_).absoluteFilePath(QStringLiteral("build/artifacts"));
    return QFileInfo(artifacts).isDir() ? artifacts : sdkRoot_;
}

/** Pick the input image of one partition row.
 * The image cell stays editable by hand; this only fills it with a chosen path.
 * @param row Table row the pressed browse button belongs to; -1 is ignored.
 */
void MainWindow::browseImageForRow(int row)
{
    if ((row < 0) || (row >= table_->rowCount())) {
        return;
    }
    const QString startDir = imageDir_.isEmpty() ? imageBrowseDir() : imageDir_;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择分区镜像"), startDir,
        QStringLiteral("镜像 (*.bin *.img *.raw);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    // Remember the directory for the next pick, like the key file dialogs do.
    imageDir_ = QFileInfo(path).absolutePath();
    QTableWidgetItem *item = table_->item(row, ColImage);
    if (!item) {
        item = new QTableWidgetItem;
        table_->setItem(row, ColImage, item);
    }
    item->setText(path);
    const QTableWidgetItem *nameItem = table_->item(row, ColName);
    statusMessage(QStringLiteral("分区 %1 的输入镜像已设为 %2")
                      .arg(nameItem ? nameItem->text().trimmed() : QStringLiteral("(未命名)"), path));
}

QStringList MainWindow::collectProtect() const
{
    QStringList protect;
    for (int row = 0; row < table_->rowCount(); ++row) {
        const QTableWidgetItem *nameItem = table_->item(row, ColName);
        const QTableWidgetItem *checkItem = table_->item(row, ColProtect);
        if (!nameItem || !checkItem) {
            continue;
        }
        const QString name = nameItem->text().trimmed();
        if (name.isEmpty() || name == QStringLiteral("uboot")) {
            continue;
        }
        if (checkItem->checkState() == Qt::Checked) {
            protect.append(name);
        }
    }
    return protect;
}

/** Write the table to .cfg and reload the result after success. */
void MainWindow::savePartitionsToCfg()
{
    QList<PartitionEntry> entries;
    QString error;
    if (!collectPartitions(&entries, &error)) {
        QMessageBox::warning(this, QStringLiteral("分区表不可用"), error);
        return;
    }
    const QStringList protect = collectProtect();

    QString path = expandTilde(cfgPathEdit_->text().trimmed());
    if (path.isEmpty()) {
        path = QFileDialog::getSaveFileName(
            this, QStringLiteral("生成 .cfg"), defaultWorkDir() + QStringLiteral("/secure_image.cfg"),
            QStringLiteral("cfg (*.cfg);;所有文件 (*)"));
        if (path.isEmpty()) {
            return;
        }
    }
    const bool generating = !QFileInfo::exists(path);
    const QString question =
        generating
            ? QStringLiteral("%1 不存在，将新建一份只含分区布局与各分区输入镜像的 .cfg。\n\n"
                             "这份文件够 secure_image 打包时当 --cfg 用；交给 autodev 烧录前需自行"
                             "补全 [ddr]、[sfc] 等段。\n\n继续？")
                  .arg(path)
            : QStringLiteral("将把 %1 里的分区信息改成界面上的内容：只改 [storage.nand]/"
                             "[storage.nor] 里的 PartitionN 行与 [firmware] 里的镜像路径，"
                             "[ddr]、[storage]、[debug] 等段、每行其余字段与文件原有的行尾一律"
                             "不动，写前先留一份备份。\n\n继续？")
                  .arg(path);
    if (QMessageBox::question(this, generating ? QStringLiteral("生成 .cfg")
                                               : QStringLiteral("写回 .cfg"),
                              question) != QMessageBox::Yes) {
        return;
    }

    if (!writeAutodevCfg(path, entries, &error)) {
        QMessageBox::warning(this, QStringLiteral("写入 .cfg 失败"), error);
        return;
    }
    cfgPathEdit_->setText(path);
    QString note;
    importCfgPath(path, protect, &note);
    // The JSON table is the standalone source; a configured .cfg is synchronized on save.
    statusMessage(
        (generating ? QStringLiteral("已生成 %1（分区布局的唯一载体）")
                    : QStringLiteral("已写回 %1，备份在 %1.bak（只改了分区信息）"))
            .arg(path) +
        QStringLiteral("；点「保存配置」把该路径记进配置文件，打包才会用它。"));
}

void MainWindow::saveToFile()
{
    // The default JSON path requires a valid SDK root.
    if (currentConfigPath_.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("保存失败"),
                             QStringLiteral("未找到 SDK 根目录，无法确定配置的固定位置；"
                                            "请用 --sdk-root 指定 SDK 根目录后重试。"));
        return;
    }
    // eFuse programming cannot be undone, so a configuration that stores the key
    // there asks for confirmation before anything is written.
    const int keyStorageMode = keyCfgModeCombo_->currentIndex();
    if (keyStorageMode != 0) {
        QString warning = QStringLiteral(
            "密钥存储模式 %1 的密钥保存在 eFuse 中：熔丝一经烧写不可逆，写错无法擦除，"
            "只能更换芯片或调整密钥方案。\n\n").arg(keyStorageMode);
        warning += QStringLiteral(
            "请确认板上熔丝里的密钥与这份配置的 AES 密钥配套，不配套的板子无法启动。\n\n");
        warning += QStringLiteral("仍要保存这份配置吗？");
        if (QMessageBox::warning(this, QStringLiteral("不可逆操作提醒"), warning,
                                 QMessageBox::Yes | QMessageBox::No,
                                 QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
    }

    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("保存配置"), currentConfigPath_,
        QStringLiteral("JSON (*.json);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }

    const QStringList problems = invalidPaths(path);
    if (!problems.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("保存失败"),
                             QStringLiteral("以下路径不可用：\n\n%1").arg(problems.join(QStringLiteral("\n"))));
        return;
    }

    SecureImageConfig cfg;
    cfg.schema_version = 1;
    cfg.cfg_path = cfgPathEdit_->text().trimmed();
    cfg.protect = collectProtect();
    QList<PartitionEntry> partitions;
    if (table_->rowCount() > 0) {
        QString partitionError;
        if (!collectPartitions(&partitions, &partitionError)) {
            QMessageBox::warning(this, QStringLiteral("保存失败"), partitionError);
            return;
        }
        if (!cfg.cfg_path.isEmpty()) {
            QString cfgPath = expandTilde(cfg.cfg_path);
            if (!QFileInfo(cfgPath).isAbsolute()) {
                cfgPath = QDir(QFileInfo(path).absolutePath()).filePath(cfgPath);
            }
            if (!writeAutodevCfg(cfgPath, partitions, &partitionError)) {
                QMessageBox::warning(this, QStringLiteral("同步 .cfg 失败"), partitionError);
                return;
            }
            cfg.cfg_path = cfgPath;
            cfgPathEdit_->setText(cfgPath);
        }
    }
    cfg.partitions = partitions;

    // New JSON files keep image paths with their partition records. Preserve the old map only
    // when loading a pre-partitions JSON that has no table to migrate.
    QMap<QString, QString> partitionImages = partitionImages_;
    if (!partitions.isEmpty()) {
        partitionImages.clear();
    }
    cfg.partition_images = partitionImages;
    partitionImages_ = partitionImages;
    cfg.private_key_path = privateKeyEdit_->text().trimmed();
    cfg.aes_mode = aesModeCombo_->currentIndex();
    cfg.aes_key_cfg_mode = keyCfgModeCombo_->currentIndex();
    cfg.spl_body_encrypt = bodyEncryptCheck_->isChecked();
    cfg.aes_key = aesKeyEdit_->text().trimmed();
    cfg.aes_iv = aesIvEdit_->text().trimmed();

    QDir().mkpath(QFileInfo(path).absolutePath());
    QString error;
    if (!saveConfig(path, cfg, &error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), error);
        return;
    }
    currentConfigPath_ = path;
    showConfigPath(configPathLabel_, currentConfigPath_);
    // Remember the save target so the next launch opens this file instead of the build default.
    QSettings().setValue(QStringLiteral("lastConfigPath"), path);
    savedFingerprint_ = uiFingerprint();
    // Report when the selected save path is not the default build input.
    if (QDir::cleanPath(path) == fixedConfigPath(sdkRoot_)) {
        statusMessage(QStringLiteral("已保存 %1 个保护项到 %2，打包将直接读取该文件")
                          .arg(cfg.protect.size())
                          .arg(path));
    } else {
        statusMessage(QStringLiteral("已保存 %1 个保护项到 %2；该位置不是打包默认读取的配置文件，"
                                     "需把 CONFIG_SECURE_IMAGE_CONFIG 指向它")
                          .arg(cfg.protect.size())
                          .arg(path));
    }
}

/** Load a JSON configuration into the UI. */
bool MainWindow::applyConfigFile(const QString &path, QString *status)
{
    SecureImageConfig cfg;
    QString error;
    QStringList legacyFields;
    if (!loadConfig(path, &cfg, &error, &legacyFields)) {
        *status = error;
        return false;
    }
    currentConfigPath_ = path;
    QString cfgPath = expandTilde(cfg.cfg_path);
    if (!cfgPath.isEmpty() && !QFileInfo(cfgPath).isAbsolute()) {
        cfgPath = QDir(QFileInfo(path).absolutePath()).filePath(cfgPath);
    }
    cfgPathEdit_->setText(cfgPath);
    partitionImages_ = cfg.partition_images;
    privateKeyEdit_->setText(cfg.private_key_path);
    aesModeCombo_->setCurrentIndex((cfg.aes_mode >= 0 && cfg.aes_mode <= 3) ? cfg.aes_mode : 1);
    keyCfgModeCombo_->setCurrentIndex(cfg.aes_key_cfg_mode);
    bodyEncryptCheck_->setChecked(cfg.spl_body_encrypt);
    aesKeyEdit_->setText(cfg.aes_key);
    aesIvEdit_->setText(cfg.aes_iv);

    // A real .cfg is authoritative when present. Otherwise restore the standalone JSON table.
    QString note;
    const QString resolvedCfgPath = expandTilde(cfgPathEdit_->text().trimmed());
    if (!resolvedCfgPath.isEmpty() && QFileInfo::exists(resolvedCfgPath)) {
        if (!importCfgPath(resolvedCfgPath, cfg.protect, &note)) {
            table_->setRowCount(0);
            pendingProtect_.clear();
            *status = QStringLiteral("配置中的 .cfg 无法加载：%1").arg(note);
            return false;
        }
    } else {
        fillTable(cfg.partitions, cfg.protect);
        if (!cfg.cfg_path.isEmpty() && !cfg.partitions.isEmpty()) {
            note = QStringLiteral("未找到 .cfg，已使用 JSON 中保存的分区表。\n");
        }
        pendingProtect_.clear();
    }

    QString message = QStringLiteral("已加载 %1").arg(path);
    if (!note.isEmpty()) {
        message += QStringLiteral("；") + note;
    }
    if (!legacyFields.isEmpty()) {
        message += QStringLiteral("；已忽略旧版字段 %1（保存后不再写出）")
                       .arg(legacyFields.join(QStringLiteral(", ")));
    }
    *status = message;
    savedFingerprint_ = uiFingerprint();
    return true;
}

void MainWindow::loadFromFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("加载配置"), currentConfigPath_,
        QStringLiteral("JSON (*.json);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    QString status;
    if (!applyConfigFile(path, &status)) {
        QMessageBox::warning(this, QStringLiteral("加载失败"), status);
        return;
    }
    // Keep the displayed path synchronized with the save target.
    showConfigPath(configPathLabel_, currentConfigPath_);
    statusMessage(status);
}

/** Fingerprint of every field the user can edit, used to detect unsaved changes. */
QString MainWindow::uiFingerprint() const
{
    QStringList fields;
    fields << cfgPathEdit_->text().trimmed()
           << privateKeyEdit_->text().trimmed()
           << aesKeyEdit_->text().trimmed()
           << aesIvEdit_->text().trimmed()
           << QString::number(aesModeCombo_->currentIndex())
           << QString::number(keyCfgModeCombo_->currentIndex())
           << QString::number(bodyEncryptCheck_->isChecked() ? 1 : 0);
    for (int row = 0; row < table_->rowCount(); ++row) {
        QStringList cells;
        cells << QStringLiteral("row");
        for (int column = ColProtect; column <= ColImage; ++column) {
            const QTableWidgetItem *item = table_->item(row, column);
            if (!item) {
                cells << QString();
            } else if (column == ColProtect) {
                cells << QString::number(static_cast<int>(item->checkState()));
            } else {
                cells << item->text();
            }
        }
        fields << cells.join(QChar('|'));
    }
    return fields.join(QChar('\n'));
}

/** Window close: discard only after the user confirms that edits are lost. */
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (savedFingerprint_ != uiFingerprint() &&
        QMessageBox::question(this, QStringLiteral("退出确认"),
                              QStringLiteral("当前配置有未保存的修改，退出后这些修改会丢失。\n\n"
                                             "仍要退出吗？"),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::browsePrivateKey()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择 RSA-4096 私钥或公钥"), keyDir_,
        QStringLiteral("PEM (*.pem);;所有文件 (*)"));
    if (!path.isEmpty()) {
        privateKeyEdit_->setText(path);
        keyDir_ = QFileInfo(path).absolutePath();
    }
}

// Enable key generation only when the generation source is selected.
void MainWindow::onKeySourceChanged()
{
    if (process_->state() != QProcess::NotRunning) {
        return;
    }
    generateKeyButton_->setEnabled(keySourceCombo_->currentIndex() == 1);
}

/* Key storage modes 1..7 read the key from eFuse; 0 keeps it in the header. */
void MainWindow::onKeyCfgModeChanged()
{
    const int keyCfgMode = keyCfgModeCombo_->currentIndex();
    const QString prefix = QStringLiteral("密钥存储方式 %1：").arg(keyCfgMode);
    if (keyCfgMode == 0) {
        statusMessage(prefix + QStringLiteral("完整密钥放在安全头里，不使用 eFuse。"));
    } else if (keyCfgMode >= 4 && keyCfgMode <= 6) {
        statusMessage(prefix + QStringLiteral(
            "密钥前 16 字节烧进 eFuse，后 16 字节仍放在安全头里；"
            "打包时依然要选 AES 密钥文件，烧写材料和头部半密钥都由它推导。"));
    } else {
        statusMessage(prefix + QStringLiteral(
            "密钥全部烧进 eFuse；打包时依然要选 AES 密钥文件，烧写材料由它推导。"));
    }
}

void MainWindow::browseAesKey()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择 AES 密钥文件"), keyDir_,
        QStringLiteral("密钥文件 (*.hex *.bin *.txt);;所有文件 (*)"));
    if (!path.isEmpty()) {
        aesKeyEdit_->setText(path);
        keyDir_ = QFileInfo(path).absolutePath();
    }
}

void MainWindow::browseAesIv()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择 AES IV 文件"), keyDir_,
        QStringLiteral("IV 文件 (*.hex *.bin *.txt);;所有文件 (*)"));
    if (!path.isEmpty()) {
        aesIvEdit_->setText(path);
        keyDir_ = QFileInfo(path).absolutePath();
    }
}

// Generate key files with secure_image.py; eFuse programming is external.
void MainWindow::generateAesKey()
{
    if (sdkRoot_.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("生成失败"),
                             QStringLiteral("未找到 SDK 根目录，无法调用 secure_image.py。"));
        return;
    }
    const QString outDir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择密钥输出目录（不得位于 SDK 目录树内）"), keyDir_);
    if (outDir.isEmpty()) {
        return;
    }
    if (isInsideDirectory(outDir, sdkRoot_)) {
        QMessageBox::warning(this, QStringLiteral("生成失败"),
                             QStringLiteral("输出目录位于 SDK 目录树内，工具会拒绝：%1").arg(outDir));
        return;
    }

    // Key length follows the selected storage mode: 1..3 are AES-128, 4..7 are AES-256.
    const int keyCfgMode = keyCfgModeCombo_->currentIndex();
    const bool modeUsesAes128 = keyCfgMode >= 1 && keyCfgMode <= 3;
    const int aesMode = aesModeCombo_->currentIndex();
    const bool aesIs128 = aesMode == 0 || aesMode == 2;
    if (keyCfgMode != 0 && modeUsesAes128 != aesIs128) {
        QMessageBox::warning(
            this, QStringLiteral("生成失败"),
            QStringLiteral("密钥存储方式 %1 只适用于 %2，与当前 AES 模式不匹配。")
                .arg(keyCfgMode)
                .arg(modeUsesAes128 ? QStringLiteral("AES-128") : QStringLiteral("AES-256")));
        return;
    }

    // --rsa-key and --aes-iv make the tool emit the other two key files as well,
    // so one round fills the RSA private key, AES key and IV fields.
    const QStringList arguments{
        toolPath_, QStringLiteral("generate-key"),
        QStringLiteral("--aes-key-cfg-mode"), QString::number(keyCfgMode),
        QStringLiteral("--out-dir"), outDir,
        QStringLiteral("--sdk-root"), sdkRoot_,
        QStringLiteral("--rsa-key"),
        QStringLiteral("--aes-iv"),
    };
    startTool(arguments, QStringLiteral("generate-key"));
}

void MainWindow::cancelTool()
{
    if (process_->state() == QProcess::NotRunning) {
        return;
    }
    cancelRequested_ = true;
    process_->kill();
}

// Run tool commands asynchronously so the UI remains responsive.
void MainWindow::startTool(const QStringList &arguments, const QString &action)
{
    if (process_->state() != QProcess::NotRunning) {
        return;
    }
    runningAction_ = action;
    cancelRequested_ = false;
    toolStdout_.clear();
    toolStderr_.clear();
    setToolRunning(true);
    statusMessage(QStringLiteral("%1 执行中…").arg(action));
    process_->start(pythonPath(), arguments);
}

// Buffer child-process output until the process finishes.
void MainWindow::onToolOutput()
{
    toolStdout_ += process_->readAllStandardOutput();
    toolStderr_ += process_->readAllStandardError();
}

void MainWindow::onToolFinished()
{
    const QString action = runningAction_;
    const bool cancelled = cancelRequested_;
    const bool crashed = (process_->exitStatus() == QProcess::CrashExit);
    const int exitCode = process_->exitCode();
    // Read remaining output after completion.
    toolStdout_ += process_->readAllStandardOutput();
    toolStderr_ += process_->readAllStandardError();
    const QByteArray standardOutput = toolStdout_;
    const QByteArray standardError = toolStderr_;
    runningAction_.clear();
    cancelRequested_ = false;
    setToolRunning(false);

    if (cancelled) {
        statusMessage(QStringLiteral("已取消 %1").arg(action));
        return;
    }
    if (crashed) {
        QMessageBox::warning(this, QStringLiteral("%1 失败").arg(action),
                             QStringLiteral("进程异常终止。"));
        return;
    }
    if (exitCode != 0) {
        QMessageBox::warning(this, QStringLiteral("%1 失败").arg(action),
                             QString::fromUtf8(standardError).trimmed());
        statusMessage(QStringLiteral("%1 失败").arg(action));
        return;
    }

    if (action == QStringLiteral("generate-key")) {
        parseGeneratedKey(standardOutput);
    }
}

void MainWindow::onToolError()
{
    if (process_->error() == QProcess::FailedToStart) {
        runningAction_.clear();
        cancelRequested_ = false;
        setToolRunning(false);
        QMessageBox::warning(
            this, QStringLiteral("无法启动工具"),
            QStringLiteral("无法启动 %1。请确认已安装 python3，或用 --sdk-root 指向含 "
                           "tools/secure_image/ 的 SDK 根目录。")
                .arg(pythonPath()));
    }
}

// Parse the generate-key JSON result.
void MainWindow::parseGeneratedKey(const QByteArray &standardOutput)
{
    QJsonObject object;
    QString error;
    if (!parseToolJson(standardOutput, &object, &error)) {
        QMessageBox::warning(this, QStringLiteral("生成密钥失败"), error);
        return;
    }
    const QString keyFile = object.value(QStringLiteral("key_file")).toString();
    const QString keyFile128 = object.value(QStringLiteral("key_file_128")).toString();
    const QString rsaKeyFile = object.value(QStringLiteral("rsa_private_key")).toString();
    const QString aesIvFile = object.value(QStringLiteral("aes_iv_file")).toString();

    // Mode 0 stores the complete key in the header; choose the length for the AES mode.
    const int aesMode = aesModeCombo_->currentIndex();
    const bool isAes128 = (aesMode == 0 || aesMode == 2);
    const QString chosenKey = (isAes128 && !keyFile128.isEmpty()) ? keyFile128 : keyFile;
    // Fill each field the tool reported; an absent entry keeps the current value.
    if (!rsaKeyFile.isEmpty()) {
        privateKeyEdit_->setText(rsaKeyFile);
    }
    if (!chosenKey.isEmpty()) {
        aesKeyEdit_->setText(chosenKey);
    }
    if (!aesIvFile.isEmpty()) {
        aesIvEdit_->setText(aesIvFile);
    }
    if (!chosenKey.isEmpty()) {
        keyDir_ = QFileInfo(chosenKey).absolutePath();
    }
    QMessageBox::information(
        this, QStringLiteral("密钥已生成并填入"),
        QStringLiteral("RSA 私钥：%1\nAES 密钥：%2\nAES IV：%3\n\n"
                       "打包时 SPL 签名与加密使用上述密钥，与板上熔丝里已烧写的密钥不配套的"
                       "镜像无法启动。")
            .arg(rsaKeyFile, chosenKey, aesIvFile));
    statusMessage(QStringLiteral("已生成密钥并填入私钥、密钥、IV；保存配置后可用该 JSON 打包。"));
}

// Validate configured paths using the same JSON-directory base as secure_image.py.
QStringList MainWindow::invalidPaths(const QString &configPath) const
{
    struct PathField {
        QString label;
        QString value;
        bool keyMaterial;
    };
    const QList<PathField> fields{
        {QStringLiteral("autodev .cfg"), cfgPathEdit_->text().trimmed(), false},
        {QStringLiteral("RSA 私钥"), privateKeyEdit_->text().trimmed(), true},
        {QStringLiteral("AES 密钥"), aesKeyEdit_->text().trimmed(), true},
        {QStringLiteral("AES IV"), aesIvEdit_->text().trimmed(), true},
    };

    const QString configDir = QFileInfo(configPath).absolutePath();
    QStringList problems;
    for (const PathField &field : fields) {
        if (field.value.isEmpty()) {
            continue;
        }
        const QString resolved = resolvePathValue(field.value, configDir);
        if (!QFileInfo::exists(resolved)) {
            problems.append(QStringLiteral("%1 不存在：%2").arg(field.label, field.value));
            continue;
        }
        if (field.keyMaterial && !sdkRoot_.isEmpty() && isInsideDirectory(resolved, sdkRoot_)) {
            problems.append(QStringLiteral("%1 位于 SDK 目录树内，密钥必须放在仓库外：%2")
                                .arg(field.label, field.value));
        }
    }

    /*
     * Reject AES parameters the packer rejects, so the mismatch surfaces while editing
     * instead of at packaging time: key width, key storage mode width, and IV.
     */
    const int aesMode = aesModeCombo_->currentIndex();
    const int keyCfgMode = keyCfgModeCombo_->currentIndex();
    const bool isAes128 = (aesMode == 0 || aesMode == 2);
    const bool isCbc = (aesMode == 0 || aesMode == 1);

    // Modes 1..3 read an AES-128 key from eFuse, modes 4..7 an AES-256 key.
    if (keyCfgMode >= 1 && keyCfgMode <= 3 && !isAes128) {
        problems.append(QStringLiteral("密钥存储方式 %1 只适用于 AES-128，与所选 aes_mode %2 不符")
                            .arg(keyCfgMode)
                            .arg(aesMode));
    }
    if (keyCfgMode >= 4 && isAes128) {
        problems.append(QStringLiteral("密钥存储方式 %1 只适用于 AES-256，与所选 aes_mode %2 不符")
                            .arg(keyCfgMode)
                            .arg(aesMode));
    }

    const QString keyValue = aesKeyEdit_->text().trimmed();
    if (!keyValue.isEmpty()) {
        const qint64 keyLength = keyFileByteLength(resolvePathValue(keyValue, configDir));
        const qint64 expectedKeyLength = isAes128 ? 16 : 32;
        if (keyLength > 0 && keyLength != expectedKeyLength) {
            problems.append(QStringLiteral("aes_key 为 %1 字节，与所选 aes_mode %2（需 %3 字节）不符：%4")
                                .arg(keyLength)
                                .arg(aesMode)
                                .arg(expectedKeyLength)
                                .arg(keyValue));
        }
    }

    const QString ivValue = aesIvEdit_->text().trimmed();
    if (ivValue.isEmpty()) {
        if (isCbc) {
            problems.append(QStringLiteral("CBC 模式（aes_mode %1）必须设置 16 字节的 AES IV").arg(aesMode));
        }
    } else {
        const qint64 ivLength = keyFileByteLength(resolvePathValue(ivValue, configDir));
        if (ivLength > 0 && ivLength != 16) {
            problems.append(QStringLiteral("AES IV 为 %1 字节，必须为 16 字节：%2")
                                .arg(ivLength)
                                .arg(ivValue));
        }
    }

    for (int row = 0; row < table_->rowCount(); ++row) {
        const QTableWidgetItem *imageItem = table_->item(row, ColImage);
        const QTableWidgetItem *nameItem = table_->item(row, ColName);
        const QString image = imageItem ? imageItem->text().trimmed() : QString();
        if (image.isEmpty()) {
            continue;
        }
        QString resolved = expandTilde(image);
        if (!QFileInfo(resolved).isAbsolute()) {
            resolved = QDir(configDir).filePath(resolved);
        }
        if (!QFileInfo::exists(resolved)) {
            problems.append(QStringLiteral("分区镜像 %1 不存在：%2")
                                .arg(nameItem ? nameItem->text().trimmed() : QStringLiteral("(未命名)"),
                                     image));
        }
    }
    return problems;
}

// Prefer the SDK Python runtime, then fall back to python3 on PATH.
QString MainWindow::pythonPath() const
{
    if (!sdkRoot_.isEmpty()) {
        const QString bundled = sdkRoot_ + QStringLiteral("/tools/python/bin/python3");
        if (QFileInfo::exists(bundled)) {
            return bundled;
        }
    }
    return QStringLiteral("python3");
}

void MainWindow::setToolRunning(bool running)
{
    cancelButton_->setEnabled(running);
    if (running) {
        generateKeyButton_->setEnabled(false);
    } else {
        onKeySourceChanged();
    }
}

void MainWindow::statusMessage(const QString &text)
{
    statusLabel_->setText(text);
}

// Helpers.

// Expand a leading ~ for Qt file checks while preserving the configured path.
static QString expandTilde(const QString &path)
{
    if (path == QStringLiteral("~")) {
        return QDir::homePath();
    }
    if (path.startsWith(QStringLiteral("~/"), Qt::CaseSensitive)) {
        return QDir::homePath() + path.mid(1);
    }
    return path;
}

// Default working directory for configuration and key material, outside the SDK tree.
static QString defaultWorkDir()
{
    return QDir::homePath() + QStringLiteral("/secure_image");
}

// Return the fixed JSON path beside the tool, or an empty path without an SDK root.
static QString fixedConfigPath(const QString &sdkRoot)
{
    return sdkRoot.isEmpty()
               ? QString()
               : QDir::cleanPath(sdkRoot + QStringLiteral("/tools/secure_image/secure_image.json"));
}

// Keep the JSON path explanation consistent at startup and save time.
static void showConfigPath(QLabel *label, const QString &path)
{
    if (path.isEmpty()) {
        label->setText(QStringLiteral(
            "未找到 SDK 根目录，无法确定配置的固定位置；配置固定写在 "
            "<SDK>/tools/secure_image/secure_image.json，请用 --sdk-root 指定 SDK 根目录。"));
        return;
    }
    label->setText(QStringLiteral(
        "配置写入 %1，imde build 将直接读取其中的全部安全参数。"
        "如需使用另一份 JSON，请在 CONFIG_SECURE_IMAGE_CONFIG 中指定路径。")
                       .arg(path));
}

static bool parseToolJson(const QByteArray &output, QJsonObject *object, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(output, &parseError);
    if (doc.isNull() || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("工具输出不是合法 JSON（%1）：\n%2")
                         .arg(parseError.errorString(), QString::fromUtf8(output).trimmed());
        }
        return false;
    }
    *object = doc.object();
    return true;
}

static bool isInsideDirectory(const QString &path, const QString &directory)
{
    const QString target = QFileInfo(path).absoluteFilePath();
    const QString root = QDir(directory).absolutePath();
    return target == root || target.startsWith(root + QLatin1Char('/'));
}

// Resolve a path field the way secure_image.py does: a leading '@' marks a file path and is
// dropped, '~' expands to the home directory, and a relative path starts at the JSON directory.
static QString resolvePathValue(const QString &value, const QString &baseDir)
{
    QString path = value;
    if (path.startsWith(QLatin1Char('@'))) {
        path = path.mid(1);
    }
    path = expandTilde(path);
    if (!QFileInfo(path).isAbsolute()) {
        path = QDir(baseDir).filePath(path);
    }
    return path;
}

// Report the key file size the packer will see, or 0 when the file cannot be read.
static qint64 keyFileByteLength(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return 0;
    }
    const QByteArray raw = file.readAll();
    file.close();

    // Compact hex text, the form generate-key writes, counts two characters per byte.
    const QByteArray compact = raw.simplified().replace(' ', "");
    bool isHex = !compact.isEmpty() && compact.size() % 2 == 0;
    for (const char character : compact) {
        const bool isDigit = character >= '0' && character <= '9';
        const bool isAlpha = (character >= 'a' && character <= 'f') ||
                             (character >= 'A' && character <= 'F');
        if (!isDigit && !isAlpha) {
            isHex = false;
            break;
        }
    }
    return isHex ? compact.size() / 2 : raw.size();
}
