#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <memory>

/**
 * Strategy interface for OS-specific environment details:
 *  - External tool naming, download asset names, and extra search directories
 *  - Browser profile root directories for history/bookmark scanning
 *  - Scene-graph OpenGL requirement for libmpv QQuickFramebufferObject
 *
 * Concrete subclasses are selected at build time via CMake.
 */
class PlatformEnvironmentBackend {
public:
    virtual ~PlatformEnvironmentBackend() = default;

    virtual QString name() const = 0;

    virtual QString executableSuffix() const {
        return QString();
    }
    virtual QString ytdlpFileName() const {
        return QStringLiteral("yt-dlp") + executableSuffix();
    }
    virtual QString ytdlpDownloadAssetName() const {
        return ytdlpFileName();
    }
    virtual QStringList extraToolSearchDirs() const = 0;

    virtual QStringList firefoxProfileRoots() const = 0;
    virtual QStringList chromiumProfileRoots() const = 0;

    // On Windows (Direct3D 11 default) and macOS (Metal default), Qt Quick
    // must use OpenGL so libmpv's QQuickFramebufferObject renders properly.
    virtual bool requiresOpenGlSceneGraph() const {
        return false;
    }

    QStringList executableCandidates(const QString& toolBaseName,
                                     const QString& appDataDir,
                                     const QString& appDir) const {
        const QString fileName = (toolBaseName == QLatin1String("yt-dlp"))
            ? ytdlpFileName()
            : (toolBaseName + executableSuffix());
        QStringList out;
        if (!appDataDir.isEmpty()) {
            out.append(QDir(appDataDir).filePath(fileName));
        }
        if (!appDir.isEmpty()) {
            out.append(QDir(appDir).filePath(fileName));
        }
        for (const QString& dir : extraToolSearchDirs()) {
            if (!dir.isEmpty()) {
                out.append(QDir(dir).filePath(fileName));
            }
        }
        const QString fromPath = QStandardPaths::findExecutable(toolBaseName);
        if (!fromPath.isEmpty()) {
            out.append(fromPath);
        }
        return out;
    }

    QString resolveExecutable(const QString& toolBaseName,
                              const QString& appDataDir,
                              const QString& appDir) const {
        for (const QString& path :
             executableCandidates(toolBaseName, appDataDir, appDir)) {
            if (!path.isEmpty() && QFile::exists(path)
                && QFileInfo(path).isExecutable()) {
                return path;
            }
        }
        return {};
    }
};

std::unique_ptr<PlatformEnvironmentBackend> createPlatformEnvironmentBackend();
