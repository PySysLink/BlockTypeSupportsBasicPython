#ifndef SRC_BASIC_PYTHON_RUNTIME_H
#define SRC_BASIC_PYTHON_RUNTIME_H

#include <optional>
#include <string>
#include <vector>

#include "PythonCoreApi.h"
#include "PythonEnvironment.h"

namespace BlockTypeSupports::BasicPythonSupport
{
    // Python version and environment requested by a block or by the simulation
    // options. Unset values mean "default".
    struct PythonSelection
    {
        std::optional<PythonVersion> version;
        std::string environmentPath;
    };

    struct PythonPluginOptions
    {
        PythonSelection selection;
        std::vector<std::string> modulePaths;
    };

    // Loads the interpreter when the first Python block is created. A process can
    // only hold one interpreter, so every block of a simulation shares it.
    class PythonRuntime
    {
    public:
        static constexpr PythonVersion MinimumVersion{3, 11};

        static IPythonCore& GetCore(const PythonPluginOptions& options, const PythonSelection& blockSelection);

        // Accepts "default", an empty string or a version such as "3.12".
        static std::optional<PythonVersion> ParseVersionSetting(const std::string& text);
    };
}

#endif // SRC_BASIC_PYTHON_RUNTIME_H
