#include "powerinhibitor.h"
#include "debuglog.h"

PowerInhibitor::PowerInhibitor(QObject* parent)
    : PowerInhibitor(createPowerInhibitorBackend(), parent) {
}

PowerInhibitor::PowerInhibitor(std::unique_ptr<PowerInhibitorBackend> backend,
                               QObject* parent)
    : QObject(parent)
    , m_backend(std::move(backend)) {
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
    m_activeFlags = nextFlags;
    SCKD_LOG_INFO() << "[PowerInhibitor] Flags changed to" << m_activeFlags
                    << "(ytVideo=" << youtubeVideoPlaying
                    << ", anyMedia=" << anyMediaPlaying
                    << ", backend=" << backendName() << ")";
    if (m_backend) {
        m_backend->apply(m_activeFlags);
    }
    emit activeFlagsChanged(m_activeFlags);
}

void PowerInhibitor::release() {
    if (m_activeFlags == 0u) {
        return;
    }
    if (m_backend) {
        m_backend->release();
    }
    SCKD_LOG_INFO() << "[PowerInhibitor] Released inhibition flags";
    m_activeFlags = 0u;
    emit activeFlagsChanged(0u);
}

QString PowerInhibitor::backendName() const {
    return m_backend ? m_backend->name() : QStringLiteral("None");
}
