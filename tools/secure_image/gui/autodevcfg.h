#ifndef SECURE_IMAGE_GUI_AUTODEVCFG_H
#define SECURE_IMAGE_GUI_AUTODEVCFG_H

#include <QList>
#include <QString>

/** Physical partition entry from an autodev .cfg file.
 * Source fields preserve write-back locations and are not displayed.
 */
struct PartitionEntry {
    QString name;
    quint64 offset = 0;
    quint64 size = 0;
    /** Input image path from the [firmware] key of the same name; empty means unset. */
    QString image;
    /** Original cfg text of image; a relative path stays relative in write-back. */
    QString imageSource;
    /** Original PartitionN index inside its table section; -1 for new entries. */
    int sourceIndex = -1;
    /** Source table section, [storage.nand] or [storage.nor]; empty for new entries. */
    QString tableSection;
};

/** Read the physical partition table and input image paths from an autodev .cfg.
 * The table comes from [storage.nor] or [storage.nand] and the input images from
 * [firmware]; a cfg from the retired [spiPartition]/[policyN] tool is rejected.
 * @param path .cfg file path.
 * @param partitions Output entries, valid on success.
 * @param error Optional error message.
 * @return true on success.
 */
bool parseAutodevCfg(const QString &path, QList<PartitionEntry> *partitions, QString *error);

/** Write partition data back to an autodev .cfg while preserving unrelated content.
 * The [storage.*] PartitionN rows and the matching [firmware] image paths are
 * rewritten. Existing files are backed up as `<name>.bak`; a missing file is
 * created with the [firmware] and [storage] skeleton the current tool expects.
 * @param path .cfg file path.
 * @param partitions Entries in Partition<N> order.
 * @param error Optional error message.
 * @return true on success.
 */
bool writeAutodevCfg(const QString &path, const QList<PartitionEntry> &partitions, QString *error);

/** Validate partition names, sizes, address bounds, and the required uboot entry.
 * @param partitions Entries to validate.
 * @param error Optional first error message.
 * @return true when all entries are valid.
 */
bool validateAutodevPartitions(const QList<PartitionEntry> &partitions, QString *error);

/** Format a value as lower-case `0x` hexadecimal for .cfg files. */
QString formatCfgNumber(quint64 value);

#endif
