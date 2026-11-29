#include "visionrt/contracts/DeclarationJson.h"

#include "DeclarationNames.h"
#include "DeclarationValue.h"
#include "JsonDocument.h"

#include <algorithm>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>

namespace visionrt {
namespace {

using decljson::Kind;
using decljson::Node;

std::string context(std::string_view base, std::string_view field)
{
    return std::string(base) + "." + std::string(field);
}

const Node &object(const Node &node, std::string_view where)
{
    if (node.kind != Kind::Object)
        throw ContractError(std::string(where) + " 必须是对象");
    return node;
}

const Node &member(const Node &node, std::string_view name, std::string_view where)
{
    const auto *value = node.find(name);
    if (value == nullptr)
        throw ContractError(std::string(where) + " 缺少 " + std::string(name));
    return *value;
}

void fields(const Node &node, std::initializer_list<std::string_view> allowed, std::string_view where)
{
    for (const auto &[name, value] : node.members)
        if (std::find(allowed.begin(), allowed.end(), name) == allowed.end())
            throw ContractError(std::string(where) + " 包含未知字段：" + name);
}

std::string text(const Node &node, std::string_view name, std::string_view where, bool allowEmpty = true)
{
    const auto &value = member(node, name, where);
    if (value.kind != Kind::String)
        throw ContractError(context(where, name) + " 必须是字符串");
    validateUtf8(value.text);
    if (!allowEmpty && value.text.empty())
        throw ContractError(context(where, name) + " 不能为空");
    return value.text;
}

std::string optionalText(const Node &node, std::string_view name, std::string_view where)
{
    const auto *value = node.find(name);
    if (value == nullptr)
        return {};
    if (value->kind != Kind::String)
        throw ContractError(context(where, name) + " 必须是字符串");
    validateUtf8(value->text);
    return value->text;
}

bool optionalBool(const Node &node, std::string_view name, std::string_view where)
{
    const auto *value = node.find(name);
    if (value == nullptr)
        return false;
    if (value->kind != Kind::Bool)
        throw ContractError(context(where, name) + " 必须是布尔值");
    return value->boolean;
}

using decljson::enumeration;

template<class Enum>
Enum optionalEnumeration(const Node *node, Enum fallback, std::string_view where)
{
    return node == nullptr ? fallback : enumeration<Enum>(*node, where);
}

ParameterTab defaultTabForStage(PortStage stage) noexcept
{
    switch (stage)
    {
    case PortStage::Train:
        return ParameterTab::Training;
    case PortStage::Init:
        return ParameterTab::Initialization;
    case PortStage::Inputs:
    case PortStage::Outputs:
        return ParameterTab::BasicInput;
    }
    return ParameterTab::BasicInput;
}

std::filesystem::path relativePath(const std::string &value, std::string_view where)
{
    const auto path
        = std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t *>(value.data()), value.size()));
    if (path.empty() || path.is_absolute() || path.has_root_name() || path.has_root_directory())
        throw ContractError(std::string(where) + " 必须是相对路径");
    return path.lexically_normal();
}

PortId portId(const Node &node, std::string_view where)
{
    const auto value = decljson::integer(node, where);
    if (value < 0 || value > static_cast<std::int64_t>(std::numeric_limits<PortId>::max()))
        throw ContractError(std::string(where) + " 必须是 32 位无符号整数");
    return static_cast<PortId>(value);
}

PortRef reference(const Node &node, std::string_view where)
{
    if (node.kind != Kind::String)
        throw ContractError(std::string(where) + " 必须是紧凑端口引用字符串（如 inputs.1）");
    validateUtf8(node.text);
    try
    {
        return parsePortRef(node.text);
    }
    catch (const ContractError &error)
    {
        throw ContractError(std::string(where) + "：" + error.what());
    }
}

