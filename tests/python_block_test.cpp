// Tests of the plugin, loaded with the same loader as the simulator. Each test runs
// in its own process, because a process can only hold one Python version:
//
//   python_block_test TEST PLUGIN_DIR SCRIPTS_DIR VERSION [ARGUMENT]

#include <dlfcn.h>

#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <PySysLinkBase/BlockEventsHandler.h>
#include <PySysLinkBase/BlockTypeSupportPluginLoader.h>
#include <PySysLinkBase/ModelParser.h>
#include <PySysLinkBase/PortsAndSignalValues/SignalValue.h>
#include <PySysLinkBase/SpdlogManager.h>

using namespace PySysLinkBase;
using Configuration = std::map<std::string, ConfigurationValue>;
using Strings = std::vector<std::string>;
using Block = std::shared_ptr<ISimulationBlock>;

namespace
{
    std::string pluginDirectory;
    std::string scriptsDirectory;
    std::string version;
    std::string argument;

    [[noreturn]] void Fail(const std::string& message)
    {
        throw std::logic_error("TEST FAILED: " + message);
    }

    void Check(bool condition, const std::string& message)
    {
        if (!condition)
        {
            Fail(message);
        }
    }

    using Factories = std::map<std::string, std::shared_ptr<IBlockFactory>>;

    Factories LoadPlugin(const Configuration& options = {})
    {
        BlockTypeSupportPluginLoader loader;
        auto factories = loader.LoadPlugins(pluginDirectory, options);
        Check(factories.count("BasicPython") == 1, "BasicPython is not registered");
        return factories;
    }

    Strings PortTypes(const Strings& types)
    {
        Strings result;
        for (const auto& type : types)
        {
            result.push_back("FullySupportedSignalValue." + type);
        }
        return result;
    }

    Configuration BlockConfiguration(
        const std::string& entryPoint,
        const Strings& inputs,
        const Strings& outputs,
        const Configuration& overrides = {})
    {
        Configuration configuration{
            {"Id", std::string("id")},
            {"Name", std::string("test block")},
            {"InputPortNumber", static_cast<int>(inputs.size())},
            {"InputPortTypes", PortTypes(inputs)},
            {"OutputPortNumber", static_cast<int>(outputs.size())},
            {"OutputPortTypes", PortTypes(outputs)},
            {"PythonFilePath", scriptsDirectory + "/blocks.py"},
            {"EntryPoint", entryPoint},
            {"SampleTime", 0.5},
            {"PythonVersion", version}};
        for (const auto& [key, value] : overrides)
        {
            configuration[key] = value;
        }
        return configuration;
    }

    Block Create(
        const Factories& factories,
        const std::string& entryPoint,
        const Strings& inputs,
        const Strings& outputs,
        const Configuration& overrides = {})
    {
        return factories.at("BasicPython")->CreateBlock(
            BlockConfiguration(entryPoint, inputs, outputs, overrides), nullptr);
    }

    void Compute(const Block& block, double time = 0.0, bool isMinorStep = false)
    {
        block->ComputeOutputsOfBlock(block->GetSampleTime(), time, isMinorStep);
    }

    template <typename T>
    void SetInput(const Block& block, int index, const T& value)
    {
        block->GetInputPorts()[index]->SetValue(std::make_shared<SignalValue<T>>(value));
    }

    template <typename T>
    T Output(const Block& block, int index = 0)
    {
        return block->GetOutputPorts()[index]->GetValue()->TryCastToTyped<T>()->GetPayload();
    }

    template <typename T>
    void CheckOutput(const Block& block, int index, const T& expected)
    {
        const T actual = Output<T>(block, index);
        if constexpr (!std::is_arithmetic_v<T> && !std::is_same_v<T, std::string> &&
                      !std::is_same_v<T, std::complex<double>>)
        {
            Check(actual.rows() == expected.rows() && actual.cols() == expected.cols(),
                  "wrong size in output " + std::to_string(index));
        }
        Check(actual == expected, "wrong value in output " + std::to_string(index));
    }

    void CheckText(const std::string& actual, const std::string& expected)
    {
        Check(actual == expected, "expected '" + expected + "', got '" + actual + "'");
    }

    // Runs the action, which must fail with an error that contains every text.
    void CheckError(const std::function<void()>& action, const Strings& texts)
    {
        std::string message;
        try
        {
            action();
        }
        catch (const std::exception& error)
        {
            message = error.what();
        }
        Check(!message.empty(), "expected an error containing '" + texts.front() + "'");
        for (const auto& text : texts)
        {
            Check(message.find(text) != std::string::npos, "'" + text + "' is not in the error:\n" + message);
        }
    }

