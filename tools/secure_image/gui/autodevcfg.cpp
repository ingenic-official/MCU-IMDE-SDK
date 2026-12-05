#include "autodevcfg.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QMap>
#include <QPair>
#include <QSaveFile>
#include <QSet>
#include <QStringList>

// Preserve source line endings; use CRLF for newly created files.
static const char *const kDefaultEol = "\r\n";

// Parse the .cfg as INI data and remove optional value quotes.
static QMap<QString, QMap<QString, QString>> readSections(const QString &path, QString *error)
{
    QMap<QString, QMap<QString, QString>> sections;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) {
            *error = QStringLiteral("cannot open %1").arg(path);
        }
        return sections;
    }

    QString section;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) ||
            line.startsWith(QLatin1Char(';'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2).trimmed();
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq < 0) {
            continue;
        }
        const QString key = line.left(eq).trimmed();
        QString value = line.mid(eq + 1).trimmed();
        if (value.size() >= 2 &&
            ((value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) ||
             (value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))))) {
            value = value.mid(1, value.size() - 2);
        }
        sections[section][key] = value;
    }
    return sections;
}

/** Resolve a cfg image path; a relative path belongs to the cfg directory. */
static QString resolveCfgImage(const QString &value, const QString &cfgDir)
{
    if (value.isEmpty()) {
        return value;
    }
    return QFileInfo(value).isAbsolute() ? value : QDir(cfgDir).filePath(value);
}

/** Return the text to write for an image: the original cfg text while unchanged. */
static QString imageForCfg(const PartitionEntry &entry, const QString &cfgDir)
{
    if (entry.imageSource.isEmpty()) {
        return entry.image;
    }
    if (entry.image == resolveCfgImage(entry.imageSource, cfgDir)) {
        return entry.imageSource;
    }
    return entry.image;
}

/** Parse a PartitionN row into an entry; the section name is kept for write-back. */
static bool parsePartitionRow(const QString &section, const QString &key,
                              const QStringList &fields, int minFields, int index,
                              PartitionEntry *entry, QString *error)
{
    if (fields.size() < minFields) {
        if (error) {
            *error = QStringLiteral("invalid [%1] %2 entry").arg(section, key);
        }
        return false;
    }
    bool offsetOk = false;
    bool sizeOk = false;
    entry->name = fields.at(0).trimmed();
    entry->offset = fields.at(1).trimmed().toULongLong(&offsetOk, 0);
    entry->size = fields.at(2).trimmed().toULongLong(&sizeOk, 0);
    if (!offsetOk || !sizeOk) {
        if (error) {
            *error = QStringLiteral("invalid offset or size in [%1] %2").arg(section, key);
        }
        return false;
    }
    entry->sourceIndex = index;
    return true;
}

/** Return the active [storage.nor]/[storage.nand] section, or an empty name. */
static QString selectStorageSection(const QMap<QString, QMap<QString, QString>> &sections,
                                    QString *error)
{
    QStringList available;
    for (const QString &name : {QStringLiteral("storage.nand"), QStringLiteral("storage.nor")}) {
        if (sections.contains(name)) {
            available << name;
        }
    }
    if (available.isEmpty()) {
        if (error) {
            *error = sections.contains(QStringLiteral("spiPartition"))
                         ? QStringLiteral("该 cfg 属于旧烧录工具（[spiPartition]/[policyN]），"
                                          "已不再支持；请用新烧录工具导出 profile cfg")
                         : QStringLiteral("cfg 没有 [storage.nor]/[storage.nand] 分区表");
        }
        return QString();
    }
    const QMap<QString, QString> storage = sections.value(QStringLiteral("storage"));
    if (storage.contains(QStringLiteral("default"))) {
        const QString kind = storage.value(QStringLiteral("default")).trimmed();
        const QString active = QStringLiteral("storage.%1").arg(kind);
        if (!available.contains(active)) {
            if (error) {
                *error = QStringLiteral("[storage] default=%1 指向不存在的 [%2] 段")
                             .arg(kind, active);
            }
            return QString();
        }
        return active;
    }
    if (available.size() > 1) {
        if (error) {
            *error = QStringLiteral("cfg 同时含 [storage.nor] 和 [storage.nand]，"
                                    "无法确定烧录用表；请设置 [storage] default=");
        }
        return QString();
    }
    return available.first();
}

