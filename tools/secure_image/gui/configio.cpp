#include "configio.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QtMath>

// Fields older JSON files may carry and secure_image.py ignores: the eFuse material is
// derived from crypto.aes_key, and the SPL head scramble byte is always written as zero,
// so efuse_key and aes_key_scram_en have no effect. The editor reports them on load and
// drops them on save.
static const char *const LEGACY_KEYS[] = {"firmware_offset", "project_type", "efuse_key",
                                          "aes_key_scram_en"};

// Keep the JSON schema version aligned with secure_image.py.
static const int CONFIG_SCHEMA_VERSION = 1;

// Top-level and crypto fields this editor owns; everything else is carried over on save.
static const char *const OWN_ROOT_KEYS[] = {"schema_version", "cfg_path", "partitions",
                                            "protect", "partition_images"};
static const char *const OWN_CRYPTO_KEYS[] = {"private_key_path", "aes_mode",
                                              "aes_key_cfg_mode", "spl_body_encrypt",
                                              "aes_key", "aes_iv"};
// Key storage modes secure_image.py accepts.
static const int MAX_AES_KEY_CFG_MODE = 7;

static QJsonObject remainingKeys(const QJsonObject &source, const char *const *owned,
                                 int ownedCount)
{
    QJsonObject extra = source;
    for (int index = 0; index < ownedCount; ++index) {
        extra.remove(QLatin1String(owned[index]));
    }
    for (const char *key : LEGACY_KEYS) {
        extra.remove(QLatin1String(key));
    }
    return extra;
}

// Switch fields appear as 0/1 in existing files and as booleans in new ones.
static bool readFlag(const QJsonObject &object, const QString &key, bool fallback, bool *value,
                     QString *error)
{
    const QJsonValue raw = object.value(key);
    if (raw.isUndefined()) {
        *value = fallback;
        return true;
    }
    if (raw.isBool()) {
        *value = raw.toBool();
        return true;
    }
    if (raw.isDouble() && (raw.toDouble() == 0 || raw.toDouble() == 1)) {
        *value = raw.toDouble() == 1;
        return true;
    }
    if (error) {
        *error = QStringLiteral("crypto.%1 must be 0/1 or true/false").arg(key);
    }
    return false;
}

static bool jsonUnsigned(const QJsonValue &value, quint64 *result)
{
    if (value.isString()) {
        bool ok = false;
        const quint64 parsed = value.toString().trimmed().toULongLong(&ok, 0);
        if (ok) {
            *result = parsed;
        }
        return ok;
    }
    if (!value.isDouble()) {
        return false;
    }
    const double number = value.toDouble();
    if (number < 0 || number > 0xFFFFFFFFULL || number != qFloor(number)) {
        return false;
    }
    *result = static_cast<quint64>(number);
    return true;
}