    void CheckVersion(const Factories& factories, const std::string& expected, const Configuration& overrides = {})
    {
        const auto block = Create(factories, "version", {}, {"string"}, overrides);
        Compute(block);
        CheckText(Output<std::string>(block), expected);
    }

    void TestValues()
    {
        Check(!dlsym(RTLD_DEFAULT, "Py_IsInitialized"), "libpython is loaded before it is needed");
        const auto factories = LoadPlugin();
        Check(!dlsym(RTLD_DEFAULT, "Py_IsInitialized"), "loading the plugin loads libpython");
        CheckVersion(factories, version);

        const auto extensions = Create(factories, "c_extensions", {}, {"double"});
        Compute(extensions);
        CheckOutput(extensions, 0, 4.0);

        const Strings types{"int", "double", "bool", "complex_double", "string"};
        const auto scalars = Create(factories, "scalars", types, types);
        const std::string text = std::string("a\u00f1o \u65e5\u672c \U0001F600 null:") + '\0' + "end";
        for (const int integer : {0, -5, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()})
        {
            SetInput(scalars, 0, integer);
            SetInput(scalars, 1, -1.0); // also the error value of PyFloat_AsDouble
            SetInput(scalars, 2, integer != 0);
            SetInput(scalars, 3, std::complex<double>(1.5, -2.5));
            SetInput(scalars, 4, text);
            Compute(scalars);
            CheckOutput(scalars, 0, integer);
            CheckOutput(scalars, 1, -1.0);
            CheckOutput(scalars, 2, integer != 0);
            CheckOutput(scalars, 3, std::complex<double>(1.5, -2.5));
            CheckOutput(scalars, 4, text);
        }

        const auto special = Create(factories, "identity", {"double", "double"}, {"double", "double"});
        SetInput(special, 0, std::numeric_limits<double>::infinity());
        SetInput(special, 1, std::numeric_limits<double>::quiet_NaN());
        Compute(special);
        Check(std::isinf(Output<double>(special, 0)) && std::isnan(Output<double>(special, 1)), "inf/nan");
    }

    void TestEntryPoints()
    {
        const auto factories = LoadPlugin();

        const auto arguments = Create(factories, "call_arguments", {}, {"string"});
        Compute(arguments, 1.5, true);
        CheckText(Output<std::string>(arguments), "(0.5, 1.5, True)");
        arguments->ComputeOutputsOfBlock(
            std::make_shared<SampleTime>(SampleTimeType::continuous, 0), 2.0, false);
        CheckText(Output<std::string>(arguments), "(None, 2.0, False)");

        const auto list = Create(factories, "list_output", {}, {"int", "double"});
        Compute(list);
        CheckOutput(list, 0, 1);
        CheckOutput(list, 1, 2.5);

        const auto sink = Create(factories, "no_outputs", {"int"}, {});
        SetInput(sink, 0, 1);
        Compute(sink);

        // Two blocks with the same class keep separate state and parameters.
        const auto first = Create(factories, "Counter", {}, {"int"}, {{"Parameters", std::string(R"({"step": 1})")}});
        const auto second = Create(factories, "Counter", {}, {"int"}, {{"Parameters", std::string(R"({"step": 10})")}});
        Compute(first);
        Compute(first);
        Compute(second);
        CheckOutput(first, 0, 2);
        CheckOutput(second, 0, 10);

        const auto parameters = Create(factories, "Parameters", {}, {"string"},
            {{"Parameters", std::string(R"({"a": [1, 2.5], "c": {"__complex__": [1.0, 2.0]}, "s": "\u00f1"})")}});
        Compute(parameters);
        CheckText(Output<std::string>(parameters), "{'a': [1, 2.5], 'c': (1+2j), 's': '\u00f1'}");

        const auto sameName1 = Create(factories, "name", {}, {"string"},
            {{"PythonFilePath", scriptsDirectory + "/same_name.py"}});
        const auto sameName2 = Create(factories, "name", {}, {"string"},
            {{"PythonFilePath", scriptsDirectory + "/other/same_name.py"}});
        Compute(sameName1);
        Compute(sameName2);
        CheckText(Output<std::string>(sameName1), "first");
        CheckText(Output<std::string>(sameName2), "second");

        const auto helper = Create(factories, "use_helper", {}, {"string"});
        Compute(helper);
        CheckText(Output<std::string>(helper), "helper");

        const auto inherited = Create(factories, "version", {}, {"string"}, {{"SampleTime", -1.0}});
        Check(inherited->GetSampleTime()->GetSampleTimeType() == SampleTimeType::inherited, "inherited sample time");
        Check(inherited->GetSampleTime()->GetSupportedSampleTimeTypesForInheritance().size() == 2,
              "supported sample times");
        Check(first->GetSampleTime()->GetDiscreteSampleTime() == 0.5, "discrete sample time");
        const auto directFeedthrough = Create(factories, "identity", {"int"}, {"int"});
        Check(directFeedthrough->GetInputPorts()[0]->HasDirectFeedthrough(), "direct feedthrough");
    }

