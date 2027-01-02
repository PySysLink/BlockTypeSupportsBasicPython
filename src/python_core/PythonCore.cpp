#include "PythonObject.h"

#include <cstdlib>
#include <optional>

#ifdef _WIN32
#include <filesystem>
#endif

#include "../PythonCoreApi.h"
#include "PythonSupportCode.h"
#include "SignalConversions.h"

namespace BlockTypeSupports::BasicPythonSupport
{
    namespace
    {
        // Module that runs PythonSupportCode. Lives until the process ends.
        PyObject* supportModule = nullptr;

        PythonObject SupportFunction(const char* name)
        {
            return CheckNew(PyObject_GetAttrString(supportModule, name));
        }

        void CreateSupportModule()
        {
            auto module = CheckNew(PyModule_New("_pysyslink_python_support"));
            PyObject* globals = PyModule_GetDict(module.Get()); // borrowed
            const auto builtins = CheckNew(PyImport_ImportModule("builtins"));
            CheckStatus(PyDict_SetItemString(globals, "__builtins__", builtins.Get()));
            const auto code = CheckNew(Py_CompileString(PythonSupportCode, PythonSupportFileName, Py_file_input));
            CheckNew(PyEval_EvalCode(code.Get(), globals, globals));
            supportModule = module.Release();
        }

#ifdef _WIN32
        // Python reads the variables in wide characters
        using EnvironmentText = std::wstring;

        const wchar_t* GetPythonHome() { return _wgetenv(L"PYTHONHOME"); }
        void SetPythonHome(const std::wstring& home) { _wputenv_s(L"PYTHONHOME", home.c_str()); }
        void UnsetPythonHome() { _wputenv_s(L"PYTHONHOME", L""); }
        std::wstring ToEnvironmentText(const std::string& path) { return std::filesystem::u8path(path).wstring(); }
#else
        using EnvironmentText = std::string;

        const char* GetPythonHome() { return std::getenv("PYTHONHOME"); }
        void SetPythonHome(const std::string& home) { setenv("PYTHONHOME", home.c_str(), 1); }
        void UnsetPythonHome() { unsetenv("PYTHONHOME"); }
        std::string ToEnvironmentText(const std::string& path) { return path; }
#endif

        class PythonHomeOverride
        {
        public:
            explicit PythonHomeOverride(const std::string& home) : active(!home.empty())
            {
                if (active)
                {
                    const auto* value = GetPythonHome();
                    previous = value ? std::optional<EnvironmentText>(value) : std::nullopt;
                    SetPythonHome(ToEnvironmentText(home));
                }
            }
            ~PythonHomeOverride()
            {
                if (active && previous)
                    SetPythonHome(*previous);
                else if (active)
                    UnsetPythonHome();
            }

        private:
            bool active;
            std::optional<EnvironmentText> previous;
        };

        class PythonBlock : public IPythonBlock
        {
        public:
            explicit PythonBlock(const PythonBlockDefinition& definition)
            {
                GilLock lock;
                for (const auto* types : {&definition.inputTypes, &definition.outputTypes})
                {
                    for (const auto& type : *types)
                    {
                        if (type.rfind("matrix<", 0) == 0 && !makeMatrix)
                        {
                            CheckNew(PyObject_CallFunctionObjArgs(SupportFunction("require_numpy").Get(), nullptr));
                            makeMatrix = SupportFunction("make_matrix");
                            readMatrix = SupportFunction("read_matrix");
                        }
                    }
                }
                const auto functions = CheckNew(PyObject_CallFunction(
                    SupportFunction("load_block").Get(), "sss", definition.filePath.c_str(),
                    definition.entryPoint.c_str(), definition.parameters.c_str()));
                compute = CheckNew(PySequence_GetItem(functions.Get(), 0));
                zeroCrossings = CheckNew(PySequence_GetItem(functions.Get(), 1));
                hasZeroCrossings = zeroCrossings.Get() != Py_None;
                zeroCrossingValues = SupportFunction("zero_crossing_values");
            }

            ~PythonBlock() override
            {
                GilLock lock;
                compute = PythonObject();
                zeroCrossings = PythonObject();
                zeroCrossingValues = PythonObject();
                makeMatrix = PythonObject();
                readMatrix = PythonObject();
            }

