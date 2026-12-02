#pragma once

#include "visionrt/contracts/Affine2D.h"
#include "visionrt/contracts/Declaration.h"
#include "visionrt/contracts/GeometryValues.h"
#include "visionrt/contracts/ProtocolEnums.h"
#include "visionrt/contracts/Tool.h"

#include <optional>
#include <string>
#include <vector>

namespace visionrt {

// Processing-stage EasyTouch declaration supplied by the tool's IEasyTouch companion.
// When target is specified, omitted image/alignment inherit from target's port relations.
// When target is omitted, image is required (supports pure parameter calibration or hover-only HUD).
struct EasyTouchProcessingSpec
{
    std::optional<PortRef> image;
    std::optional<PortRef> target;
    std::optional<PortRef> alignment;
    bool                   hover                                             = true;
    bool                   click                                             = true;
    bool                   append                                            = false;
    bool                   operator==(const EasyTouchProcessingSpec &) const = default;
};

// Training-stage EasyTouch declaration. Uses the active training record's image directly.
// When field is specified, dataset is required and must reference a TrainingSet port.
struct EasyTouchTrainingSpec
{
    std::optional<PortRef> dataset;
    std::optional<PortId>  field;
    bool                   hover                                           = true;
    bool                   click                                           = true;
    bool                   append                                          = false;
    bool                   operator==(const EasyTouchTrainingSpec &) const = default;
};

struct EasyTouchCapabilities
{
    std::optional<EasyTouchProcessingSpec> processing;
    std::optional<EasyTouchTrainingSpec>   training;

    bool empty() const noexcept
    {
        return !processing && !training;
    }

    bool operator==(const EasyTouchCapabilities &) const = default;
};

// One semantic visual layer in current-image coordinates.
struct EasyTouchOverlay
{
    EasyTouchTone     tone   = EasyTouchTone::Preview;
    bool              filled = false;
    RegionGroup       regions;
    Direction         directions;
    CoordinateFrame2D frames;

    bool empty() const noexcept
    {
        return regions.empty() && directions.images() == 0 && frames.images() == 0;
    }

    bool operator==(const EasyTouchOverlay &) const = default;
};

struct ParameterSuggestion
{
    PortStage stage = PortStage::Inputs;
    PortId    port  = 0;
    PortValue value;
};

// Snapshot handed to IEasyTouch::hover / IEasyTouch::click.
// image always holds a single frame (size == 1); cursor is in current image coordinates;
// alignment maps reference coordinates -> current image coordinates (identity in Training).
struct EasyTouchRequest
{
    PortStage      stage       = PortStage::Inputs;
    bool           append      = false;
    PortId         targetPort  = 0; // 0 when non-ROI; Inputs port id or Training field id otherwise
    PortId         datasetPort = 0; // Train dataset port id; 0 in Processing
    int            imageIndex  = 0;
    DataRef<Image> image{Image{}};
    cv::Point2d    cursor{0.0, 0.0};
    Affine2D       alignment;
    RegionGroup    existingRegions; // all current regions on this frame/record (reference coords)
    RegionGroup    seedRegions;     // cursor-nearby subset when !append (reference coords)
    Values         parameters;      // current resolved non-heavy parameters of active stage
    Values         outputs;         // optional latest valid non-image outputs of selected node
};

// Hover response is strictly read-only at the type level (no suggestions or ROI mutations).
struct EasyTouchPreview
{
    bool                          valid = false;
    EasyTouchTone                 tone  = EasyTouchTone::Preview;
    std::string                   message;
    std::vector<EasyTouchOverlay> overlays;
};

// Click response carries optional ROI mutation (reference coords) and calibrated parameter values.
struct EasyTouchCommit
{
    bool                             valid = false;
    EasyTouchTone                    tone  = EasyTouchTone::Preview;
    std::string                      message;
    EasyTouchRegionAction            regionAction = EasyTouchRegionAction::None;
    RegionGroup                      candidate;
    std::vector<ParameterSuggestion> suggestions;
};

// Extension Object interface for interactive point-and-click assistance.
// Owned independently of IToolInstance so tools can hold lightweight per-frame caches cleanly.
class IEasyTouch
{
public:
    virtual ~IEasyTouch()                              = default;
    virtual EasyTouchCapabilities capabilities() const = 0;

    virtual EasyTouchPreview hover(const EasyTouchRequest &)
    {
        return {false, EasyTouchTone::Preview, {}, {}};
    }

    virtual EasyTouchCommit click(const EasyTouchRequest &)
    {
        return {false, EasyTouchTone::Error, "不支持智能点选提交", EasyTouchRegionAction::None, {}, {}};
    }
};

} // namespace visionrt
