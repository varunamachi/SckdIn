#include "powerinhibitor.h"

#include <QDebug>
#include <QVariantMap>

#if defined(Q_OS_WIN)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#elif defined(Q_OS_MACOS)
    #include <CoreFoundation/CoreFoundation.h>
    #include <IOKit/pwr_mgt/IOPMLib.h>
#elif defined(HAVE_QT_DBUS)
    #include <QDBusConnection>
    #include <QDBusInterface>
    #include <QDBusMessage>
    #include <QDBusObjectPath>
    #include <QDBusReply>
#endif

namespace {
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS) && defined(HAVE_QT_DBUS)
constexpr const char* kPortalService = "org.freedesktop.portal.Desktop";
constexpr const char* kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char* kInhibitIface = "org.freedesktop.portal.Inhibit";
constexpr const char* kRequestIface = "org.freedesktop.portal.Request";
#endif
} // namespace

PowerInhibitor::PowerInhibitor(QObject* parent)
    : QObject(parent) {
}

PowerInhibitor::~PowerInhibitor() {
    release();
}

unsigned int PowerInhibitor::computeInhibitFlags(bool youtubeVideoPlaying,
                                                 bool anyMediaPlaying) {
    unsigned int flags = 0u;
    if (youtubeVideoPlaying) {
        flags |= (kInhibitSuspend | kInhibitIdle);
    } else if (anyMediaPlaying) {
        flags |= kInhibitSuspend;
    }
    return flags;
}

void PowerInhibitor::updatePlaybackState(bool youtubeVideoPlaying,
                                         bool anyMediaPlaying) {
    const unsigned int nextFlags = computeInhibitFlags(youtubeVideoPlaying,
                                                       anyMediaPlaying);
    if (nextFlags == m_activeFlags) {
        return;
    }
    applyFlags(nextFlags);
}

void PowerInhibitor::release() {
    if (m_activeFlags == 0u && m_requestPath.isEmpty()) {
#if defined(Q_OS_MACOS)
        if (m_macAssertionId == 0u) {
            return;
        }
#else
        return;
#endif
    }
    closeActiveRequest();
    m_activeFlags = 0u;
    emit activeFlagsChanged(0u);
}

void PowerInhibitor::closeActiveRequest() {
#if defined(Q_OS_WIN)
    SetThreadExecutionState(ES_CONTINUOUS);
    m_requestPath.clear();
#elif defined(Q_OS_MACOS)
    if (m_macAssertionId != 0u) {
        IOPMAssertionRelease(static_cast<IOPMAssertionID>(m_macAssertionId));
        m_macAssertionId = 0u;
    }
    m_requestPath.clear();
#elif defined(HAVE_QT_DBUS)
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
#else
    m_requestPath.clear();
#endif
}

void PowerInhibitor::applyFlags(unsigned int flags) {
    closeActiveRequest();
    m_activeFlags = flags;

#if defined(Q_OS_WIN)
    if (flags != 0u) {
        EXECUTION_STATE state = ES_CONTINUOUS;
        if (flags & kInhibitSuspend) {
            state |= ES_SYSTEM_REQUIRED;
        }
        if (flags & kInhibitIdle) {
            state |= ES_DISPLAY_REQUIRED;
        }
        SetThreadExecutionState(state);
    }
#elif defined(Q_OS_MACOS)
    if (flags != 0u) {
        const CFStringRef assertionType = (flags & kInhibitIdle)
            ? kIOPMAssertionTypePreventUserIdleDisplaySleep
            : kIOPMAssertionTypePreventUserIdleSystemSleep;
        const CFStringRef reason = (flags & kInhibitIdle)
            ? CFSTR("SckdIn: Playing YouTube video")
            : CFSTR("SckdIn: Playing audio");
        IOPMAssertionID assertionId = 0;
        const IOReturn ret = IOPMAssertionCreateWithName(
            assertionType, kIOPMAssertionLevelOn, reason, &assertionId);
        if (ret == kIOReturnSuccess) {
            m_macAssertionId = static_cast<unsigned int>(assertionId);
        } else {
            qWarning() << "PowerInhibitor: IOPMAssertionCreateWithName failed:"
                       << ret;
        }
    }
#elif defined(HAVE_QT_DBUS)
    if (flags != 0u) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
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
        }
    }
#endif

    emit activeFlagsChanged(m_activeFlags);
}