            void ComputeOutputs(
                std::optional<double> sampleTime,
                double currentTime,
                bool isMinorStep,
                const std::vector<SignalValue>& inputs,
                std::vector<SignalValue>& outputs) override
            {
                GilLock lock;
                const MatrixFunctions matrixFunctions{makeMatrix.Get(), readMatrix.Get()};

                const auto arguments = Arguments(sampleTime, currentTime, isMinorStep, inputs, matrixFunctions);
                const auto result = CheckNew(PyObject_CallObject(compute.Get(), arguments.Get()));
                ReadOutputs(result.Get(), matrixFunctions, outputs);
            }

            bool HasZeroCrossings() const override { return hasZeroCrossings; }

            std::vector<double> ComputeZeroCrossings(
                std::optional<double> sampleTime,
                double currentTime,
                const std::vector<SignalValue>& inputs) override
            {
                GilLock lock;
                const MatrixFunctions matrixFunctions{makeMatrix.Get(), readMatrix.Get()};
                const auto arguments = Arguments(sampleTime, currentTime, std::nullopt, inputs, matrixFunctions);
                const auto result = CheckNew(PyObject_CallObject(zeroCrossings.Get(), arguments.Get()));
                const auto values = CheckNew(
                    PyObject_CallFunctionObjArgs(zeroCrossingValues.Get(), result.Get(), nullptr));

                std::vector<double> crossings;
                const Py_ssize_t count = PySequence_Size(values.Get());
                for (Py_ssize_t i = 0; i < count; ++i)
                {
                    const auto item = CheckNew(PySequence_GetItem(values.Get(), i));
                    SignalValue crossing{0.0};
                    try
                    {
                        FromPython(item.Get(), matrixFunctions, crossing);
                    }
                    catch (const std::exception& error)
                    {
                        throw std::runtime_error("Zero crossing " + std::to_string(i) + ": " + error.what());
                    }
                    crossings.push_back(std::get<double>(crossing));
                }
                return crossings;
            }

        private:
            PythonObject compute;
            PythonObject zeroCrossings; // None if the block does not define it
            bool hasZeroCrossings = false;
            PythonObject zeroCrossingValues;
            PythonObject makeMatrix;
            PythonObject readMatrix;

            // isMinorStep is only an argument of compute_outputs.
            static PythonObject Arguments(
                std::optional<double> sampleTime,
                double currentTime,
                std::optional<bool> isMinorStep,
                const std::vector<SignalValue>& inputs,
                const MatrixFunctions& matrixFunctions)
            {
                auto arguments = CheckNew(
                    PyTuple_New(static_cast<Py_ssize_t>((isMinorStep ? 3 : 2) + inputs.size())));
                Py_ssize_t position = 0;
                const auto addArgument = [&](PythonObject argument) {
                    CheckStatus(PyTuple_SetItem(arguments.Get(), position++, argument.Release()));
                };
                addArgument(sampleTime ? CheckNew(PyFloat_FromDouble(*sampleTime)) : PythonObject::Borrow(Py_None));
                addArgument(CheckNew(PyFloat_FromDouble(currentTime)));
                if (isMinorStep)
                {
                    addArgument(CheckNew(PyBool_FromLong(*isMinorStep)));
                }
                for (const auto& input : inputs)
                {
                    addArgument(ToPython(input, matrixFunctions));
                }
                return arguments;
            }

            // Several outputs are returned as a tuple or list. A single output may be
            // returned directly; a list is then the value itself (a matrix).
            static void ReadOutputs(
                PyObject* result,
                const MatrixFunctions& matrixFunctions,
                std::vector<SignalValue>& outputs)
            {
                if (outputs.empty() && result == Py_None)
                {
                    return;
                }
                const bool isTuple = PyTuple_Check(result);
                if (outputs.size() == 1 && !isTuple)
                {
                    ReadOutput(result, 0, matrixFunctions, outputs);
                    return;
                }
                if (!isTuple && !PyList_Check(result))
                {
                    throw std::runtime_error(
                        "The block has " + std::to_string(outputs.size()) +
                        " outputs, so it must return a tuple with one value for each");
                }
                const Py_ssize_t count = PySequence_Size(result);
                if (count != static_cast<Py_ssize_t>(outputs.size()))
                {
                    throw std::runtime_error(
                        "The block has " + std::to_string(outputs.size()) + " outputs, but it returned " +
                        std::to_string(count) + " values");
                }
                for (std::size_t i = 0; i < outputs.size(); ++i)
                {
                    const auto item = CheckNew(PySequence_GetItem(result, static_cast<Py_ssize_t>(i)));
                    ReadOutput(item.Get(), i, matrixFunctions, outputs);
                }
            }

