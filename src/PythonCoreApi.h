#ifndef SRC_BASIC_PYTHON_CORE_API_H
#define SRC_BASIC_PYTHON_CORE_API_H

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <PySysLinkBase/FullySupportedSignalValue.h>

// Interface between the plugin that the simulator loads (which does not depend
// on Python) and the core library that talks to the interpreter. The core is
// opened with dlopen once the libpython of the selected version is loaded, so
// this header must not include Python.h.
namespace BlockTypeSupports::BasicPythonSupport
{
    using SignalValue = PySysLinkBase::FullySupportedSignalValue;

    struct PythonRuntimeOptions
    {
        // True if the process already had an interpreter (for example, when the
        // simulator is used from the Python bindings). It is then left as is.
        bool useRunningInterpreter = false;
        // Prefix of a Python installed outside the system paths, or empty.
        std::string pythonHome;
        // Virtual environment to use, or empty.
        std::string environmentPath;
        std::string environmentSitePackages;
        bool environmentIncludesSystemPackages = false;
        // Additional folders for sys.path.
        std::vector<std::string> modulePaths;
    };

    struct PythonBlockDefinition
    {
        std::string filePath;
        std::string entryPoint;
        // JSON object.
        std::string parameters;
        // Signal value type names, for example "matrix<double>".
        std::vector<std::string> inputTypes;
        std::vector<std::string> outputTypes;
    };

    class IPythonBlock
    {
    public:
        virtual ~IPythonBlock() = default;

        // sampleTime is empty for blocks that run in continuous time.
        virtual void ComputeOutputs(
            std::optional<double> sampleTime,
            double currentTime,
            bool isMinorStep,
            const std::vector<SignalValue>& inputs,
            std::vector<SignalValue>& outputs) = 0;

        virtual bool HasZeroCrossings() const = 0;

        // Values whose changes of sign are the events of the block.
        virtual std::vector<double> ComputeZeroCrossings(
            std::optional<double> sampleTime,
            double currentTime,
            const std::vector<SignalValue>& inputs) = 0;
    };

    class IPythonCore
    {
    public:
        virtual ~IPythonCore() = default;
        virtual std::unique_ptr<IPythonBlock> CreateBlock(const PythonBlockDefinition& definition) = 0;
    };

    using CreatePythonCoreFunction = IPythonCore* (*)(const PythonRuntimeOptions& options);
    inline constexpr const char* CreatePythonCoreFunctionName = "PySysLinkCreatePythonCore";
}

#endif // SRC_BASIC_PYTHON_CORE_API_H