std::optional<PortValue> optionalValue(const Node &owner, std::string_view name, const TypeSpec &type,
                                       std::string_view where)
{
    const auto *value = owner.find(name);
    if (value == nullptr)
        return std::nullopt;
    try
    {
        return decljson::decodeValue(*value, type);
    }
    catch (const ContractError &error)
    {
        throw ContractError(context(where, name) + "：" + error.what());
    }
}

std::vector<PortDefinition> parsePortArray(const Node &items, std::string_view direction, PortStage stage,
                                           bool isDatasetField)
{
    if (items.kind != Kind::Array)
        throw ContractError(std::string(direction) + " 必须是数组");
    const bool                  output = stage == PortStage::Outputs;
    std::vector<PortDefinition> result;
    result.reserve(items.items.size());
    for (std::size_t index = 0; index < items.items.size(); ++index)
    {
        const auto  where = std::string(direction) + "[" + std::to_string(index) + "]";
        const auto &item  = object(items.items[index], where);
        fields(item,
               {"id", "name_zh", "name_en", "type", "type_from", "default", "min", "max", "options", "editor", "tab",
                "group", "step", "decimals", "options_provider", "image", "alignment", "same_geometry_as",
                "color_order", "visible", "easy_touch", "max_records", "fields"},
               where);

        PortDefinition port;
        port.id     = portId(member(item, "id", where), context(where, "id"));
        port.nameZh = text(item, "name_zh", where);
        if (item.has("name_en"))
            port.nameEn = optionalText(item, "name_en", where);
        port.tab = optionalEnumeration<ParameterTab>(item.find("tab"), defaultTabForStage(stage), context(where, "tab"));

        if (output)
        {
            for (const auto *name :
                 {"default", "min", "max", "options", "editor", "tab", "group", "step", "decimals",
                  "options_provider", "easy_touch", "max_records", "fields"})
                if (item.has(name))
                    throw ContractError(std::string(name) + " 不属于输出端口（" + where + "）");
        }

        if (const auto *typeFrom = item.find("type_from"))
        {
            for (const auto *name :
                 {"type", "default", "min", "max", "options", "editor", "tab", "group", "step", "decimals",
                  "options_provider", "image", "alignment", "same_geometry_as", "color_order", "visible", "easy_touch",
                  "max_records", "fields"})
                if (item.has(name))
                    throw ContractError(where + " 的 type_from 不能同时声明 " + name);
            const auto &block = object(*typeFrom, context(where, "type_from"));
            fields(block, {"flow", "node", "port"}, context(where, "type_from"));
            port.typeFrom = PortTypeReference{
                reference(member(block, "flow", context(where, "type_from")), context(where, "type_from.flow")),
                reference(member(block, "node", context(where, "type_from")), context(where, "type_from.node")),
                reference(member(block, "port", context(where, "type_from")), context(where, "type_from.port"))};
        }
        else
        {
            port.type = decljson::decodeType(member(item, "type", where));
        }

        if (isShapeType(port.type.type))
        {
            for (const auto &[name, target] : {std::pair{"min", &port.minRegions}, std::pair{"max", &port.maxRegions}})
                if (const auto *bound = item.find(name))
                {
                    const auto number = decljson::integer(*bound, context(where, name));
                    if (number < 0 || number > std::numeric_limits<int>::max())
                        throw ContractError(where + " 区域数量超出范围");
                    *target = static_cast<int>(number);
                }
        }
        else
        {
            if (const auto value = optionalValue(item, "min", port.type, where))
                port.minimum = *value;
            if (const auto value = optionalValue(item, "max", port.type, where))
                port.maximum = *value;
        }

        if (const auto *list = item.find("options"))
        {
            if (list->kind != Kind::Array)
                throw ContractError(context(where, "options") + " 必须是数组");
            for (const auto &option : list->items)
            {
                try
                {
                    if (option.kind == Kind::Object && option.find("value"))
                    {
                        fields(option, {"value", "label"}, context(where, "options"));
                        port.options.emplace_back(decljson::decodeValue(*option.find("value"), port.type),
                                                  optionalText(option, "label", where));
                    }
                    else
                        port.options.emplace_back(decljson::decodeValue(option, port.type));
                }
                catch (const ContractError &error)
                {
                    throw ContractError(context(where, "options") + "：" + error.what());
                }
            }
        }

        port.editor = optionalEnumeration<EditorKind>(item.find("editor"), EditorKind::Default, context(where, "editor"));
        if (item.has("group"))
            port.group = optionalText(item, "group", where);
        port.optionsProvider = optionalEnumeration<OptionsProvider>(item.find("options_provider"),
                                                                    OptionsProvider::None,
                                                                    context(where, "options_provider"));
        if (const auto step = optionalValue(item, "step", port.type, where))
            port.step = *step;
        if (const auto *decimals = item.find("decimals"))
        {
            const auto value = decljson::integer(*decimals, context(where, "decimals"));
            if (value < 0 || value > std::numeric_limits<int>::max())
                throw ContractError(context(where, "decimals") + " 必须是非负整数");
            port.decimals = static_cast<int>(value);
        }

        if (const auto *image = item.find("image"))
            port.image = reference(*image, context(where, "image"));
        if (const auto *alignment = item.find("alignment"))
            port.alignment = reference(*alignment, context(where, "alignment"));
        if (const auto *same = item.find("same_geometry_as"))
            port.sameGeometryAs = reference(*same, context(where, "same_geometry_as"));

        port.colorOrder
            = optionalEnumeration<ColorOrder>(item.find("color_order"), ColorOrder::Automatic, context(where, "color_order"));
        port.imageVisible = optionalBool(item, "visible", where);
        port.easyTouch    = optionalBool(item, "easy_touch", where);

        if (item.has("max_records") || item.has("fields"))
        {
            if (isDatasetField || stage != PortStage::Train || port.type.type != Type::TrainingSet)
                throw ContractError(where + "：max_records 与 fields 仅属于 train_params 中的 training_set 端口");
            if (const auto *maximum = item.find("max_records"))
            {
                const auto count = decljson::integer(*maximum, context(where, "max_records"));
                if (count < 0 || count > std::numeric_limits<int>::max())
                    throw ContractError(context(where, "max_records") + " 不能为负数");
                port.maxRecords = static_cast<int>(count);
            }
            if (const auto *recordFields = item.find("fields"))
                port.fields = parsePortArray(*recordFields, context(where, "fields"), PortStage::Train, true);
        }

        if (const auto value = optionalValue(item, "default", port.type, where))
            port.defaultValue = *value;

        if (!isDatasetField && isReservedPort(stage, port.id))
            throw ContractError("工具声明不得定义宿主公共端口：" + portLabel(port.id));
        if (isDatasetField && port.id == 0)
            throw ContractError("训练字段编号必须从 1 开始：" + where);
        result.push_back(std::move(port));
    }
    return result;
}

