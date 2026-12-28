#include "platformenvironmentbackend.h"

namespace {

class MacEnvironmentBackend final : public PlatformEnvironmentBackend {
public:
    QString name() const override {
        return QStringLiteral("macOS");
    }

    QString ytdlpDownloadAssetName() const override {
        return QStringLiteral("yt-dlp_macos");
    }

    QStringList extraToolSearchDirs() const override {
        return {
            QStringLiteral("/opt/homebrew/bin"),
            QStringLiteral("/usr/local/bin"),
        };
    }

    QStringList firefoxProfileRoots() const override {
        const QString home = QDir::homePath();
        return {
            home
                + QStringLiteral("/Library/Application Support/Firefox/"
                                 "Profiles"),
        };
    }

    QStringList chromiumProfileRoots() const override {
        const QString home = QDir::homePath();
        return {
            home + QStringLiteral("/Library/Application Support/Google/Chrome"),
            home + QStringLiteral("/Library/Application Support/Chromium"),
            home
                + QStringLiteral("/Library/Application Support/BraveSoftware/"
                                 "Brave-Browser"),
            home
                + QStringLiteral("/Library/Application Support/Microsoft Edge"),
        };
    }

    bool requiresOpenGlSceneGraph() const override {
        return true;
    }
};

} // namespace

std::unique_ptr<PlatformEnvironmentBackend> createPlatformEnvironmentBackend() {
    return std::make_unique<MacEnvironmentBackend>();
}