            static void ReadOutput(
                PyObject* object,
                std::size_t index,
                const MatrixFunctions& matrixFunctions,
                std::vector<SignalValue>& outputs)
            {
                try
                {
                    FromPython(object, matrixFunctions, outputs[index]);
                }
                catch (const std::exception& error)
                {
                    throw std::runtime_error("Output " + std::to_string(index) + ": " + error.what());
                }
            }
        };

        class PythonCore : public IPythonCore
        {
        public:
            explicit PythonCore(const PythonRuntimeOptions& options)
            {
                if (options.useRunningInterpreter)
                {
                    GilLock lock;
                    Configure(options);
                    return;
                }

                {
                    PythonHomeOverride home(options.pythonHome);
                    Py_InitializeEx(0); // leaves signal handling to the simulator
                }
                // Release the GIL, which initialization leaves held, so that threads
                // started by the blocks can run.
                struct GilRelease
                {
                    ~GilRelease() { PyEval_SaveThread(); }
                } release;
                Configure(options);
                CheckNew(PyObject_CallFunctionObjArgs(SupportFunction("configure_interpreter").Get(), nullptr));
            }

            std::unique_ptr<IPythonBlock> CreateBlock(const PythonBlockDefinition& definition) override
            {
                return std::make_unique<PythonBlock>(definition);
            }

        private:
            static void Configure(const PythonRuntimeOptions& options)
            {
                CreateSupportModule();
                if (!options.environmentPath.empty())
                {
                    CheckNew(PyObject_CallFunction(
                        SupportFunction("use_environment").Get(), "ssO", options.environmentPath.c_str(),
                        options.environmentSitePackages.c_str(),
                        options.environmentIncludesSystemPackages ? Py_True : Py_False));
                }
                for (const auto& path : options.modulePaths)
                {
                    CheckNew(PyObject_CallFunction(SupportFunction("add_module_path").Get(), "s", path.c_str()));
                }
            }
        };
    }

    std::string TakePythonError()
    {
        PyObject* type = nullptr;
        PyObject* value = nullptr;
        PyObject* traceback = nullptr;
        PyErr_Fetch(&type, &value, &traceback);
        PyErr_NormalizeException(&type, &value, &traceback);
        const auto ownedType = PythonObject::Steal(type);
        const auto ownedValue = PythonObject::Steal(value);
        const auto ownedTraceback = PythonObject::Steal(traceback);
        if (!type)
        {
            return "unknown Python error";
        }

        auto text = PythonObject();
        if (supportModule)
        {
            const auto format = PythonObject::Steal(PyObject_GetAttrString(supportModule, "format_error"));
            if (format)
            {
                text = PythonObject::Steal(PyObject_CallFunctionObjArgs(
                    format.Get(), type, value ? value : Py_None, traceback ? traceback : Py_None, nullptr));
            }
        }
        if (!text)
        {
            PyErr_Clear();
            text = PythonObject::Steal(PyObject_Str(value ? value : type));
        }
        Py_ssize_t size = 0;
        const char* characters = text ? PyUnicode_AsUTF8AndSize(text.Get(), &size) : nullptr;
        if (!characters)
        {
            PyErr_Clear();
            return "Python error that cannot be shown as text";
        }
        return std::string(characters, static_cast<std::size_t>(size));
    }
}

extern "C" __attribute__((visibility("default")))
BlockTypeSupports::BasicPythonSupport::IPythonCore* PySysLinkCreatePythonCore(
    const BlockTypeSupports::BasicPythonSupport::PythonRuntimeOptions& options)
{
    return new BlockTypeSupports::BasicPythonSupport::PythonCore(options);
}
