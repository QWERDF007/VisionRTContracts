#include "visionrt/contracts/TypeSpec.h"

#include <array>
#include <charconv>
#include <limits>

namespace visionrt {
namespace {
#define VRT_ENUM_BEGIN(name, underlying, ...) constexpr auto names##name = [] { using Enum = name; return std::to_array<std::pair<Enum, const char *>>({
#define VRT_ENUM_VALUE(name, value, ...) {Enum::name, #name},
#define VRT_ENUM_END(name) }); }();
#include "visionrt/contracts/TypeSpec.def"
#undef VRT_ENUM_BEGIN
#undef VRT_ENUM_VALUE
#undef VRT_ENUM_END
}

const char *typeName(Type type)
{
    for (const auto &[value, name] : namesType) if (value == type) return name;
    throw std::out_of_range("未知参数类型");
}

Type typeFromCode(std::int64_t code)
{
    for (const auto value : kTypeValues) if (static_cast<std::int64_t>(value) == code) return value;
    throw ContractError("未知类型编码");
}

const char *typeLabel(Type type)
{
    switch (type)
    {
    case Type::Int: return "整数";
    case Type::Double: return "浮点数";
    case Type::Bool: return "布尔值";
    case Type::String: return "字符串";
    case Type::Image: return "图像";
    case Type::Array: return "数组";
    case Type::TrainingSet: return "训练集";
    case Type::CoordinateFrame2D: return "二维坐标系";
    case Type::Direction: return "方向";
#define VRT_SHAPE(name, kind, view, code, wire, label) case Type::name: return label;
#include "visionrt/contracts/ShapeKinds.def"
#undef VRT_SHAPE
    }
    throw std::out_of_range("未知参数类型");
}

const char *dtypeName(DType dtype)
{
    static constexpr std::array names{"int", "double", "bool", "string"};
    return names.at(static_cast<std::size_t>(dtype));
}

void validateTypeSpec(const TypeSpec &type)
{
    try
    {
        (void)typeName(type.type);
        if (type.dtype)
            (void)dtypeName(*type.dtype);
    }
    catch (const std::out_of_range &)
    {
        throw ContractError("Unknown port type or dtype");
    }
    if (type.type == Type::Array)
    {
        if (!type.dtype || type.rank < 1 || type.rank > kMaxArrayRank)
            throw ContractError("Array requires an explicit dtype and a supported rank in [1,"
                                + std::to_string(kMaxArrayRank) + "]");
    }
    else if (type.dtype || type.rank != -1)
    {
        throw ContractError("Only Array may declare dtype or rank");
    }
}

bool compatible(const TypeSpec &source, const TypeSpec &target)
{
    validateTypeSpec(source);
    validateTypeSpec(target);
    return source == target;
}

std::size_t checkedElementCount(std::span<const std::int64_t> shape)
{
    bool zero = false;
    for (const auto dimension : shape)
    {
        if (dimension < 0)
            throw ContractError("Shape contains a negative dimension");
        if (static_cast<std::uint64_t>(dimension) > std::numeric_limits<std::size_t>::max())
            throw ContractError("Dimension exceeds size_t");
        zero = zero || dimension == 0;
    }
    if (zero)
        return 0;
    std::size_t result = 1;
    for (const auto dimension : shape)
    {
        const auto size = static_cast<std::size_t>(dimension);
        if (result > std::numeric_limits<std::size_t>::max() / size)
            throw ContractError("Shape element count overflows size_t");
        result *= size;
    }
    return result;
}

std::size_t checkedByteCount(std::span<const std::int64_t> shape, std::size_t elementSize)
{
    if (elementSize == 0)
        throw ContractError("Element size must be positive");
    const auto count = checkedElementCount(shape);
    if (count > std::numeric_limits<std::size_t>::max() / elementSize)
        throw ContractError("Shape byte count overflows size_t");
    return count * elementSize;
}

std::int32_t parseInt32(std::string_view decimal)
{
    if (decimal.empty())
        throw ContractError("Expected an int32 decimal string");
    std::int32_t value  = 0;
    const auto   result = std::from_chars(decimal.data(), decimal.data() + decimal.size(), value, 10);
    if (result.ec == std::errc::result_out_of_range)
        throw ContractError("Decimal integer is outside the int32 range");
    if (result.ec != std::errc{} || result.ptr != decimal.data() + decimal.size())
        throw ContractError("Expected only an optional minus and int32 decimal digits");
    return value;
}

std::string formatInt32(std::int32_t value)
{
    std::array<char, 12> text{};
    const auto           result = std::to_chars(text.data(), text.data() + text.size(), value);
    return std::string(text.data(), result.ptr);
}

std::int64_t parseInt64(std::string_view decimal)
{
    if (decimal.empty())
        throw ContractError("Expected an int64 decimal string");
    std::int64_t value  = 0;
    const auto   result = std::from_chars(decimal.data(), decimal.data() + decimal.size(), value, 10);
    if (result.ec == std::errc::result_out_of_range)
        throw ContractError("Decimal integer is outside the int64 range");
    if (result.ec != std::errc{} || result.ptr != decimal.data() + decimal.size())
        throw ContractError("Expected only an optional minus and int64 decimal digits");
    return value;
}

std::string formatInt64(std::int64_t value)
{
    std::array<char, 20> text{};
    const auto           result = std::to_chars(text.data(), text.data() + text.size(), value);
    return std::string(text.data(), result.ptr);
}

std::string formatTypeSpec(const TypeSpec &type)
{
    validateTypeSpec(type);
    if (type.type == Type::Array)
    {
        std::string result(dtypeName(*type.dtype));
        for (int i = 0; i < type.rank; ++i)
            result += "[]";
        return result;
    }
    switch (type.type)
    {
    case Type::Int: return "int";
    case Type::Double: return "double";
    case Type::Bool: return "bool";
    case Type::String: return "string";
    case Type::Image: return "image";
    case Type::TrainingSet: return "training_set";
    case Type::CoordinateFrame2D: return "coordinate_frame_2d";
    case Type::Direction: return "direction";
#define VRT_SHAPE(name, kind, view, code, wire, label) case Type::name: return #wire;
#include "visionrt/contracts/ShapeKinds.def"
#undef VRT_SHAPE
    case Type::Array: break;
    }
    throw ContractError("未知参数类型");
}

TypeSpec parseTypeSpec(std::string_view text)
{
    if (text.empty())
        throw ContractError("类型名称不能为空");
    int rank = 0;
    std::string_view base = text;
    while (base.size() >= 2 && base.substr(base.size() - 2) == "[]")
    {
        ++rank;
        base.remove_suffix(2);
    }
    if (rank > 0)
    {
        if (rank > kMaxArrayRank)
            throw ContractError("数组维度超出支持范围：" + std::string(text));
        DType dtype = DType::Int;
        if (base == "int") dtype = DType::Int;
        else if (base == "double") dtype = DType::Double;
        else if (base == "bool") dtype = DType::Bool;
        else if (base == "string") dtype = DType::String;
        else throw ContractError("不支持的数组元素类型：" + std::string(text));
        TypeSpec spec{Type::Array, dtype, rank};
        validateTypeSpec(spec);
        return spec;
    }
    if (text == "int") return {Type::Int};
    if (text == "double") return {Type::Double};
    if (text == "bool") return {Type::Bool};
    if (text == "string") return {Type::String};
    if (text == "image") return {Type::Image};
    if (text == "training_set") return {Type::TrainingSet};
    if (text == "coordinate_frame_2d") return {Type::CoordinateFrame2D};
    if (text == "direction") return {Type::Direction};
#define VRT_SHAPE(name, kind, view, code, wire, label) if (text == #wire) return {Type::name};
#include "visionrt/contracts/ShapeKinds.def"
#undef VRT_SHAPE
    throw ContractError("未知类型名称：" + std::string(text));
}

void validateUtf8(std::string_view value)
{
    for (std::size_t index = 0; index < value.size();)
    {
        const auto first = static_cast<unsigned char>(value[index++]);
        if (first < 0x80)
            continue;
        std::uint32_t code      = 0;
        std::uint32_t minimum   = 0;
        std::size_t   remaining = 0;
        if (first >= 0xc2 && first <= 0xdf)
        {
            code      = first & 0x1f;
            minimum   = 0x80;
            remaining = 1;
        }
        else if (first >= 0xe0 && first <= 0xef)
        {
            code      = first & 0x0f;
            minimum   = 0x800;
            remaining = 2;
        }
        else if (first >= 0xf0 && first <= 0xf4)
        {
            code      = first & 0x07;
            minimum   = 0x10000;
            remaining = 3;
        }
        else
        {
            throw ContractError("String contains invalid UTF-8");
        }
        if (remaining > value.size() - index)
            throw ContractError("String contains truncated UTF-8");
        while (remaining-- != 0)
        {
            const auto next = static_cast<unsigned char>(value[index++]);
            if ((next & 0xc0) != 0x80)
                throw ContractError("String contains invalid UTF-8 continuation");
            code = (code << 6) | (next & 0x3f);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
            throw ContractError("String contains an invalid UTF-8 code point");
    }
}

}
