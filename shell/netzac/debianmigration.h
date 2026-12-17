#pragma once

#include "netzac_version.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>

#if defined(Q_OS_LINUX)

namespace netzac::migration_detail {

inline bool shouldSkipEntryName(const QString &name)
{
    if (name == QLatin1String(".") || name == QLatin1String(".."))
        return true;
    if (name == QLatin1String("SingletonLock")
        || name == QLatin1String("SingletonCookie")
        || name == QLatin1String("SingletonSocket")
        || name == QLatin1String("LOCK")
        || name == QLatin1String("DevToolsActivePort")
        || name.endsWith(QLatin1String(".lock"), Qt::CaseInsensitive)) {
        return true;
    }
    return false;
}

inline bool copyFileIfMissing(const QString &srcPath, const QString &dstPath)
{
    const QFileInfo srcInfo(srcPath);
    if (!srcInfo.exists() || srcInfo.isSymLink() || !srcInfo.isFile())
        return false;
    if (QFileInfo::exists(dstPath))
        return false;
    QDir().mkpath(QFileInfo(dstPath).absolutePath());
    return QFile::copy(srcPath, dstPath);
}

inline bool copyDirectoryTreeIfMissing(const QString &srcDirPath, const QString &dstDirPath)
{
    const QDir srcDir(srcDirPath);
    if (!srcDir.exists())
        return false;

    bool copiedAny = false;
    QDir().mkpath(dstDirPath);

    const QFileInfoList entries = srcDir.entryInfoList(
        QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden);
    for (const QFileInfo &entry : entries) {
        const QString name = entry.fileName();
        if (shouldSkipEntryName(name) || entry.isSymLink())
            continue;
        const QString dstEntryPath = dstDirPath + QLatin1Char('/') + name;
        if (entry.isDir()) {
            if (copyDirectoryTreeIfMissing(entry.absoluteFilePath(), dstEntryPath))
                copiedAny = true;
        } else if (entry.isFile()) {
            if (copyFileIfMissing(entry.absoluteFilePath(), dstEntryPath))
                copiedAny = true;
        }
    }
    return copiedAny;
}

inline bool directoryHasRegularEntries(const QString &dirPath)
{
    const QDir dir(dirPath);
    if (!dir.exists())
        return false;
    const QFileInfoList entries = dir.entryInfoList(
        QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden);
    for (const QFileInfo &entry : entries) {
        if (!shouldSkipEntryName(entry.fileName()) && !entry.isSymLink())
            return true;
    }
    return false;
}

inline bool resolveMigrationPaths(
    bool runningInsideFlatpak,
    QString &srcConfigDir,
    QString &srcDataDir,
    QString &srcAdblockDir,
    QString &dstConfigDir,
    QString &dstDataDir,
    QString &dstAdblockDir)
{
    const QString home = QDir::homePath();
    if (home.isEmpty())
        return false;

    if (runningInsideFlatpak) {
        srcConfigDir = home + QStringLiteral("/.config/zacos9");
        srcDataDir = home + QStringLiteral("/.local/share/zacos9/netzac");
        srcAdblockDir = home + QStringLiteral("/.cache/zacos9/netzac/adblock");
    } else {
        QString cfgRoot = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        if (cfgRoot.isEmpty())
            cfgRoot = home + QStringLiteral("/.config");
        QString dataRoot = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (dataRoot.isEmpty())
            dataRoot = home + QStringLiteral("/.local/share");
        QString cacheRoot = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        if (cacheRoot.isEmpty())
            cacheRoot = home + QStringLiteral("/.cache");

        srcConfigDir = cfgRoot + QStringLiteral("/zacos9");
        srcDataDir = dataRoot + QStringLiteral("/zacos9/netzac");
        srcAdblockDir = cacheRoot + QStringLiteral("/zacos9/netzac/adblock");
    }

    const QString flatpakVarRoot =
        home + QStringLiteral("/.var/app/") + QStringLiteral(NETZAC_FLATPAK_APP_ID);

    if (runningInsideFlatpak) {
        QString cfgRoot = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        if (cfgRoot.isEmpty())
            cfgRoot = flatpakVarRoot + QStringLiteral("/config");
        QString dataRoot = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (dataRoot.isEmpty())
            dataRoot = flatpakVarRoot + QStringLiteral("/data");
        QString cacheRoot = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        if (cacheRoot.isEmpty())
            cacheRoot = flatpakVarRoot + QStringLiteral("/cache");

        dstConfigDir = cfgRoot + QStringLiteral("/zacos9");
        dstDataDir = dataRoot + QStringLiteral("/zacos9/netzac");
        dstAdblockDir = cacheRoot + QStringLiteral("/zacos9/netzac/adblock");
    } else {
        dstConfigDir = flatpakVarRoot + QStringLiteral("/config/zacos9");
        dstDataDir = flatpakVarRoot + QStringLiteral("/data/zacos9/netzac");
        dstAdblockDir = flatpakVarRoot + QStringLiteral("/cache/zacos9/netzac/adblock");
    }

    return QDir::cleanPath(srcConfigDir) != QDir::cleanPath(dstConfigDir);
}

inline bool hasNetzacConfigEntries(const QString &configDir)
{
    const QDir dir(configDir);
    if (!dir.exists())
        return false;
    const QFileInfoList entries = dir.entryInfoList(
        QDir::NoDotAndDotDot | QDir::Files | QDir::Dirs | QDir::Hidden);
    for (const QFileInfo &entry : entries) {
        const QString name = entry.fileName();
        if (shouldSkipEntryName(name) || entry.isSymLink())
            continue;
        if (name.startsWith(QLatin1String("netzac"), Qt::CaseSensitive))
            return true;
    }
    return false;
}

inline bool hasExistingFlatpakData(const QString &dstConfigDir, const QString &dstDataDir)
{
    return hasNetzacConfigEntries(dstConfigDir) || directoryHasRegularEntries(dstDataDir);
}

inline bool hasLegacyDebianData(
    const QString &srcConfigDir,
    const QString &srcDataDir,
    const QString &srcAdblockDir)
{
    return hasNetzacConfigEntries(srcConfigDir)
        || directoryHasRegularEntries(srcDataDir)
        || directoryHasRegularEntries(srcAdblockDir);
}

inline void writeMigrationMarker(
    const QString &dstConfigDir,
    const QString &markerPath,
    const QString &status,
    const QString &srcConfigDir)
{
    QDir().mkpath(dstConfigDir);
    QFile marker(markerPath);
    if (marker.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        const QString content = QStringLiteral("migrated_at=%1\nstatus=%2\nsource_config=%3\n")
            .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODate), status, srcConfigDir);
        marker.write(content.toUtf8());
    }
}

}  // namespace netzac::migration_detail