bool loadConfig(const QString &path, SecureImageConfig *cfg, QString *error,
                QStringList *legacyFields)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("cannot open %1").arg(path);
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();
    if (doc.isNull() || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("invalid JSON: %1").arg(parseError.errorString());
        }
        return false;
    }

    const QJsonObject obj = doc.object();
    const QJsonObject crypto = obj.value(QStringLiteral("crypto")).toObject();

    const QJsonValue schemaVersion = obj.value(QStringLiteral("schema_version"));
    if (!schemaVersion.isDouble() || schemaVersion.toDouble() != CONFIG_SCHEMA_VERSION) {
        if (error) {
            *error = QStringLiteral("schema_version must be the number %1")
                         .arg(CONFIG_SCHEMA_VERSION);
        }
        return false;
    }
    cfg->schema_version = CONFIG_SCHEMA_VERSION;
    cfg->cfg_path = obj.value(QStringLiteral("cfg_path")).toString();

    cfg->partitions.clear();
    const QJsonValue partitionsValue = obj.value(QStringLiteral("partitions"));
    if (!partitionsValue.isUndefined()) {
        if (!partitionsValue.isArray()) {
            if (error) {
                *error = QStringLiteral("partitions must be a JSON array");
            }
            return false;
        }
        const QJsonArray partitions = partitionsValue.toArray();
        for (int index = 0; index < partitions.size(); ++index) {
            const QJsonObject object = partitions.at(index).toObject();
            if (object.isEmpty() && !partitions.at(index).isObject()) {
                if (error) {
                    *error = QStringLiteral("partitions[%1] must be an object").arg(index);
                }
                return false;
            }
            PartitionEntry entry;
            entry.name = object.value(QStringLiteral("name")).toString().trimmed();
            if (!jsonUnsigned(object.value(QStringLiteral("offset")), &entry.offset) ||
                !jsonUnsigned(object.value(QStringLiteral("size")), &entry.size) ||
                entry.name.isEmpty()) {
                if (error) {
                    *error = QStringLiteral("partitions[%1] requires name, offset and size")
                                 .arg(index);
                }
                return false;
            }
            const QJsonValue image = object.value(QStringLiteral("image"));
            if (!image.isUndefined() && !image.isString()) {
                if (error) {
                    *error = QStringLiteral("partitions[%1].image must be a string").arg(index);
                }
                return false;
            }
            entry.image = image.toString();
            cfg->partitions.append(entry);
        }
        if (!cfg->partitions.isEmpty() && !validateAutodevPartitions(cfg->partitions, error)) {
            return false;
        }
    }

    const QJsonValue partitionImagesValue = obj.value(QStringLiteral("partition_images"));
    if (!partitionImagesValue.isUndefined() && !partitionImagesValue.isObject()) {
        if (error) {
            *error = QStringLiteral("partition_images must be a JSON object");
        }
        return false;
    }
    cfg->partition_images.clear();
    const QJsonObject partitionImages = partitionImagesValue.toObject();
    for (auto it = partitionImages.constBegin(); it != partitionImages.constEnd(); ++it) {
        if (!it.value().isString() || it.value().toString().isEmpty()) {
            if (error) {
                *error = QStringLiteral("partition_images values must be non-empty paths");
            }
            return false;
        }
        cfg->partition_images.insert(it.key(), it.value().toString());
    }

    cfg->private_key_path = crypto.value(QStringLiteral("private_key_path")).toString();
    cfg->aes_mode = crypto.value(QStringLiteral("aes_mode")).toInt(1);
    cfg->aes_key_cfg_mode = crypto.value(QStringLiteral("aes_key_cfg_mode")).toInt(0);
    if (cfg->aes_key_cfg_mode < 0 || cfg->aes_key_cfg_mode > MAX_AES_KEY_CFG_MODE) {
        if (error) {
            *error = QStringLiteral("crypto.aes_key_cfg_mode must be 0..%1")
                         .arg(MAX_AES_KEY_CFG_MODE);
        }
        return false;
    }
    // Off by default: a board whose SC_EN fuse is still clear boots only the
    // untouched SPL, so the SPL is left alone unless the JSON turns it on.
    if (!readFlag(crypto, QStringLiteral("spl_body_encrypt"), false, &cfg->spl_body_encrypt,
                  error)) {
        return false;
    }
    cfg->aes_key = crypto.value(QStringLiteral("aes_key")).toString();
    cfg->aes_iv = crypto.value(QStringLiteral("aes_iv")).toString();

    cfg->extra_root = remainingKeys(obj, OWN_ROOT_KEYS,
                                   static_cast<int>(sizeof(OWN_ROOT_KEYS) /
                                                    sizeof(OWN_ROOT_KEYS[0])));
    cfg->extra_crypto = remainingKeys(crypto, OWN_CRYPTO_KEYS,
                                      static_cast<int>(sizeof(OWN_CRYPTO_KEYS) /
                                                       sizeof(OWN_CRYPTO_KEYS[0])));

    cfg->protect.clear();
    const QJsonValue protectValue = obj.value(QStringLiteral("protect"));
    if (!protectValue.isUndefined() && !protectValue.isArray()) {
        if (error) {
            *error = QStringLiteral("protect must be a JSON array");
        }
        return false;
    }
    const QJsonArray protect = protectValue.toArray();
    for (int index = 0; index < protect.size(); ++index) {
        const QJsonValue value = protect.at(index);
        if (!value.isString() || value.toString().isEmpty()) {
            if (error) {
                *error = QStringLiteral("protect[%1] must be a non-empty string").arg(index);
            }
            return false;
        }
        cfg->protect.append(value.toString());
    }

    if (legacyFields) {
        legacyFields->clear();
        for (const char *key : LEGACY_KEYS) {
            if (obj.contains(QLatin1String(key))) {
                legacyFields->append(QLatin1String(key));
            }
            // The same keys also appear under crypto in older files; report
            // them with their full path so a dropped field is never silent.
            if (crypto.contains(QLatin1String(key))) {
                legacyFields->append(QStringLiteral("crypto.%1").arg(QLatin1String(key)));
            }
        }
    }
    return true;
}