std::vector<PortDefinition> ports(const Node &root, PortStage stage)
{
    const auto direction = stage == PortStage::Init   ? std::string("init_params")
                         : stage == PortStage::Train  ? std::string("train_params")
                         : stage == PortStage::Inputs ? std::string("inputs")
                                                      : std::string("outputs");
    const auto *items = root.find(direction);
    if (items == nullptr)
        return {};
    return parsePortArray(*items, direction, stage, false);
}

void readImplementation(const Node &root, ToolDeclaration &declaration)
{
    const auto &implementation = object(member(root, "implementation", "工具声明"), "implementation");
    fields(implementation, {"kind", "binding", "package", "file", "symbol", "resources"}, "implementation");
    const auto kind    = enumeration<ToolKind>(member(implementation, "kind", "implementation"), "implementation.kind");
    declaration.kind   = kind;
    const auto allowed = [kind](std::string_view name)
    {
        switch (kind)
        {
        case ToolKind::Host:
            return name == "binding";
        case ToolKind::PythonFunction:
        case ToolKind::PythonClass:
            return name == "package" || name == "file" || name == "symbol";
        case ToolKind::Cpp:
            return false;
        }
        return false;
    };
    for (const auto *name : {"binding", "package", "file", "symbol"})
        if (implementation.has(name) && !allowed(name))
            throw ContractError(std::string("implementation.") + name + " 不属于所选实现类型");
    switch (kind)
    {
    case ToolKind::Cpp:
        break;
    case ToolKind::Host:
        declaration.hostBinding = text(implementation, "binding", "implementation");
        break;
    case ToolKind::PythonFunction:
    case ToolKind::PythonClass:
        declaration.entry.package
            = relativePath(text(implementation, "package", "implementation"), "implementation.package");
        declaration.entry.file   = relativePath(text(implementation, "file", "implementation"), "implementation.file");
        declaration.entry.symbol = text(implementation, "symbol", "implementation");
        break;
    }
    if (const auto *resources = implementation.find("resources"))
    {
        if (resources->kind != Kind::Array)
            throw ContractError("implementation.resources 必须是数组");
        for (const auto &value : resources->items)
        {
            if (value.kind != Kind::String)
                throw ContractError("implementation.resources 必须是字符串数组");
            declaration.resources.push_back(relativePath(value.text, "implementation.resources"));
        }
    }
}