    std::vector<double> ZeroCrossings(const Block& block, double time = 0.0)
    {
        std::vector<double> values;
        for (const auto& event : block->GetEvents(std::make_shared<SampleTime>(SampleTimeType::continuous, 0), time, {}))
        {
            values.push_back(event.first);
        }
        return values;
    }

    void TestZeroCrossings()
    {
        using Values = std::vector<double>;
        const auto factories = LoadPlugin();

        const auto method = Create(factories, "Saturation", {"double"}, {"double"},
            {{"Parameters", std::string(R"({"limits": [-1, 2]})")}});
        SetInput(method, 0, 1.5);
        Check(ZeroCrossings(method) == Values{2.5, -0.5}, "method of a class");
        SetInput(method, 0, 3.0); // uses the current inputs, without computing the outputs
        Check(ZeroCrossings(method) == Values{4.0, 1.0}, "inputs of the block");

        const auto function = Create(factories, "compute_outputs", {"double"}, {"double"},
            {{"PythonFilePath", scriptsDirectory + "/zero_crossings.py"}});
        SetInput(function, 0, 3.0);
        Check(ZeroCrossings(function, 2.0) == Values{1.0}, "function of the file");

        const auto none = Create(factories, "identity", {"double"}, {"double"});
        Check(ZeroCrossings(none).empty(), "block without zero crossings");

        const auto returning = [&](const std::string& expression) {
            return Create(factories, "CrossingResult", {}, {"int"},
                {{"Parameters", R"({"result": ")" + expression + R"("})"}});
        };
        Check(ZeroCrossings(returning("()")).empty(), "empty result");
        Check(ZeroCrossings(returning("(x for x in (1, -2.5))")) == Values{1.0, -2.5}, "iterator");
        const auto error = [&](const std::string& expression, Strings texts) {
            texts.push_back("Python block 'test block' at time 1.5");
            CheckError([&] { ZeroCrossings(returning(expression), 1.5); }, texts);
        };
        error("None", {"Zero crossing 0: expected double, got NoneType"});
        error("(1, 'a')", {"Zero crossing 1: expected double, got str"});
        error("(1, 2 > 1)", {"got bool", "u - 1 instead of u > 1"});
        error("1 / 0", {"ZeroDivisionError", "in zero_crossings"});
        CheckError([&] { Create(factories, "CrossingsNotCallable", {}, {"int"}); }, {"is not a function"});
    }

    void TestScriptErrors()
    {
        const auto factories = LoadPlugin();
        const auto creationError = [&](const std::string& entryPoint, const Configuration& overrides, Strings texts) {
            texts.push_back("Python block 'test block'");
            CheckError([&] { Create(factories, entryPoint, {}, {"int"}, overrides); }, texts);
        };
        creationError("version", {{"PythonFilePath", std::string("/missing.py")}}, {"Python file not found: /missing.py"});
        creationError("broken", {{"PythonFilePath", scriptsDirectory + "/syntax_error.py"}},
                      {"SyntaxError", "syntax_error.py", "line 1"});
        creationError("missing", {}, {"'missing' is not defined"});
        creationError("NOT_CALLABLE", {}, {"neither a function nor a class"});
        creationError("NoCompute", {}, {"has no compute_outputs method"});
        creationError("FailingInit", {}, {"KeyError: 'missing'", "blocks.py", "parameters[\"missing\"]"});
        creationError("version", {{"Parameters", std::string(R"({"a": 1})")}}, {"cannot receive Parameters"});
        creationError("Counter", {{"Parameters", std::string("{")}}, {"not valid JSON"});
        creationError("Counter", {{"Parameters", std::string("[1]")}}, {"must be a dictionary"});
        creationError("version", {{"SampleTime", 0.0}}, {"SampleTime must be"});

        const auto computeError = [&](const std::string& entryPoint, const Strings& outputs, Strings texts) {
            const auto block = Create(factories, entryPoint, {}, outputs);
            texts.push_back("Python block 'test block' at time 1.5");
            CheckError([&] { Compute(block, 1.5); }, texts);
        };
        computeError("raises", {"int"}, {"ValueError: block failure", "blocks.py", "in raises"});
        computeError("exits", {"int"}, {"SystemExit: 3"});
        computeError("returns_none", {"double"}, {"Output 0: expected double, got NoneType"});
        computeError("returns_none", {"int", "int"}, {"2 outputs", "tuple"});
        computeError("returns_three", {"int", "int"}, {"2 outputs", "returned 3"});
        computeError("returns_float", {"int"}, {"Output 0: expected int, got float"});
        computeError("returns_float", {"bool"}, {"expected bool, got float"});
        computeError("returns_float", {"string"}, {"expected string, got float"});
        computeError("returns_text", {"double"}, {"expected double, got str"});
        computeError("returns_text", {"complex_double"}, {"expected complex_double, got str"});
        computeError("returns_huge", {"int"}, {"does not fit in 32 bits"});

        CheckVersion(factories, version); // still usable after the errors
    }

