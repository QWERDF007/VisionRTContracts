#include "visionrt/contracts/Declaration.h"

#include <limits>

namespace visionrt {

bool PortDefinition::operator==(const PortDefinition &other) const
{
    const auto optionalValueEqual = [](const auto &left, const auto &right)
    { return left.has_value() == right.has_value() && (!left || equalValues(*left, *right)); };
    return id == other.id && nameZh == other.nameZh && type == other.type && nameEn == other.nameEn
        && equalValues(defaultValue, other.defaultValue) && editor == other.editor && tab == other.tab && group == other.group
        && optionalValueEqual(step, other.step) && decimals == other.decimals && optionsProvider == other.optionsProvider
        && optionalValueEqual(minimum, other.minimum) && optionalValueEqual(maximum, other.maximum) && options == other.options
        && image == other.image && alignment == other.alignment && sameGeometryAs == other.sameGeometryAs
        && colorOrder == other.colorOrder && imageVisible == other.imageVisible && typeFrom == other.typeFrom
        && minRegions == other.minRegions && maxRegions == other.maxRegions && easyTouch == other.easyTouch
        && maxRecords == other.maxRecords && fields == other.fields;
}

const char *stageName(PortStage stage) noexcept
{
    switch (stage)
    {
    case PortStage::Train:
        return "train_params";
    case PortStage::Init:
        return "init";
    case PortStage::Inputs:
        return "inputs";
    case PortStage::Outputs:
        return "outputs";
    }
    return "inputs";
}

std::string formatPortRef(const PortRef &reference)
{
    return std::string(stageName(reference.stage)) + "." + std::to_string(reference.id);
}

PortRef parsePortRef(std::string_view text)
{
    const auto dot = text.find('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 >= text.size())
        throw ContractError("端口引用格式无效，应为 stage.id：" + std::string(text));
    const auto stageText = text.substr(0, dot);
    const auto idText    = text.substr(dot + 1);
    PortStage  stage     = PortStage::Inputs;
    if (stageText == "init") stage = PortStage::Init;
    else if (stageText == "inputs") stage = PortStage::Inputs;
    else if (stageText == "outputs") stage = PortStage::Outputs;
    else if (stageText == "train_params") stage = PortStage::Train;
    else throw ContractError("端口引用包含未知阶段：" + std::string(text));
    const auto parsed = parseInt64(idText);
    if (parsed < 0 || parsed > static_cast<std::int64_t>(std::numeric_limits<PortId>::max()))
        throw ContractError("端口引用编号超出范围：" + std::string(text));
    return PortRef{stage, static_cast<PortId>(parsed)};
}

bool isReservedPort(PortStage stage, PortId id) noexcept
{
    if (stage == PortStage::Inputs)
        return id == kUpstreamStatusPort;
    if (stage == PortStage::Train)
        return id == kModelPathPort;
    if (stage == PortStage::Outputs)
        return id < 2;
    return false;
}

PortDefinition hostPort(PortStage stage, PortId id)
{
    PortDefinition port;
    port.id = id;
    if (stage == PortStage::Inputs && id == kUpstreamStatusPort)
    {
        port.nameZh       = "上层工具状态";
        port.type         = TypeSpec{Type::Int};
        port.defaultValue = PortValue{std::int32_t{0}};
        port.tab          = ParameterTab::BasicInput;
        return port;
    }
    if (stage == PortStage::Train && id == kModelPathPort)
    {
        port.nameZh       = "模型路径";
        port.type         = TypeSpec{Type::String};
        port.defaultValue = PortValue{std::string{}};
        port.editor       = EditorKind::Path;
        port.tab          = ParameterTab::Training;
        port.group        = "模型";
        return port;
    }
    if (stage == PortStage::Outputs && id == kStatusCodePort)
    {
        port.nameZh = "状态码";
        port.type   = TypeSpec{Type::Int};
        return port;
    }
    if (stage == PortStage::Outputs && id == kStatusMessagePort)
    {
        port.nameZh = "状态消息";
        port.type   = TypeSpec{Type::String};
        return port;
    }
    throw ContractError("没有宿主端口：" + std::string(stageName(stage)) + " " + portLabel(id));
}

bool isInjectedInput(NodeModel model, PortId id) noexcept
{
    return model == NodeModel::Fixed && id == kUpstreamStatusPort;
}

bool isDerivedInitParam(NodeModel model, PortId id) noexcept
{
    if (model == NodeModel::Expression)
        return id == kVariablesInitPort || id == kProgramInitPort;
    if (model == NodeModel::Condition)
        return id == kVariablesInitPort || id == kProgramInitPort || id == kConditionModePort;
    return false;
}

} // namespace visionrt