/** Read a profile [storage.*] table and the [firmware] images that name partitions. */
static bool parseStorageCfg(const QMap<QString, QMap<QString, QString>> &sections,
                            const QString &cfgDir, QList<PartitionEntry> *partitions,
                            QString *error)
{
    const QString section = selectStorageSection(sections, error);
    if (section.isEmpty()) {
        return false;
    }

    const QMap<QString, QString> table = sections.value(section);
    for (int i = 0;; ++i) {
        const QString key = QStringLiteral("Partition%1").arg(i);
        if (!table.contains(key)) {
            break;
        }
        PartitionEntry entry;
        if (!parsePartitionRow(section, key, table.value(key).split(QLatin1Char(',')), 5, i,
                               &entry, error)) {
            return false;
        }
        entry.tableSection = section;
        partitions->append(entry);
    }
    if (partitions->isEmpty()) {
        if (error) {
            *error = QStringLiteral("[%1] 没有 PartitionN 分区表项").arg(section);
        }
        return false;
    }

    // A profile cfg names its images instead of using [policyN]; a relative
    // path belongs to the cfg directory, matching the autodev bundle layout.
    const QMap<QString, QString> firmware = sections.value(QStringLiteral("firmware"));
    for (auto it = firmware.constBegin(); it != firmware.constEnd(); ++it) {
        if (it.key() == QStringLiteral("config")) {
            continue;
        }
        const QString value = it.value().trimmed();
        if (value.isEmpty()) {
            continue;
        }
        for (PartitionEntry &entry : *partitions) {
            if (entry.name != it.key() || !entry.image.isEmpty()) {
                continue;
            }
            entry.imageSource = value;
            entry.image = resolveCfgImage(value, cfgDir);
            break;
        }
    }
    return true;
}

bool parseAutodevCfg(const QString &path, QList<PartitionEntry> *partitions, QString *error)
{
    const QMap<QString, QMap<QString, QString>> sections = readSections(path, error);
    if (sections.isEmpty()) {
        if (error && error->isEmpty()) {
            *error = QStringLiteral("cfg 文件为空或不包含可解析的配置段");
        }
        return false;
    }

    if (!parseStorageCfg(sections, QFileInfo(path).absolutePath(), partitions, error)) {
        return false;
    }
    if (!validateAutodevPartitions(*partitions, error)) {
        return false;
    }
    return true;
}

QString formatCfgNumber(quint64 value)
{
    return QStringLiteral("0x%1").arg(value, 0, 16);
}

bool validateAutodevPartitions(const QList<PartitionEntry> &partitions, QString *error)
{
    // Match secure_image.py: printable ASCII names (1-31 bytes), nonzero sizes, and 4 GiB bounds.
    QSet<QString> seen;
    bool hasUboot = false;
    for (const PartitionEntry &entry : partitions) {
        const QString name = entry.name;
        if (name.isEmpty() || name.size() >= 32) {
            if (error) {
                *error = QStringLiteral("分区名必须是 1..31 个 ASCII 字节：%1").arg(name);
            }
            return false;
        }
        for (const QChar &ch : name) {
            if (ch.unicode() < 0x20 || ch.unicode() > 0x7E) {
                if (error) {
                    *error = QStringLiteral("分区名含有不可打印字符：%1").arg(name);
                }
                return false;
            }
        }
        if (seen.contains(name)) {
            if (error) {
                *error = QStringLiteral("分区名重复：%1").arg(name);
            }
            return false;
        }
        seen.insert(name);
        if (entry.size == 0) {
            if (error) {
                *error = QStringLiteral("分区容量不能为 0：%1").arg(name);
            }
            return false;
        }
        if (entry.offset > 0xFFFFFFFFULL || entry.size > 0xFFFFFFFFULL) {
            if (error) {
                *error = QStringLiteral("分区偏移和容量必须在 uint32 范围内：%1").arg(name);
            }
            return false;
        }
        if (entry.offset > 0x100000000ULL - entry.size) {
            if (error) {
                *error = QStringLiteral("分区超出 4 GiB Flash 空间：%1").arg(name);
            }
            return false;
        }
        if (name == QStringLiteral("uboot")) {
            hasUboot = true;
        }
    }
    // uboot is required by the protected-partition path.
    if (!hasUboot) {
        if (error) {
            *error = QStringLiteral("分区表缺少 uboot 分区");
        }
        return false;
    }
    return true;
}