    void TestMatrices() // argument: environment with NumPy
    {
        const auto factories = LoadPlugin({{"BasicPythonSupport/pythonEnvironment", argument}});
        const Configuration script{{"PythonFilePath", scriptsDirectory + "/matrices.py"}};

        DoubleMatrix matrix(2, 3);
        matrix << 1, 2, 3, 4, 5, 6;
        const auto layout = Create(factories, "double_layout", {"matrix<double>"}, {"matrix<double>"}, script);
        SetInput(layout, 0, matrix);
        Compute(layout);
        DoubleMatrix expected = matrix.transpose();
        expected(0, 0) = 10;
        CheckOutput(layout, 0, expected);

        const Strings types{"matrix<int>", "matrix<double>", "matrix<bool>", "matrix<complex_double>"};
        const auto all = Create(factories, "all_types", types, types, script);
        for (const auto& [rows, columns] : std::vector<std::pair<int, int>>{{2, 3}, {1, 1}, {0, 0}, {0, 3}, {2, 0}})
        {
            const IntMatrix integers = IntMatrix::Random(rows, columns);
            const DoubleMatrix doubles = DoubleMatrix::Random(rows, columns);
            const BoolMatrix booleans = doubles.array() > 0.0;
            const ComplexMatrix complexes = ComplexMatrix::Random(rows, columns);
            SetInput(all, 0, integers);
            SetInput(all, 1, doubles);
            SetInput(all, 2, booleans);
            SetInput(all, 3, complexes);
            Compute(all);
            CheckOutput(all, 0, integers);
            CheckOutput(all, 1, doubles);
            CheckOutput(all, 2, booleans);
            CheckOutput(all, 3, complexes);
        }

        const auto nested = Create(factories, "nested_list", {}, {"matrix<double>"}, script);
        Compute(nested);
        CheckOutput(nested, 0, matrix);

        const auto scalars = Create(
            factories, "numpy_scalars", {}, {"int", "double", "bool", "complex_double", "string"}, script);
        Compute(scalars);
        CheckOutput(scalars, 0, 7);
        CheckOutput(scalars, 1, 1.5);
        CheckOutput(scalars, 2, true);
        CheckOutput(scalars, 3, std::complex<double>(1, 2));
        CheckOutput(scalars, 4, std::string("text"));

        const auto crossings = Create(factories, "Crossings", {"matrix<double>"}, {}, script);
        SetInput(crossings, 0, matrix);
        Check(ZeroCrossings(crossings) == std::vector<double>{-1, 0, 1, 2, 3, 4}, "zero crossings of a matrix");

        const auto error = [&](const std::string& entryPoint, const std::string& type, const std::string& text) {
            const auto block = Create(factories, entryPoint, {}, {type}, script);
            CheckError([&] { Compute(block); }, {text});
        };
        error("one_dimension", "matrix<double>", "expected a matrix with 2 dimensions, got 1");
        error("floats", "matrix<int>", "cannot convert a matrix of float64 to int32");
        error("huge", "matrix<int>", "do not fit in int32");
    }

    void TestEnvironment() // argument: environment without NumPy, with marker modules
    {
        const auto factories = LoadPlugin();
        // The version comes from the environment.
        const Configuration selection{{"PythonEnvironment", argument}, {"PythonVersion", std::string("default")}};
        CheckVersion(factories, version, selection);
        const auto block = Create(factories, "environment", {}, {"int", "string", "bool"}, selection);
        Compute(block);
        CheckOutput(block, 0, 42);
        CheckText(Output<std::string>(block, 1), argument);
        CheckOutput(block, 2, false);
        CheckError([&] { Create(factories, "identity", {"matrix<double>"}, {}, selection); },
                   {"NumPy", "not installed for Python " + version});
    }

