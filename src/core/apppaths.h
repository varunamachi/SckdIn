#pragma once

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QString>

namespace SckdPaths {

constexpr const char* kFlatpakSystemFontFamily = "Noto Sans";

inline bool isRunningInFlatpak() {
    return qEnvironmentVariableIsSet("FLATPAK_ID")
        || QFile::exists(QStringLiteral("/.flatpak-info"));
}

/**
 * Returns the path to device.json.
 * Inside Flatpak, reads/writes $HOME/.config/SckdIn/device.json so Flatpak
 * shares the same config/database pointer as native builds.
 */
inline QString deviceConfigPath(bool inFlatpak = isRunningInFlatpak(),
                                const QString& homeDirOverride = QString(),
                                bool createDir = true) {
    QString dir;
    if (inFlatpak) {
        const QString home = homeDirOverride.isEmpty() ? QDir::homePath()
                                                       : homeDirOverride;
        dir = QDir(home).filePath(QStringLiteral(".config/SckdIn"));
    } else {
        const QString cfgBase = QStandardPaths::writableLocation(
            QStandardPaths::GenericConfigLocation);
        dir = QDir(cfgBase).filePath(QStringLiteral("SckdIn"));
    }
    if (createDir) {
        QDir().mkpath(dir);
    }
    return QDir(dir).filePath(QStringLiteral("device.json"));
}

} // namespace SckdPaths