namespace {

/** In-memory .cfg document that preserves every line and line ending. */
struct CfgDocument {
    QStringList raw;  // Lines include their line endings; the final line may not.
    QString eol;
    struct Section {
        QString name;
        int header;  // Section header line.
        int end;     // Next section header or end of document.
    };
    QList<Section> sections;
    bool exists = false;
};

/** Split text into lines while retaining line endings. */
QStringList splitKeepEol(const QString &text)
{
    QStringList lines;
    int start = 0;
    const int size = text.size();
    while (start < size) {
        const int nl = text.indexOf(QLatin1Char('\n'), start);
        if (nl < 0) {
            lines << text.mid(start);
            break;
        }
        lines << text.mid(start, nl - start + 1);
        start = nl + 1;
    }
    return lines;
}

QString detectEol(const QStringList &raw)
{
    for (const QString &line : raw) {
        if (line.endsWith(QLatin1Char('\n'))) {
            return line.endsWith(QStringLiteral("\r\n")) ? QStringLiteral("\r\n")
                                                        : QStringLiteral("\n");
        }
    }
    return QString::fromLatin1(kDefaultEol);
}

/** Return the section name from a [name] header, or an empty string. */
QString sectionNameOf(const QString &rawLine)
{
    const QString line = rawLine.trimmed();
    if (line.size() >= 2 && line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
        return line.mid(1, line.size() - 2).trimmed();
    }
    return QString();
}

/** Return the key from a key=value line, or an empty string. */
QString keyOf(const QString &rawLine)
{
    const QString line = rawLine.trimmed();
    if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char(';')) ||
        line.startsWith(QLatin1Char('['))) {
        return QString();
    }
    const int eq = line.indexOf(QLatin1Char('='));
    return eq < 0 ? QString() : line.left(eq).trimmed();
}

/** Return the value from a key=value line without quotes or outer whitespace. */
QString valueOf(const QString &rawLine)
{
    const QString line = rawLine.trimmed();
    const int eq = line.indexOf(QLatin1Char('='));
    if (eq < 0) {
        return QString();
    }
    QString value = line.mid(eq + 1).trimmed();
    if (value.size() >= 2 &&
        ((value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) ||
         (value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))))) {
        value = value.mid(1, value.size() - 2);
    }
    return value;
}

QString makeLine(const QString &key, const QString &value, const QString &eol)
{
    return key + QLatin1Char('=') + value + eol;
}

void indexSections(CfgDocument *doc)
{
    for (int i = 0; i < doc->raw.size(); ++i) {
        const QString name = sectionNameOf(doc->raw.at(i));
        if (name.isEmpty()) {
            continue;
        }
        if (!doc->sections.isEmpty()) {
            doc->sections.last().end = i;
        }
        CfgDocument::Section section;
        section.name = name;
        section.header = i;
        section.end = doc->raw.size();
        doc->sections.append(section);
    }
}

int findSection(const CfgDocument &doc, const QString &name)
{
    for (int i = 0; i < doc.sections.size(); ++i) {
        if (doc.sections.at(i).name == name) {
            return i;
        }
    }
    return -1;
}

