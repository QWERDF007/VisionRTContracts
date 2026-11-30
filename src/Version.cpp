#include "visionrt/contracts/Version.h"

#include "ContractsVersionData.h"

namespace visionrt::contracts {

const ComponentVersionInfo &versionInfo() noexcept
{
    static const ComponentVersionInfo info{
        sizeof(ComponentVersionInfo),
        VISIONRT_CONTRACTS_VERSION_LITERAL,
        VISIONRT_CONTRACTS_COMMIT_LITERAL,
        VISIONRT_CONTRACTS_BRANCH_LITERAL,
        VISIONRT_CONTRACTS_BUILT_AT_EPOCH,
    };
    return info;
}

} // namespace visionrt::contracts
