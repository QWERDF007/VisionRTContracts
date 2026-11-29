#include "visionrt/contracts/DeclarationJson.h"

#include <cstdlib>
#include <iostream>
#include <string>

using namespace visionrt;

namespace {

void require(bool condition, const std::string &message)
{
    if (!condition)
    {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

template<class Callable>
void rejects(Callable callable, const std::string &needle)
{
    try
    {
        callable();
    }
    catch (const ContractError &error)
    {
        if (std::string(error.what()).find(needle) == std::string::npos)
        {
            std::cerr << "diagnostic does not name '" << needle << "': " << error.what() << '\n';
            std::exit(1);
        }
        return;
    }
    std::cerr << "expected rejection naming '" << needle << "'\n";
    std::exit(1);
}

const char *kOrdinaryTool = R"({
  "schema_version": 5,
  "name_en": "test.ordinary",
  "name_zh": "普通工具",
  "version": "1.0.0",
  "implementation": { "kind": "cpp" },
  "visibility": "internal",
  "node_model": "select",
  "init_params": [
    { "id": 1, "name_zh": "源流程", "type": "string" }
  ],
  "inputs": [
    { "id": 1, "name_zh": "阈值", "type": "int",
      "default": 2147483647,
      "min": 0, "max": 2147483647, "options": [1, 2],
      "editor": "number", "tab": "detection", "group": "检测", "step": 1, "decimals": 2 },
    { "id": 2, "name_zh": "输入图像", "type": "image",
      "visible": true, "color_order": "bgr" },
    { "id": 3, "name_zh": "搜索区域", "type": "rectangle",
      "min": 1, "easy_touch": true, "image": "inputs.2" }
  ],
  "outputs": [
    { "id": 2, "name_zh": "输出图像", "type": "image",
      "same_geometry_as": "inputs.2",
      "visible": true, "color_order": "bgr" },
    { "id": 3, "name_zh": "接收数据",
      "type_from": { "flow": "init.1", "node": "init.2", "port": "init.3" } }
  ]
})";

} // namespace

