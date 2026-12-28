#include "platformenvironmentbackend.h"

namespace {

class WindowsEnvironmentBackend final : public PlatformEnvironmentBackend {
public:
    QString name() const override {
        return QStringLiteral("Windows");
    }

    QString executableSuffix() const override {
        return QStringLiteral(".exe");
    }

    QStringList extraToolSearchDirs() const override {
        const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
        QStringList dirs;
        if (!localAppData.isEmpty()) {
            dirs.append(localAppData
                        + QStringLiteral("\\Microsoft\\WinGet\\Links"));
        }
        return dirs;
    }

    QStringList firefoxProfileRoots() const override {
        const QString appData = qEnvironmentVariable("APPDATA");
        if (appData.isEmpty()) {
            return {};
        }
        return {
            appData + QStringLiteral("\\Mozilla\\Firefox\\Profiles"),
        };
    }

    QStringList chromiumProfileRoots() const override {
        const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
        if (localAppData.isEmpty()) {
            return {};
        }
        return {
            localAppData + QStringLiteral("\\Google\\Chrome\\User Data"),
            localAppData + QStringLiteral("\\Chromium\\User Data"),
            localAppData
                + QStringLiteral("\\BraveSoftware\\Brave-Browser\\User Data"),
            localAppData + QStringLiteral("\\Microsoft\\Edge\\User Data"),
        };
    }

    bool requiresOpenGlSceneGraph() const override {
        return true;
    }
};

} // namespace

std::unique_ptr<PlatformEnvironmentBackend> createPlatformEnvironmentBackend() {
    return std::make_unique<WindowsEnvironmentBackend>();
}