/** Remove trailing blank lines and return the body end index. */
QStringList takeTrailingBlanks(const CfgDocument &doc, const CfgDocument::Section &section, int *bodyEnd)
{
    QStringList blanks;
    int end = section.end;
    while (end > section.header + 1 && doc.raw.at(end - 1).trimmed().isEmpty()) {
        blanks.prepend(doc.raw.at(end - 1));
        --end;
    }
    *bodyEnd = end;
    return blanks;
}

/** Original partition rows retained for comparison and write-back. */
struct OriginalPartition {
    QString rawValue;   // Value without outer quotes.
    QStringList fields; // Comma-separated, trimmed fields.
};

/** Return the PartitionN index of a cfg line, or -1 when it is another setting. */
int partitionLineIndex(const QString &line)
{
    const QString key = keyOf(line);
    if (!key.startsWith(QStringLiteral("Partition"), Qt::CaseSensitive)) {
        return -1;
    }
    bool ok = false;
    const int number = key.mid(9).toInt(&ok);
    return ok ? number : -1;
}

QMap<int, OriginalPartition> originalPartitions(const CfgDocument &doc,
                                               const QString &sectionName)
{
    QMap<int, OriginalPartition> result;
    const int index = findSection(doc, sectionName);
    if (index < 0) {
        return result;
    }
    const CfgDocument::Section &section = doc.sections.at(index);
    for (int i = section.header + 1; i < section.end; ++i) {
        const int number = partitionLineIndex(doc.raw.at(i));
        if (number < 0) {
            continue;
        }
        OriginalPartition original;
        original.rawValue = valueOf(doc.raw.at(i));
        const QStringList fields = original.rawValue.split(QLatin1Char(','));
        for (const QString &field : fields) {
            original.fields << field.trimmed();
        }
        result.insert(number, original);
    }
    return result;
}

void appendBlankSeparator(QStringList *out, const QString &eol)
{
    if (!out->isEmpty() && !out->last().trimmed().isEmpty()) {
        out->append(eol);
    }
}

/** Return the [storage.*] section that holds the edited table, or -1. */
int storageSectionIndex(const CfgDocument &doc, const QList<PartitionEntry> &partitions)
{
    for (const PartitionEntry &entry : partitions) {
        if (entry.tableSection.isEmpty()) {
            continue;
        }
        const int index = findSection(doc, entry.tableSection);
        if (index >= 0) {
            return index;
        }
    }
    for (const QString &name : {QStringLiteral("storage.nand"), QStringLiteral("storage.nor")}) {
        const int index = findSection(doc, name);
        if (index >= 0) {
            return index;
        }
    }
    return -1;
}

/** Autodev-only fields after name,offset,size; a new row reuses the section ones. */
QStringList storageRowTail(const QMap<int, OriginalPartition> &original)
{
    for (const OriginalPartition &item : original) {
        if (item.fields.size() > 3) {
            return item.fields.mid(3);
        }
    }
    return QStringList({QStringLiteral("0"), QStringLiteral("MTD_MODE"),
                        QStringLiteral("0"), QString()});
}

/** Build the PartitionN rows; the section settings are handled by the caller. */
QStringList buildStorageRows(const QList<PartitionEntry> &partitions,
                             const QMap<int, OriginalPartition> &original,
                             const QString &eol)
{
    const QStringList tail = storageRowTail(original);
    const int fieldCount = 3 + tail.size();
    QStringList body;
    for (int i = 0; i < partitions.size(); ++i) {
        const PartitionEntry &entry = partitions.at(i);
        QStringList fields;
        if (entry.sourceIndex >= 0 && original.contains(entry.sourceIndex)) {
            const OriginalPartition &source = original.value(entry.sourceIndex);
            const bool unchanged =
                source.fields.value(0) == entry.name &&
                source.fields.value(1).toULongLong(nullptr, 0) == entry.offset &&
                source.fields.value(2).toULongLong(nullptr, 0) == entry.size;
            if (unchanged) {
                // Preserve unchanged rows, including the trailing autodev fields.
                body << QStringLiteral("Partition%1=\"%2\"%3")
                            .arg(i)
                            .arg(source.rawValue)
                            .arg(eol);
                continue;
            }
            fields = source.fields;
        }
        while (fields.size() < 3) {
            fields << QString();
        }
        for (int tailIndex = fields.size() - 3; fields.size() < fieldCount; ++tailIndex) {
            fields << tail.value(tailIndex);
        }
        fields[0] = entry.name;
        fields[1] = formatCfgNumber(entry.offset);
        fields[2] = formatCfgNumber(entry.size);
        body << QStringLiteral("Partition%1=\"%2\"%3")
                    .arg(i)
                    .arg(fields.join(QLatin1Char(',')))
                    .arg(eol);
    }
    return body;
}