int main()
try
{
    const auto trainable = readToolDeclaration(R"({
      "schema_version": 5,
      "name_en": "trainable",
      "name_zh": "训练工具",
      "version": "1.0.0",
      "implementation": { "kind": "cpp" },
      "train_params": [
        {
          "id": 1,
          "name_zh": "训练样本",
          "type": "training_set",
          "max_records": 1,
          "fields": [
            { "id": 1, "name_zh": "搜索区域", "type": "rectangle", "min": 1, "easy_touch": true }
          ]
        },
        { "id": 2, "name_zh": "对比度", "type": "double", "default": 30, "min": 0, "max": 1024 }
      ],
      "outputs": [
        { "id": 2, "name_zh": "对齐数据", "type": "double[][]" }
      ]
    })");
    require(trainable.trainable(), "trainable tool detected from train_params");
    require(trainable.trainParams.size() == 2 && trainable.trainParams[0].maxRecords == 1
                && trainable.trainParams[0].fields.size() == 1 && trainable.trainParams[0].fields[0].easyTouch
                && trainable.trainParams[0].fields[0].minRegions == 1,
            "training_set fields and easy_touch round trip");
    require(trainable.outputs[0].type == (TypeSpec{Type::Array, DType::Double, 2}), "bracket array type parsed");
    const auto trainableJson = writeToolDeclaration(trainable);
    require(trainableJson.find("train_params") != std::string::npos
                && trainableJson.find("double[][]") != std::string::npos
                && trainableJson.find("easy_touch") != std::string::npos
                && trainableJson.find("produced_by") == std::string::npos
                && trainableJson.find("constraints") == std::string::npos,
            "flat v5 declaration emitted cleanly");
    require(writeToolDeclaration(readToolDeclaration(trainableJson)) == trainableJson, "v5 rewrite is stable");

    const auto declaration = readToolDeclaration(kOrdinaryTool, "普通工具.json");
    require(declaration.nameEn == "test.ordinary" && declaration.nameZh == "普通工具", "identity");
    require(declaration.visibility == ToolVisibility::Internal, "visibility code");
    require(declaration.nodeModel == NodeModel::Select, "node model code");
    require(declaration.inputs.size() == 3 && declaration.outputs.size() == 2, "port counts");

    const auto &threshold = declaration.inputs[0];
    require(std::get<std::int32_t>(threshold.defaultValue) == 2147483647, "exact int32 default");
    require(threshold.editor == EditorKind::Number && threshold.tab == ParameterTab::Detection, "ui codes");
    require(threshold.group == "检测" && threshold.step && threshold.decimals.value_or(-1) == 2, "ui extras");
    require(threshold.minimum && threshold.maximum && threshold.options.size() == 2, "flat bounds");
    require(declaration.inputs[2].minRegions == 1 && declaration.inputs[2].easyTouch
                && declaration.inputs[2].image == (PortRef{PortStage::Inputs, 2}),
            "shape flat min and easy_touch");

    const auto &derived = declaration.outputs[1];
    require(derived.typeFrom && derived.typeFrom->nodeParameter == (PortRef{PortStage::Init, 2}), "type_from");

    const auto written  = writeToolDeclaration(declaration);
    const auto restored = readToolDeclaration(written, "回写.json");
    require(restored.nameZh == declaration.nameZh && restored.inputs.size() == declaration.inputs.size(), "reopen");
    require(std::get<std::int32_t>(restored.inputs[0].defaultValue) == 2147483647, "exact int32 after rewrite");
    require(restored.outputs[1].typeFrom && restored.outputs[1].typeFrom->flowParameter == (PortRef{PortStage::Init, 1}),
            "type_from after rewrite");
    require(writeToolDeclaration(restored) == written, "rewrite is stable");

    // Bracket array syntax round-trips exact int32 elements.
    const auto arrayTool = readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"inputs":[{"id":1,"name_zh":"序列","type":"int[]",
        "default":[-2147483648,2147483647]}]})");
    {
        const auto &elements = std::get<Array>(arrayTool.inputs[0].defaultValue).elements<std::int32_t>();
        require(elements[0] == -2147483648 && elements[1] == 2147483647, "exact int32 elements");
        const auto  reopened = readToolDeclaration(writeToolDeclaration(arrayTool), "数组.json");
        const auto &again    = std::get<Array>(reopened.inputs[0].defaultValue).elements<std::int32_t>();
        require(again[0] == -2147483648 && again[1] == 2147483647, "exact int32 elements after rewrite");
    }

    // Reserved ports (inputs.0, outputs.0/1, train_params.0) belong to the host.
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"outputs":[{"id":0,"name_zh":"状态码","type":"int"}]})");
        },
        "宿主公共端口");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"inputs":[{"id":0,"name_zh":"状态","type":"int"}]})");
        },
        "宿主公共端口");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"train_params":[{"id":0,"name_zh":"模型路径","type":"string"}]})");
        },
        "宿主公共端口");

    // Reject decimals in integer positions and int32 overflow.
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"inputs":[{"id":1,"name_zh":"x","type":"int","default":1.0}]})");
        },
        "必须是整数");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"inputs":[{"id":1,"name_zh":"x","type":"int","default":2147483648}]})");
        },
        "int32");

    // Reject legacy v4 wrappers, object array types, legacy scalar/dtype spellings, and produced_by.
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":4,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"}})");
        },
        "schema_version");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"inputs":[{"id":1,"name_zh":"x","type":"float"}]})");
        },
        "未知类型名称");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"inputs":[{"id":1,"name_zh":"x","type":{"type":"array","dtype":"double","rank":2}}]})");
        },
        "类型必须是字符串");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"inputs":[{"id":1,"name_zh":"x","type":"int","constraints":{"min":0}}]})");
        },
        "未知字段");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"outputs":[{"id":2,"name_zh":"x","type":"int","produced_by":"execute"}]})");
        },
        "未知字段");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"training":{"datasets":[]}})");
        },
        "未知字段");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_en":"b","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"}})");
        },
        "重复字段");
    rejects(
        []
        {
            readToolDeclaration(R"({"schema_version":5,"name_en":"a","name_zh":"b","version":"1",
        "implementation":{"kind":"cpp"},"inputs":[{"id":1,"name_zh":"区域","type":"rectangle","image":"inputs.-1"}]})");
        },
        "端口引用编号超出范围");

    auto trainer = readToolDeclaration(
        R"({"schema_version":5,"name_en":"trainer","name_zh":"训练器","version":"1","implementation":{"kind":"cpp"},"train_params":[{"id":1,"name_zh":"训练集","type":"training_set"}]})");
    trainer.trainParams[0].defaultValue = defaultValue(trainer.trainParams[0].type);
    require(std::get<DataRef<TrainingSet>>(trainer.trainParams[0].defaultValue).get().records.empty(),
            "a training set has an ordinary empty default");
    require(isMissing(readToolDeclaration(writeToolDeclaration(trainer)).trainParams[0].defaultValue),
            "an implicit type default stays omitted in the author declaration");

    std::cout << "v5 declaration read/write round-trip verified\n";
    return 0;
}
catch (const std::exception &error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