bool saveConfig(const QString &path, const SecureImageConfig &cfg, QString *error)
{
    // Start from the fields this editor does not own so they survive a save.
    QJsonObject obj = cfg.extra_root;
    obj[QStringLiteral("schema_version")] = cfg.schema_version;
    if (!cfg.cfg_path.isEmpty()) {
        obj[QStringLiteral("cfg_path")] = cfg.cfg_path;
    } else {
        obj.remove(QStringLiteral("cfg_path"));
    }

    QJsonArray partitions;
    for (const PartitionEntry &entry : cfg.partitions) {
        QJsonObject partition;
        partition[QStringLiteral("name")] = entry.name;
        partition[QStringLiteral("offset")] = formatCfgNumber(entry.offset);
        partition[QStringLiteral("size")] = formatCfgNumber(entry.size);
        if (!entry.image.isEmpty()) {
            partition[QStringLiteral("image")] = entry.image;
        }
        partitions.append(partition);
    }
    obj[QStringLiteral("partitions")] = partitions;

    QJsonArray protect;
    for (const QString &name : cfg.protect) {
        protect.append(name);
    }
    obj[QStringLiteral("protect")] = protect;

    // Keep the old mapping only when migrating a JSON file that has no partition records.
    if (cfg.partitions.isEmpty() && !cfg.partition_images.isEmpty()) {
        QJsonObject partitionImages;
        for (auto it = cfg.partition_images.constBegin();
             it != cfg.partition_images.constEnd(); ++it) {
            partitionImages[it.key()] = it.value();
        }
        obj[QStringLiteral("partition_images")] = partitionImages;
    }

    QJsonObject crypto = cfg.extra_crypto;
    if (!cfg.private_key_path.isEmpty()) {
        crypto[QStringLiteral("private_key_path")] = cfg.private_key_path;
    } else {
        crypto.remove(QStringLiteral("private_key_path"));
    }
    crypto[QStringLiteral("aes_mode")] = cfg.aes_mode;
    crypto[QStringLiteral("aes_key_cfg_mode")] = cfg.aes_key_cfg_mode;
    crypto[QStringLiteral("spl_body_encrypt")] = cfg.spl_body_encrypt;
    if (!cfg.aes_key.isEmpty()) {
        crypto[QStringLiteral("aes_key")] = cfg.aes_key;
    } else {
        crypto.remove(QStringLiteral("aes_key"));
    }
    if (!cfg.aes_iv.isEmpty()) {
        crypto[QStringLiteral("aes_iv")] = cfg.aes_iv;
    } else {
        crypto.remove(QStringLiteral("aes_iv"));
    }
    crypto.remove(QStringLiteral("efuse_key"));
    obj[QStringLiteral("crypto")] = crypto;

    // Write through QSaveFile so the JSON is replaced atomically.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("cannot write %1").arg(path);
        }
        return false;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) {
            *error = QStringLiteral("cannot commit %1").arg(path);
        }
        return false;
    }
    // Restrict the JSON to owner read/write permissions.
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    return true;
}