/** Rewrite the PartitionN rows of a [storage.*] section in place.
 * The section also carries NAND/NOR settings such as frequency and
 * download_params_offset; those lines stay verbatim and keep their order. The
 * renumbered rows replace the original rows at the first row position.
 */
QStringList buildStorageSection(const CfgDocument &doc, const CfgDocument::Section &section,
                                const QList<PartitionEntry> &partitions,
                                const QMap<int, OriginalPartition> &original)
{
    QStringList out;
    out << doc.raw.at(section.header);
    int bodyEnd = section.end;
    const QStringList blanks = takeTrailingBlanks(doc, section, &bodyEnd);
    const QStringList rows = buildStorageRows(partitions, original, doc.eol);
    bool rowsWritten = false;
    for (int i = section.header + 1; i < bodyEnd; ++i) {
        if (partitionLineIndex(doc.raw.at(i)) < 0) {
            out << doc.raw.at(i);
            continue;
        }
        if (!rowsWritten) {
            out += rows;
            rowsWritten = true;
        }
    }
    if (!rowsWritten) {
        out += rows;
    }
    out += blanks;
    return out;
}

/** Sync the [firmware] keys whose name matches a partition with an input image. */
QStringList buildFirmwareSection(const CfgDocument &doc, const CfgDocument::Section &section,
                                 const QList<PartitionEntry> &partitions, const QString &cfgDir)
{
    QStringList out;
    out << doc.raw.at(section.header);
    int bodyEnd = section.end;
    const QStringList blanks = takeTrailingBlanks(doc, section, &bodyEnd);
    for (int i = section.header + 1; i < bodyEnd; ++i) {
        const QString &line = doc.raw.at(i);
        const QString key = keyOf(line);
        if (key.isEmpty() || key == QStringLiteral("config")) {
            out << line;
            continue;
        }
        const PartitionEntry *owner = nullptr;
        for (const PartitionEntry &entry : partitions) {
            if (!entry.image.isEmpty() && entry.name == key) {
                owner = &entry;
                break;
            }
        }
        if (owner == nullptr) {
            // Keys this tool cannot map stay untouched; the JSON keeps the image.
            out << line;
            continue;
        }
        const QString image = imageForCfg(*owner, cfgDir);
        out << (valueOf(line) == image ? line : makeLine(key, image, doc.eol));
    }
    out += blanks;
    return out;
}

}  // namespace

