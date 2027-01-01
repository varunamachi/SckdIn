#pragma once

#include "buildinfo.h"

#include <QDebug>
#include <QString>
#include <atomic>

namespace SckdDebug {

enum class LogLevel : int {
    Off = 0,
    Error = 1,
    Warn = 2,
    Info = 3,
    Debug = 4,
    Trace = 5,
};

inline LogLevel defaultLogLevel() {
    return SckdBuildInfo::isDebugBuild() ? LogLevel::Debug : LogLevel::Info;
}

inline std::atomic<int>& levelStorage() {
    static std::atomic<int> level{static_cast<int>(defaultLogLevel())};
    return level;
}

inline LogLevel logLevel() {
    return static_cast<LogLevel>(
        levelStorage().load(std::memory_order_relaxed));
}

inline void setLogLevel(LogLevel level) {
    levelStorage().store(static_cast<int>(level), std::memory_order_relaxed);
}

inline bool isLevelEnabled(LogLevel level) {
    if (level == LogLevel::Trace && !SckdBuildInfo::isDebugBuild()) {
        return false;
    }
    return static_cast<int>(level)
        <= levelStorage().load(std::memory_order_relaxed);
}

inline QString logLevelToString(LogLevel level) {
    switch (level) {
    case LogLevel::Off: return QStringLiteral("off");
    case LogLevel::Error: return QStringLiteral("error");
    case LogLevel::Warn: return QStringLiteral("warn");
    case LogLevel::Info: return QStringLiteral("info");
    case LogLevel::Debug: return QStringLiteral("debug");
    case LogLevel::Trace: return QStringLiteral("trace");
    }
    return QStringLiteral("info");
}

inline LogLevel logLevelFromString(const QString& text,
                                   LogLevel fallback = LogLevel::Info) {
    const QString norm = text.trimmed().toLower();
    if (norm == QLatin1String("off")) {
        return LogLevel::Off;
    }
    if (norm == QLatin1String("error")) {
        return LogLevel::Error;
    }
    if (norm == QLatin1String("warn") || norm == QLatin1String("warning")) {
        return LogLevel::Warn;
    }
    if (norm == QLatin1String("info")) {
        return LogLevel::Info;
    }
    if (norm == QLatin1String("debug")) {
        return LogLevel::Debug;
    }
    if (norm == QLatin1String("trace")) {
        return SckdBuildInfo::isDebugBuild() ? LogLevel::Trace
                                             : LogLevel::Debug;
    }
    return fallback;
}

// Backward-compatible helpers mapped to LogLevel::Debug.
inline bool isVerboseEnabled() {
    return isLevelEnabled(LogLevel::Debug);
}

inline void setVerboseEnabled(bool enabled) {
    if (enabled) {
        if (static_cast<int>(logLevel()) < static_cast<int>(LogLevel::Debug)) {
            setLogLevel(LogLevel::Debug);
        }
    } else if (logLevel() == LogLevel::Debug || logLevel() == LogLevel::Trace) {
        setLogLevel(LogLevel::Info);
    }
}

} // namespace SckdDebug

#define SCKD_LOG_ERROR()                                                       \
    if (!SckdDebug::isLevelEnabled(SckdDebug::LogLevel::Error)) {              \
    } else                                                                     \
        qCritical().noquote()

#define SCKD_LOG_WARN()                                                        \
    if (!SckdDebug::isLevelEnabled(SckdDebug::LogLevel::Warn)) {               \
    } else                                                                     \
        qWarning().noquote()

#define SCKD_LOG_INFO()                                                        \
    if (!SckdDebug::isLevelEnabled(SckdDebug::LogLevel::Info)) {               \
    } else                                                                     \
        qInfo().noquote()

#define SCKD_LOG_DEBUG()                                                       \
    if (!SckdDebug::isLevelEnabled(SckdDebug::LogLevel::Debug)) {              \
    } else                                                                     \
        qInfo().noquote()

#define SCKD_LOG() SCKD_LOG_DEBUG()

#if defined(SCKDIN_DEBUG_BUILD) && SCKDIN_DEBUG_BUILD
    #define SCKD_LOG_TRACE()                                                   \
        if (!SckdDebug::isLevelEnabled(SckdDebug::LogLevel::Trace)) {          \
        } else                                                                 \
            qDebug().noquote()
#else
    #define SCKD_LOG_TRACE()                                                   \
        if (true) {                                                            \
        } else                                                                 \
            qDebug().noquote()
#endif
