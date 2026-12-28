#pragma once

namespace SckdBuildInfo {

#ifdef SCKDIN_DEBUG_BUILD
inline constexpr bool kIsDebugBuild = true;
#elif !defined(NDEBUG)
inline constexpr bool kIsDebugBuild = true;
#else
inline constexpr bool kIsDebugBuild = false;
#endif

constexpr bool isDebugBuild() {
    return kIsDebugBuild;
}

constexpr const char* buildTypeName(bool debug = kIsDebugBuild) {
    return debug ? "Debug" : "Release";
}

constexpr const char* windowTitleSuffix(bool debug = kIsDebugBuild) {
    return debug ? " [DEBUG]" : "";
}

} // namespace SckdBuildInfo