inline bool shouldMigrateDebianUserDataToFlatpak(bool runningInsideFlatpak)
{
    QString srcConfigDir;
    QString srcDataDir;
    QString srcAdblockDir;
    QString dstConfigDir;
    QString dstDataDir;
    QString dstAdblockDir;

    if (!netzac::migration_detail::resolveMigrationPaths(
            runningInsideFlatpak,
            srcConfigDir,
            srcDataDir,
            srcAdblockDir,
            dstConfigDir,
            dstDataDir,
            dstAdblockDir)) {
        return false;
    }

    const QString markerPath = dstConfigDir + QStringLiteral("/.migrated-from-debian");
    if (QFileInfo::exists(markerPath))
        return false;

    if (netzac::migration_detail::hasExistingFlatpakData(dstConfigDir, dstDataDir))
        return false;

    return netzac::migration_detail::hasLegacyDebianData(srcConfigDir, srcDataDir, srcAdblockDir);
}

inline bool migrateDebianUserDataToFlatpak(bool runningInsideFlatpak)
{
    QString srcConfigDir;
    QString srcDataDir;
    QString srcAdblockDir;
    QString dstConfigDir;
    QString dstDataDir;
    QString dstAdblockDir;

    if (!netzac::migration_detail::resolveMigrationPaths(
            runningInsideFlatpak,
            srcConfigDir,
            srcDataDir,
            srcAdblockDir,
            dstConfigDir,
            dstDataDir,
            dstAdblockDir)) {
        return false;
    }

    const QString markerPath = dstConfigDir + QStringLiteral("/.migrated-from-debian");
    if (QFileInfo::exists(markerPath))
        return false;

    if (netzac::migration_detail::hasExistingFlatpakData(dstConfigDir, dstDataDir)) {
        netzac::migration_detail::writeMigrationMarker(
            dstConfigDir,
            markerPath,
            QStringLiteral("skipped_existing_flatpak_data"),
            srcConfigDir);
        return false;
    }

    if (!netzac::migration_detail::hasLegacyDebianData(srcConfigDir, srcDataDir, srcAdblockDir)) {
        netzac::migration_detail::writeMigrationMarker(
            dstConfigDir,
            markerPath,
            QStringLiteral("no_legacy_data"),
            srcConfigDir);
        return false;
    }

    QDir().mkpath(dstConfigDir);

    const QDir srcCfg(srcConfigDir);
    if (srcCfg.exists()) {
        const QFileInfoList cfgEntries = srcCfg.entryInfoList(
            QDir::NoDotAndDotDot | QDir::Files | QDir::Dirs | QDir::Hidden);
        for (const QFileInfo &entry : cfgEntries) {
            const QString name = entry.fileName();
            if (netzac::migration_detail::shouldSkipEntryName(name) || entry.isSymLink())
                continue;
            if (!name.startsWith(QLatin1String("netzac"), Qt::CaseSensitive))
                continue;
            const QString dstEntryPath = dstConfigDir + QLatin1Char('/') + name;
            if (entry.isDir()) {
                netzac::migration_detail::copyDirectoryTreeIfMissing(
                    entry.absoluteFilePath(), dstEntryPath);
            } else if (entry.isFile()) {
                netzac::migration_detail::copyFileIfMissing(
                    entry.absoluteFilePath(), dstEntryPath);
            }
        }
    }

    if (netzac::migration_detail::directoryHasRegularEntries(srcDataDir)) {
        netzac::migration_detail::copyDirectoryTreeIfMissing(srcDataDir, dstDataDir);
    }
    if (netzac::migration_detail::directoryHasRegularEntries(srcAdblockDir)) {
        netzac::migration_detail::copyDirectoryTreeIfMissing(srcAdblockDir, dstAdblockDir);
    }

    netzac::migration_detail::writeMigrationMarker(
        dstConfigDir,
        markerPath,
        QStringLiteral("migrated"),
        srcConfigDir);
    return true;
}

#else

inline bool shouldMigrateDebianUserDataToFlatpak(bool)
{
    return false;
}

inline bool migrateDebianUserDataToFlatpak(bool)
{
    return false;
}

#endif
