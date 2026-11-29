#pragma once

#include "visionrt/contracts/Affine2D.h"
#include "visionrt/contracts/Export.h"
#include "visionrt/contracts/Issue.h"
#include "visionrt/contracts/ProtocolEnums.h"
#include "visionrt/contracts/Value.h"

#include <cstdint>
#include <filesystem>
#include <utility>
#include <vector>
#include <map>
#include <string>
#include <string_view>

namespace visionrt {

// A port is identified by the tool (or node) plus its direction plus this number. Numbers are
// stable for the life of a published declaration: reordering rows, renaming a port or deleting a
// neighbour never renumbers an existing port. 2^32 is the exhaustion sentinel of a declaration's
// high-water counter, never a port number itself.
using PortId = std::uint32_t;
inline constexpr std::uint64_t kPortIdExhausted = std::uint64_t{1} << 32;

using Values = std::map<PortId, PortValue>;

// Host-owned cancellation result; tool authors never return it as a business code.
inline constexpr std::int32_t kCancelledStatus = -5;

// Reserved negative code for a tool that broke the wire contract itself.
inline constexpr std::int32_t kContractViolationStatus = -1;

// Canonical ports every contract carries. Input 0 is the upstream status injected for Fixed tools;
// train_params 0 is the host-managed model archive path for trainable tools; outputs 0 and 1 are
// the status code and message the tool packs through toolResult. Business numbers start above them.
inline constexpr PortId kUpstreamStatusPort = 0;
inline constexpr PortId kModelPathPort      = 0;
inline constexpr PortId kStatusCodePort     = 0;
inline constexpr PortId kStatusMessagePort  = 1;

// Outputs 0 and 1 belong to the status envelope; direct business writes there are rejected.
inline bool isStatusPort(PortId id) noexcept
{
    return id == kStatusCodePort || id == kStatusMessagePort;
}

// A port's readable label for messages and issues ("端口 2"). Identity stays the number; this exists
// only so diagnostics stay legible.
VT_EXPORT std::string portLabel(PortId id);

struct ToolStatus {
    std::int32_t code = 0;
    std::string message;
    std::string detail;
    explicit operator bool() const noexcept { return code == 0; }
};

VT_EXPORT bool isBlankMessage(std::string_view message) noexcept;

// A successful lifecycle status; a blank message becomes 运行成功.
VT_EXPORT ToolStatus executionSuccess(std::string message = "运行成功");

// Initialization input for a tool instance: init_params plus the resolved model archive path (if any).
struct ToolConfiguration {
    Values                parameters;
    std::filesystem::path modelPath;

    ToolConfiguration(Values values = {}, std::filesystem::path model = {})
        : parameters(std::move(values)), modelPath(std::move(model)) {}
    ToolConfiguration(std::initializer_list<Values::value_type> values) : parameters(values) {}
};

struct ToolResult {
    Values      outputs;
    std::string detail;
};

struct ParameterSuggestion {
    PortStage       stage = PortStage::Inputs;
    PortId          port  = 0;
    PortValue       value;
    SuggestionLimit limit = SuggestionLimit::Exact;
};

struct EasyTouchRequest {
    PortStage      stage       = PortStage::Inputs;
    PortId         targetPort  = 0;
    PortId         datasetPort = 0;
    DataRef<Image> image{Image{}};
    cv::Point2d    cursor{0.0, 0.0};
    Affine2D       alignment;
    RegionGroup    seedRegions;
};

struct EasyTouchResult {
    bool                             valid = false;
    std::string                      message;
    RegionGroup                      preview;
    RegionGroup                      candidate;
    std::vector<ParameterSuggestion> suggestions;
};

VT_EXPORT ToolResult toolResult(Values outputs, ToolStatus status = {});

// Ordinary file inputs are resolved by the tool against the product directory. Trained model
// archive paths arrive resolved in ToolConfiguration::modelPath.
class IToolInstance {
public:
    virtual ~IToolInstance() = default;
    virtual ToolStatus initialize(const ToolConfiguration& configuration) = 0;
    virtual ToolResult execute(const Values& inputs) = 0;
    virtual ToolResult train(const Values&)
    {
        return toolResult({}, {1, "不支持训练"});
    }
    virtual EasyTouchResult easyTouch(const EasyTouchRequest&)
    {
        return {false, "不支持智能点选", {}, {}, {}};
    }
    virtual ToolStatus release() = 0;
};

} // namespace visionrt