void writeReference(decljson::Writer &writer, const PortRef &ref)
{
    const auto encoded = formatPortRef(ref);
    writer.String(encoded.c_str(), static_cast<rapidjson::SizeType>(encoded.size()));
}

void writeTypedField(decljson::Writer &writer, const char *name, const PortValue &value, const TypeSpec &type)
{
    writer.Key(name);
    decljson::encodeValue(writer, value, type);
}

void writePorts(decljson::Writer &writer, std::string_view direction, const std::vector<PortDefinition> &list,
                PortStage stage, bool isDatasetField)
{
    const auto authored = std::count_if(
        list.begin(), list.end(),
        [stage, isDatasetField](const PortDefinition &port) { return isDatasetField || !isReservedPort(stage, port.id); });
    if (authored == 0)
        return;
    writer.Key(std::string(direction).c_str(), static_cast<rapidjson::SizeType>(direction.size()));
    writer.StartArray();
    for (const auto &port : list)
    {
        if (!isDatasetField && isReservedPort(stage, port.id))
            continue;
        writer.StartObject();
        writer.Key("id");
        writer.Uint(port.id);
        writer.Key("name_zh");
        writer.String(port.nameZh.c_str(), static_cast<rapidjson::SizeType>(port.nameZh.size()));
        if (!port.nameEn.empty())
        {
            writer.Key("name_en");
            writer.String(port.nameEn.c_str(), static_cast<rapidjson::SizeType>(port.nameEn.size()));
        }
        if (port.typeFrom)
        {
            writer.Key("type_from");
            writer.StartObject();
            writer.Key("flow");
            writeReference(writer, port.typeFrom->flowParameter);
            writer.Key("node");
            writeReference(writer, port.typeFrom->nodeParameter);
            writer.Key("port");
            writeReference(writer, port.typeFrom->portParameter);
            writer.EndObject();
        }
        else
        {
            writer.Key("type");
            decljson::encodeType(writer, port.type);
            if (stage != PortStage::Outputs && !isMissing(port.defaultValue)
                && !equalValues(port.defaultValue, defaultValue(port.type)))
                writeTypedField(writer, "default", port.defaultValue, port.type);
        }
        if (stage != PortStage::Outputs)
        {
            if (isShapeType(port.type.type))
            {
                if (port.minRegions > 0)
                {
                    writer.Key("min");
                    writer.Int(port.minRegions);
                }
                if (port.maxRegions > 0)
                {
                    writer.Key("max");
                    writer.Int(port.maxRegions);
                }
            }
            else
            {
                if (port.minimum)
                    writeTypedField(writer, "min", *port.minimum, port.type);
                if (port.maximum)
                    writeTypedField(writer, "max", *port.maximum, port.type);
            }
            if (!port.options.empty())
            {
                writer.Key("options");
                writer.StartArray();
                for (const auto &option : port.options)
                {
                    if (option.label.empty())
                        decljson::encodeValue(writer, option.value, port.type);
                    else
                    {
                        writer.StartObject();
                        writeTypedField(writer, "value", option.value, port.type);
                        writer.Key("label");
                        writer.String(option.label.c_str(), static_cast<rapidjson::SizeType>(option.label.size()));
                        writer.EndObject();
                    }
                }
                writer.EndArray();
            }
            if (port.editor != EditorKind::Default)
            {
                writer.Key("editor");
                writer.String(decljson::wireName(port.editor));
            }
            if (!isDatasetField && port.tab != defaultTabForStage(stage))
            {
                writer.Key("tab");
                writer.String(decljson::wireName(port.tab));
            }
            if (!port.group.empty())
            {
                writer.Key("group");
                writer.String(port.group.c_str(), static_cast<rapidjson::SizeType>(port.group.size()));
            }
            if (port.optionsProvider != OptionsProvider::None)
            {
                writer.Key("options_provider");
                writer.String(decljson::wireName(port.optionsProvider));
            }
            if (port.step)
                writeTypedField(writer, "step", *port.step, port.type);
            if (port.decimals)
            {
                writer.Key("decimals");
                writer.Int(*port.decimals);
            }
            if (port.easyTouch)
            {
                writer.Key("easy_touch");
                writer.Bool(true);
            }
            if (!isDatasetField && stage == PortStage::Train && port.type.type == Type::TrainingSet)
            {
                if (port.maxRecords > 0)
                {
                    writer.Key("max_records");
                    writer.Int(port.maxRecords);
                }
                writePorts(writer, "fields", port.fields, PortStage::Train, true);
            }
        }
        if (port.image)
        {
            writer.Key("image");
            writeReference(writer, *port.image);
        }
        if (port.alignment)
        {
            writer.Key("alignment");
            writeReference(writer, *port.alignment);
        }
        if (port.sameGeometryAs)
        {
            writer.Key("same_geometry_as");
            writeReference(writer, *port.sameGeometryAs);
        }
        if (port.colorOrder != ColorOrder::Automatic)
        {
            writer.Key("color_order");
            writer.String(decljson::wireName(port.colorOrder));
        }
        if (port.imageVisible)
        {
            writer.Key("visible");
            writer.Bool(true);
        }
        writer.EndObject();
    }
    writer.EndArray();
}

} // namespace

