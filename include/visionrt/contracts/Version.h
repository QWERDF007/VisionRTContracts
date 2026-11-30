#pragma once

#include <cstdint>

namespace visionrt {

/**
 * Forward-extensible C ABI component version record shared across VisionRT,
 * VisionRTContracts, and VisionTools.
 */
struct ComponentVersionInfo
{
    std::uint32_t struct_bytes;
    const char   *version;
    const char   *commit;
    const char   *branch;
    std::int64_t  built_at_epoch;
};

namespace contracts {

/** Returns build version, Git identity, and UTC build timestamp of VisionRTContracts. */
const ComponentVersionInfo &versionInfo() noexcept;

} // namespace contracts

} // namespace visionrt
