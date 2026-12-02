#pragma once

#include "visionrt/contracts/EasyTouch.h"
#include "visionrt/contracts/Export.h"

namespace visionrt {

struct EasyTouchFactory
{
    IEasyTouch *(VT_CALL *create)(ToolStatus *) noexcept = nullptr;
    void(VT_CALL *destroy)(IEasyTouch *) noexcept        = nullptr;
};

struct ToolFactoryDescriptor
{
    const char *tool_id;
    IToolInstance *(VT_CALL *create)(ToolStatus *) noexcept;
    void(VT_CALL *destroy)(IToolInstance *) noexcept;
    EasyTouchFactory easy_touch{};
};

class IToolRegistry {
public:
    virtual ~IToolRegistry() = default;
    virtual ToolStatus add(const ToolFactoryDescriptor& descriptor) noexcept = 0;
};

} // namespace visionrt