ToolDeclaration readToolDeclaration(std::string_view json, std::string_view source)
{
    const auto prefix = source.empty() ? std::string{} : std::string(source) + ": ";
    try
    {
        const auto root = decljson::parse(json);
        if (root.kind != Kind::Object)
            throw ContractError("工具声明必须是 JSON 对象");
        fields(root,
               {"schema_version", "name_en", "name_zh", "version", "implementation", "visibility", "node_model",
                "train_params", "init_params", "inputs", "outputs"},
               "工具声明");
        if (decljson::integer(member(root, "schema_version", "工具声明"), "schema_version")
            != kToolDeclarationSchemaVersion)
            throw ContractError("工具声明 schema_version 不受支持");
        ToolDeclaration declaration;
        declaration.nameEn     = text(root, "name_en", "工具声明");
        declaration.nameZh     = text(root, "name_zh", "工具声明");
        declaration.version    = text(root, "version", "工具声明");
        readImplementation(root, declaration);
        declaration.visibility = optionalEnumeration<ToolVisibility>(root.find("visibility"), ToolVisibility::Normal,
                                                                     "visibility");
        declaration.nodeModel  = optionalEnumeration<NodeModel>(root.find("node_model"), NodeModel::Fixed, "node_model");
        declaration.trainParams = ports(root, PortStage::Train);
        declaration.initParams  = ports(root, PortStage::Init);
        declaration.inputs      = ports(root, PortStage::Inputs);
        declaration.outputs     = ports(root, PortStage::Outputs);
        return declaration;
    }
    catch (const std::exception &error)
    {
        throw ContractError(prefix + error.what());
    }
}

