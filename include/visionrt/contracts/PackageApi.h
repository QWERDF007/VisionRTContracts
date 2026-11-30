#pragma once

#include "visionrt/contracts/Export.h"
#include "visionrt/contracts/Version.h"

#include <cstddef>
#include <cstdint>

namespace visionrt {

constexpr std::uint32_t PACKAGE_ABI_MAJOR = 1;

struct PackageCapability
{
    const char *key;
    const char *value;
};

/**
 * Forward-extensible C ABI entry exported by the VisionTools package library (visiontools.dll).
 * New package-level metadata/capabilities can be added via the capability table without changing
 * the struct layout; new C entry points can be appended with struct_bytes checks.
 */
struct PackageApi
{
    std::uint32_t abi_major;
    std::uint32_t struct_bytes;
    const ComponentVersionInfo *(VT_CALL *version_info)() noexcept;
    std::size_t (VT_CALL *capability_count)() noexcept;
    PackageCapability (VT_CALL *capability_at)(std::size_t index) noexcept;
};

} // namespace visionrt

extern "C" VT_EXPORT const visionrt::PackageApi *VT_CALL visiontoolsPackageApi() noexcept;
