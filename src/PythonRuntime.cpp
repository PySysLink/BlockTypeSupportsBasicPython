#include "PythonRuntime.h"

#include <dlfcn.h>

#include <stdexcept>

#include "LoggerInstance.h"
#include "Paths.h"

#ifndef PYSYSLINK_PYTHON_CORE_FILENAME
#error "PYSYSLINK_PYTHON_CORE_FILENAME must be defined by the build"
#endif

namespace BlockTypeSupports::BasicPythonSupport
{
    namespace
    {
        constexpr int NewestMinorToSearch = 40;

        struct LoadedRuntime
        {
            IPythonCore* core = nullptr;
            PythonVersion version;
            std::string environmentPath;
        };

        // Never released: libpython and extension modules such as NumPy do not
        // support being unloaded.
        LoadedRuntime loadedRuntime;

        void LogInfo(const std::string& message)
        {
            if (auto logger = LoggerInstance::GetLogger())
            {
                logger->info(message);
            }
        }

        std::string LastDynamicLoaderError()
        {
            const char* error = dlerror();
            return error ? error : "unknown dynamic loader error";
        }

        std::string LibraryName(const PythonVersion& version)
        {
            return "libpython" + version.ToString() + ".so.1.0";
        }

        std::optional<PythonVersion> FindRunningInterpreter()
        {
            const auto isInitialized = reinterpret_cast<int (*)()>(dlsym(RTLD_DEFAULT, "Py_IsInitialized"));
            const auto getVersion = reinterpret_cast<const char* (*)()>(dlsym(RTLD_DEFAULT, "Py_GetVersion"));
            if (!isInitialized || !getVersion || !isInitialized())
            {
                return std::nullopt;
            }
            const std::string text = getVersion(); // "3.14.1 (main, ...) [GCC ...]"
            return PythonVersion::Parse(text.substr(0, text.find(' ')));
        }

        // The symbols must be global: neither the core library nor most Python
        // extension modules are linked to libpython.
        bool TryLoadLibrary(const std::string& name)
        {
            return dlopen(name.c_str(), RTLD_NOW | RTLD_GLOBAL) != nullptr;
        }

        PythonVersion LoadNewestInstalled()
        {
            for (int minor = NewestMinorToSearch; minor >= PythonRuntime::MinimumVersion.minor; --minor)
            {
                const PythonVersion version{3, minor};
                if (TryLoadLibrary(LibraryName(version)))
                {
                    return version;
                }
            }
            throw std::runtime_error(
                "No Python installation found. Install Python " + PythonRuntime::MinimumVersion.ToString() +
                " or newer, including its shared library (libpython3.X.so.1.0)");
        }

        // Returns the prefix the library was found in, or an empty string if it
        // comes from the system library paths.
        std::string LoadVersion(const PythonVersion& version, const std::string& basePrefix)
        {
            const std::string name = LibraryName(version);
            if (!basePrefix.empty())
            {
                const std::string candidate = basePrefix + "/lib/" + name;
                if (Paths::IsFile(candidate))
                {
                    if (!TryLoadLibrary(candidate))
                    {
                        throw std::runtime_error("Failed to load " + candidate + ": " + LastDynamicLoaderError());
                    }
                    return basePrefix;
                }
            }
            if (!TryLoadLibrary(name))
            {
                throw std::runtime_error(
                    "Python " + version.ToString() + " is not available. Install it with its shared library (" +
                    name + "), or select another version. Loader error: " + LastDynamicLoaderError());
            }
            return "";
        }

        IPythonCore* LoadCore(const PythonRuntimeOptions& options)
        {
            Dl_info info;
            if (!dladdr(reinterpret_cast<void*>(&LoadCore), &info) || !info.dli_fname)
            {
                throw std::runtime_error("Cannot locate the folder of the Python plugin");
            }
            const std::string path =
                Paths::Parent(Paths::Absolute(info.dli_fname)) + "/" + PYSYSLINK_PYTHON_CORE_FILENAME;

            void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
            if (!handle)
            {
                throw std::runtime_error("Failed to load the Python core library: " + LastDynamicLoaderError());
            }
            const auto create =
                reinterpret_cast<CreatePythonCoreFunction>(dlsym(handle, CreatePythonCoreFunctionName));
            if (!create)
            {
                throw std::runtime_error("Invalid Python core library: " + LastDynamicLoaderError());
            }
            return create(options);
        }