ToolDeclaration readToolDeclarationFile(const std::filesystem::path &path)
{
    if (path.extension() != ".json")
        throw ContractError("工具声明仅支持 JSON：" + path.string());
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        throw ContractError("无法读取工具声明：" + path.string());
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    const auto name = path.generic_u8string();
    return readToolDeclaration(buffer.str(),
                               std::string_view(reinterpret_cast<const char *>(name.data()), name.size()));
}

std::string writeToolDeclaration(const ToolDeclaration &declaration)
{
    rapidjson::StringBuffer buffer;
    decljson::Writer        writer(buffer);
    writer.StartObject();
    writer.Key("schema_version");
    writer.Int(kToolDeclarationSchemaVersion);
    writer.Key("name_en");
    writer.String(declaration.nameEn.c_str(), static_cast<rapidjson::SizeType>(declaration.nameEn.size()));
    writer.Key("name_zh");
    writer.String(declaration.nameZh.c_str(), static_cast<rapidjson::SizeType>(declaration.nameZh.size()));
    writer.Key("version");
    writer.String(declaration.version.c_str(), static_cast<rapidjson::SizeType>(declaration.version.size()));
    writer.Key("implementation");
    writer.StartObject();
    writer.Key("kind");
    writer.String(decljson::wireName(declaration.kind));
    switch (declaration.kind)
    {
    case ToolKind::Cpp:
        break;
    case ToolKind::Host:
        writer.Key("binding");
        writer.String(declaration.hostBinding.c_str(),
                      static_cast<rapidjson::SizeType>(declaration.hostBinding.size()));
        break;
    case ToolKind::PythonFunction:
    case ToolKind::PythonClass:
    {
        const auto package = declaration.entry.package.generic_u8string();
        const auto file    = declaration.entry.file.generic_u8string();
        writer.Key("package");
        writer.String(reinterpret_cast<const char *>(package.data()), static_cast<rapidjson::SizeType>(package.size()));
        writer.Key("file");
        writer.String(reinterpret_cast<const char *>(file.data()), static_cast<rapidjson::SizeType>(file.size()));
        writer.Key("symbol");
        writer.String(declaration.entry.symbol.c_str(),
                      static_cast<rapidjson::SizeType>(declaration.entry.symbol.size()));
        break;
    }
    }
    if (!declaration.resources.empty())
    {
        writer.Key("resources");
        writer.StartArray();
        for (const auto &resource : declaration.resources)
        {
            const auto value = resource.generic_u8string();
            writer.String(reinterpret_cast<const char *>(value.data()), static_cast<rapidjson::SizeType>(value.size()));
        }
        writer.EndArray();
    }
    writer.EndObject();
    if (declaration.visibility != ToolVisibility::Normal)
    {
        writer.Key("visibility");
        writer.String(decljson::wireName(declaration.visibility));
    }
    if (declaration.nodeModel != NodeModel::Fixed)
    {
        writer.Key("node_model");
        writer.String(decljson::wireName(declaration.nodeModel));
    }
    writePorts(writer, "train_params", declaration.trainParams, PortStage::Train, false);
    writePorts(writer, "init_params", declaration.initParams, PortStage::Init, false);
    writePorts(writer, "inputs", declaration.inputs, PortStage::Inputs, false);
    writePorts(writer, "outputs", declaration.outputs, PortStage::Outputs, false);
    writer.EndObject();
    return std::string(buffer.GetString(), buffer.GetSize()) + "\n";
}

} // namespace visionrt
