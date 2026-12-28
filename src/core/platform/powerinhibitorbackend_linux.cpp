#include "powerinhibitorbackend.h"

#include <QDebug>
#include <QVariantMap>

#ifdef HAVE_QT_DBUS
    #include <QDBusConnection>
    #include <QDBusMessage>
    #include <QDBusObjectPath>
    #include <QDBusReply>
#endif

namespace {

#ifdef HAVE_QT_DBUS
constexpr const char* kPortalService = "org.freedesktop.portal.Desktop";
constexpr const char* kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char* kInhibitIface = "org.freedesktop.portal.Inhibit";
constexpr const char* kRequestIface = "org.freedesktop.portal.Request";
#endif

class PortalPowerInhibitorBackend final : public PowerInhibitorBackend {
public:
    ~PortalPowerInhibitorBackend() override {
        release();
    }

    void apply(unsigned int flags) override {
        release();
#ifdef HAVE_QT_DBUS
        if (flags == 0u) {
            return;
        }
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) {
            return;
        }
        const QString reason = (flags & kInhibitIdle)
            ? QStringLiteral("Playing YouTube video")
            : QStringLiteral("Playing audio");
        QVariantMap options;
        options.insert(QStringLiteral("reason"), reason);

        QDBusMessage msg = QDBusMessage::createMethodCall(
            QString::fromLatin1(kPortalService),
            QString::fromLatin1(kPortalPath),
            QString::fromLatin1(kInhibitIface),
            QStringLiteral("Inhibit"));
        msg << QString() << flags << options;

        const QDBusReply<QDBusObjectPath> reply = bus.call(msg);
        if (reply.isValid()) {
            m_requestPath = reply.value().path();
        } else {
            qWarning() << "PowerInhibitor: portal Inhibit failed:"
                       << reply.error().message();
        }
#else
        Q_UNUSED(flags);
#endif
    }

    void release() override {
#ifdef HAVE_QT_DBUS
        if (m_requestPath.isEmpty()) {
            return;
        }
        const QString path = m_requestPath;
        m_requestPath.clear();
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) {
            return;
        }
        QDBusMessage closeMsg = QDBusMessage::createMethodCall(
            QString::fromLatin1(kPortalService),
            path,
            QString::fromLatin1(kRequestIface),
            QStringLiteral("Close"));
        bus.call(closeMsg, QDBus::NoBlock);
#endif
    }

    QString name() const override {
#ifdef HAVE_QT_DBUS
        return QStringLiteral("Linux XDG Desktop Portal");
#else
        return QStringLiteral("Linux No-op (DBus disabled)");
#endif
    }

private:
#ifdef HAVE_QT_DBUS
    QString m_requestPath;
#endif
};

} // namespace

std::unique_ptr<PowerInhibitorBackend> createPowerInhibitorBackend() {
    return std::make_unique<PortalPowerInhibitorBackend>();
}
