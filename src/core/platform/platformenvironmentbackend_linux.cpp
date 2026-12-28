#include "platformenvironmentbackend.h"

namespace {

class LinuxEnvironmentBackend final : public PlatformEnvironmentBackend {
public:
    QString name() const override {
        return QStringLiteral("Linux");
    }

    QStringList extraToolSearchDirs() const override {
        const QString home = QDir::homePath();
        return {
            QStringLiteral("/app/bin"),
            home + QStringLiteral("/.local/bin"),
        };
    }

    QStringList firefoxProfileRoots() const override {
        const QString home = QDir::homePath();
        return {
            home + QStringLiteral("/.mozilla/firefox"),
            home + QStringLiteral("/snap/firefox/common/.mozilla/firefox"),
            home
                + QStringLiteral("/.var/app/org.mozilla.firefox/.mozilla/"
                                 "firefox"),
        };
    }

    QStringList chromiumProfileRoots() const override {
        const QString home = QDir::homePath();
        return {
            home + QStringLiteral("/.config/google-chrome"),
            home + QStringLiteral("/.config/chromium"),
            home + QStringLiteral("/.config/BraveSoftware/Brave-Browser"),
            home + QStringLiteral("/.config/microsoft-edge"),
            home
                + QStringLiteral("/.var/app/com.google.Chrome/config/"
                                 "google-chrome"),
            home
                + QStringLiteral("/.var/app/org.chromium.Chromium/config/"
                                 "chromium"),
        };
    }
};

} // namespace

std::unique_ptr<PlatformEnvironmentBackend> createPlatformEnvironmentBackend() {
    return std::make_unique<LinuxEnvironmentBackend>();
}
