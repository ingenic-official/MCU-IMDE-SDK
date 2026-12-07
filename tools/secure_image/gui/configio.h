#ifndef SECURE_IMAGE_GUI_CONFIGIO_H
#define SECURE_IMAGE_GUI_CONFIGIO_H

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QMap>

#include "autodevcfg.h"

/** In-memory representation of secure_image.json. The partition list is complete enough
 * for JSON-only builds; cfg_path remains an optional autodev synchronization target. */
struct SecureImageConfig {
    int schema_version = 1;
    QString cfg_path;
    QList<PartitionEntry> partitions;
    QStringList protect;
    QMap<QString, QString> partition_images;
    QString private_key_path;
    int aes_mode = 1;
    int aes_key_cfg_mode = 0;
    bool spl_body_encrypt = false;
    QString aes_key;
    QString aes_iv;
    /** Fields this editor does not expose, kept verbatim so saving the file cannot
     * drop settings written by other tools or by hand. */
    QJsonObject extra_root;
    QJsonObject extra_crypto;
};

/** Load secure_image.json.
 * @param path JSON file path.
 * @param cfg Output configuration.
 * @param error Optional error message.
 * @param legacyFields Optional list of compatibility fields ignored by the loader.
 * @return true on success.
 */
bool loadConfig(const QString &path, SecureImageConfig *cfg, QString *error,
                QStringList *legacyFields = nullptr);

/** Save secure_image.json with owner-only read/write permissions.
 * @param path Output file path.
 * @param cfg Configuration to save.
 * @param error Optional error message.
 * @return true on success.
 */
bool saveConfig(const QString &path, const SecureImageConfig &cfg, QString *error);

#endif