bool writeAutodevCfg(const QString &path, const QList<PartitionEntry> &partitions, QString *error)
{
    if (!validateAutodevPartitions(partitions, error)) {
        return false;
    }
    // Image paths resolve against the cfg that carries them.
    const QString cfgDir = QFileInfo(path).absolutePath();

    CfgDocument doc;
    doc.exists = QFileInfo::exists(path);
    QFile::Permissions permissions;
    if (doc.exists) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            if (error) {
                *error = QStringLiteral("cannot read %1").arg(path);
            }
            return false;
        }
        doc.raw = splitKeepEol(QString::fromUtf8(file.readAll()));
        permissions = file.permissions();
        file.close();
        doc.eol = detectEol(doc.raw);
        indexSections(&doc);
    } else {
        doc.eol = QString::fromLatin1(kDefaultEol);
    }

    QHash<int, int> sectionAtLine;  // Section header line -> section index.
    for (int i = 0; i < doc.sections.size(); ++i) {
        sectionAtLine.insert(doc.sections.at(i).header, i);
    }

    // The table lives in [storage.nor]/[storage.nand] and the input images in
    // [firmware]; a cfg from the retired tool layout is rejected on read.
    const int storageIndex = storageSectionIndex(doc, partitions);
    const QString tableSectionName =
        storageIndex >= 0 ? doc.sections.at(storageIndex).name
                          : QStringLiteral("storage.nand");

    const QMap<int, OriginalPartition> original = originalPartitions(doc, tableSectionName);

    // Section index -> replacement lines.
    QHash<int, QStringList> replacements;
    if (storageIndex >= 0) {
        replacements.insert(storageIndex, buildStorageSection(doc, doc.sections.at(storageIndex),
                                                             partitions, original));
    }
    const int firmwareIndex = findSection(doc, QStringLiteral("firmware"));
    if (firmwareIndex >= 0) {
        replacements.insert(firmwareIndex,
                            buildFirmwareSection(doc, doc.sections.at(firmwareIndex),
                                                 partitions, cfgDir));
    }

    QStringList out;
    if (!doc.exists) {
        out << QStringLiteral("# Generated by the secure-image GUI; contains partition layout and input images.%1").arg(doc.eol);
        out << QStringLiteral("# Used with secure_image --cfg; complete [ddr], [sfc], and other settings before flashing.%1").arg(doc.eol);
        out << doc.eol;
    }

    for (int cursor = 0; cursor < doc.raw.size();) {
        const int sectionIndex = sectionAtLine.value(cursor, -1);
        if (sectionIndex < 0) {
            out << doc.raw.at(cursor);
            ++cursor;
            continue;
        }
        const CfgDocument::Section &section = doc.sections.at(sectionIndex);
        if (replacements.contains(sectionIndex)) {
            out += replacements.value(sectionIndex);
        } else {
            for (int i = section.header; i < section.end; ++i) {
                out << doc.raw.at(i);
            }
        }
        cursor = section.end;
    }

    // A new file or a cfg without these sections gets the profile skeleton the
    // current autodev expects; the remaining settings are completed there.
    if (storageIndex < 0) {
        const QString kind = tableSectionName.mid(QStringLiteral("storage.").size());
        appendBlankSeparator(&out, doc.eol);
        out << QStringLiteral("[storage]%1").arg(doc.eol);
        out << makeLine(QStringLiteral("default"), kind, doc.eol);
        appendBlankSeparator(&out, doc.eol);
        out << QStringLiteral("[%1]%2").arg(tableSectionName, doc.eol);
        out += buildStorageRows(partitions, original, doc.eol);
    }
    if (firmwareIndex < 0) {
        appendBlankSeparator(&out, doc.eol);
        out << QStringLiteral("[firmware]%1").arg(doc.eol);
        for (const PartitionEntry &entry : partitions) {
            if (entry.name == QStringLiteral("uboot") && !entry.image.isEmpty()) {
                out << makeLine(entry.name, imageForCfg(entry, cfgDir), doc.eol);
            }
        }
    }

    if (doc.exists) {
        const QString backup = path + QStringLiteral(".bak");
        QFile::remove(backup);
        if (!QFile::copy(path, backup)) {
            if (error) {
                *error = QStringLiteral("无法写出备份 %1").arg(backup);
            }
            return false;
        }
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("无法写入 %1").arg(path);
        }
        return false;
    }
    if (file.write(out.join(QString()).toUtf8()) < 0 || !file.commit()) {
        if (error) {
            *error = QStringLiteral("写入 %1 失败").arg(path);
        }
        return false;
    }
    if (doc.exists) {
        // QSaveFile replaces the file; restore its original permissions.
        QFile::setPermissions(path, permissions);
    }
    return true;
}