        // Combines what the block asks for with the simulation options.
        PythonSelection MergeSelections(const PythonSelection& general, const PythonSelection& block)
        {
            PythonSelection result = general;
            if (block.version)
            {
                if (general.version && *general.version != *block.version)
                {
                    throw std::runtime_error(
                        "The block selects Python " + block.version->ToString() +
                        ", but the simulation options select Python " + general.version->ToString() +
                        ". All Python blocks of a simulation must use the same version");
                }
                result.version = block.version;
            }
            if (!block.environmentPath.empty())
            {
                if (!general.environmentPath.empty() &&
                    Paths::Canonical(general.environmentPath) != Paths::Canonical(block.environmentPath))
                {
                    throw std::runtime_error(
                        "The block selects the Python environment " + block.environmentPath +
                        ", but the simulation options select " + general.environmentPath +
                        ". All Python blocks of a simulation must use the same environment");
                }
                result.environmentPath = block.environmentPath;
            }
            return result;
        }

        void CheckMatchesLoadedRuntime(
            const std::optional<PythonVersion>& version,
            const std::string& environmentPath)
        {
            const std::string advice =
                ". All Python blocks of a simulation must use the same one; it can be set for the whole simulation "
                "with ";
            if (version && *version != loadedRuntime.version)
            {
                throw std::runtime_error(
                    "The block needs Python " + version->ToString() + ", but the simulation is already using Python " +
                    loadedRuntime.version.ToString() + advice +
                    "BasicPythonSupport/pythonVersion in the simulation options");
            }
            if (!environmentPath.empty() && environmentPath != loadedRuntime.environmentPath)
            {
                throw std::runtime_error(
                    "The block needs the Python environment " + environmentPath + ", but the simulation is already using " +
                    (loadedRuntime.environmentPath.empty() ? "no environment" : loadedRuntime.environmentPath) + advice +
                    "BasicPythonSupport/pythonEnvironment in the simulation options");
            }
        }
    }

    std::optional<PythonVersion> PythonRuntime::ParseVersionSetting(const std::string& text)
    {
        if (text.empty() || text == "default")
        {
            return std::nullopt;
        }
        const auto version = PythonVersion::Parse(text);
        if (!version)
        {
            throw std::invalid_argument("Invalid Python version '" + text + "'. Use 'default' or a version such as '3.12'");
        }
        if (version->major != 3 || *version < MinimumVersion)
        {
            throw std::invalid_argument(
                "Python " + version->ToString() + " is not supported. The minimum version is " +
                MinimumVersion.ToString());
        }
        return version;
    }

    IPythonCore& PythonRuntime::GetCore(const PythonPluginOptions& options, const PythonSelection& blockSelection)
    {
        const PythonSelection selection = MergeSelections(options.selection, blockSelection);

        std::optional<PythonVersion> version = selection.version;
        std::optional<PythonEnvironment> environment;
        if (!selection.environmentPath.empty())
        {
            environment = PythonEnvironment::Read(selection.environmentPath);
            if (version && *version != environment->version)
            {
                throw std::runtime_error(
                    "Python " + version->ToString() + " is selected, but the environment " + environment->path +
                    " uses Python " + environment->version.ToString());
            }
            version = ParseVersionSetting(environment->version.ToString());
        }
        const std::string environmentPath = environment ? environment->path : "";

        if (loadedRuntime.core)
        {
            CheckMatchesLoadedRuntime(version, environmentPath);
            return *loadedRuntime.core;
        }

        PythonRuntimeOptions runtimeOptions;
        runtimeOptions.modulePaths = options.modulePaths;

        PythonVersion selectedVersion;
        if (const auto running = FindRunningInterpreter())
        {
            if ((version && *version != *running) || environment)
            {
                throw std::runtime_error(
                    "The simulation runs inside a Python " + running->ToString() +
                    " process, so its Python blocks cannot select another version or an environment");
            }
            if (*running < MinimumVersion)
            {
                ParseVersionSetting(running->ToString()); // throws
            }
            selectedVersion = *running;
            runtimeOptions.useRunningInterpreter = true;
        }
        else if (version)
        {
            selectedVersion = *version;
            runtimeOptions.pythonHome = LoadVersion(*version, environment ? environment->basePrefix : "");
        }
        else
        {
            selectedVersion = LoadNewestInstalled();
        }

        if (environment)
        {
            runtimeOptions.environmentPath = environment->path;
            runtimeOptions.environmentSitePackages = environment->sitePackages;
            runtimeOptions.environmentIncludesSystemPackages = environment->includesSystemPackages;
        }

        loadedRuntime = {LoadCore(runtimeOptions), selectedVersion, environmentPath};
        LogInfo("Python " + selectedVersion.ToString() + " loaded" +
                (environmentPath.empty() ? "" : " with environment " + environmentPath));
        return *loadedRuntime.core;
    }
}