    void TestVersionFromOptions()
    {
        const auto factories = LoadPlugin({{"BasicPythonSupport/pythonVersion", version}});
        CheckVersion(factories, version, {{"PythonVersion", std::string("default")}});
        CheckVersion(factories, version);
        CheckError([&] { CheckVersion(factories, "", {{"PythonVersion", std::string("3.99")}}); },
                   {"The block selects Python 3.99", "options select Python " + version});
    }

    void TestNewestVersion() // version: the newest one installed
    {
        const auto factories = LoadPlugin();
        const Configuration byDefault{{"PythonVersion", std::string("default")}};
        CheckVersion(factories, version, byDefault);
        CheckVersion(factories, version, byDefault);
    }

    void TestVersionConflict() // argument: another version
    {
        const auto factories = LoadPlugin();
        CheckVersion(factories, version);
        CheckError([&] { CheckVersion(factories, "", {{"PythonVersion", argument}}); },
                   {"needs Python " + argument, "already using Python " + version, "BasicPythonSupport/pythonVersion"});
        // Blocks without a version use the loaded one.
        CheckVersion(factories, version, {{"PythonVersion", std::string("default")}});
    }

    void TestInvalidSelection() // argument: environment of another version
    {
        const auto factories = LoadPlugin();
        const auto error = [&](const Configuration& overrides, const Strings& texts) {
            CheckError([&] { CheckVersion(factories, "", overrides); }, texts);
        };
        error({{"PythonVersion", std::string("3.99")}}, {"Python 3.99 is not available", "libpython3.99.so.1.0"});
        error({{"PythonVersion", std::string("3.10")}}, {"3.10 is not supported", "minimum version is 3.11"});
        error({{"PythonVersion", std::string("latest")}}, {"Invalid Python version 'latest'"});
        error({{"PythonEnvironment", std::string("/missing")}}, {"Python environment not found: /missing"});
        error({{"PythonEnvironment", scriptsDirectory}}, {"Not a Python environment"});
        error({{"PythonEnvironment", argument}}, {"Python " + version + " is selected, but the environment"});
        CheckVersion(factories, version); // nothing was loaded by the failed attempts
        error({{"PythonVersion", std::string("default")}, {"PythonEnvironment", argument}}, {"already using Python"});
    }

    void TestRunningInterpreter()
    {
        void* library = dlopen(("libpython" + version + ".so.1.0").c_str(), RTLD_NOW | RTLD_GLOBAL);
        Check(library, "cannot load libpython");
        reinterpret_cast<void (*)(int)>(dlsym(library, "Py_InitializeEx"))(0);
        const auto factories = LoadPlugin();
        CheckError([&] { CheckVersion(factories, "", {{"PythonVersion", std::string("3.99")}}); },
                   {"runs inside a Python " + version});
        CheckVersion(factories, version, {{"PythonVersion", std::string("default")}});
        CheckVersion(factories, version);
    }

    void TestPrint() // CTest checks that the printed text arrives through its pipe
    {
        const auto block = Create(LoadPlugin(), "prints", {}, {});
        Compute(block);
    }

    void TestModel() // argument: low-level model with one block that doubles its input
    {
        const auto model = ModelParser::ParseFromYaml(
            argument, LoadPlugin(), std::make_shared<BlockEventsHandler>());
        const auto block = model->simulationBlocks.at(0);
        SetInput(block, 0, 21.0);
        Compute(block);
        CheckOutput(block, 0, 42.0);
        std::cout << "model computed" << std::endl;
    }
}

int main(int argc, char** argv)
{
    const std::map<std::string, void (*)()> tests{
        {"values", TestValues},
        {"entry_points", TestEntryPoints},
        {"zero_crossings", TestZeroCrossings},
        {"script_errors", TestScriptErrors},
        {"matrices", TestMatrices},
        {"environment", TestEnvironment},
        {"version_from_options", TestVersionFromOptions},
        {"newest_version", TestNewestVersion},
        {"version_conflict", TestVersionConflict},
        {"invalid_selection", TestInvalidSelection},
        {"running_interpreter", TestRunningInterpreter},
        {"print", TestPrint},
        {"model", TestModel}};

    if (argc < 5 || tests.count(argv[1]) == 0)
    {
        std::cerr << "Usage: python_block_test TEST PLUGIN_DIR SCRIPTS_DIR VERSION [ARGUMENT]\n";
        return 2;
    }
    pluginDirectory = argv[2];
    scriptsDirectory = argv[3];
    version = argv[4];
    argument = argc > 5 ? argv[5] : "";

    SpdlogManager::ConfigureDefaultLogger();
    try
    {
        tests.at(argv[1])();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << std::endl;
        return 1;
    }
    return 0;
}
