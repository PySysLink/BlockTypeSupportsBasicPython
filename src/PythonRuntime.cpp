#include "PythonRuntime.h"

#include <stdexcept>

#include "Paths.h"
#include "PythonInstallation.h"
#include <PySysLinkBase/DynamicLibrary.h>
#include <PySysLinkBase/Logging.h>

#ifndef PYSYSLINK_PYTHON_CORE_FILENAME
#error "PYSYSLINK_PYTHON_CORE_FILENAME must be defined by the build"
#endif

namespace BlockTypeSupports::BasicPythonSupport
{
    namespace DynamicLibrary = PySysLinkBase::DynamicLibrary;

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

        void LogInfo([[maybe_unused]] const std::string& message)
        {
            PSL_LOG_DEBUG("plugin/python", "{}", message);
        }

        struct RunningInterpreter
        {
            PythonVersion version;
            std::string libraryPath;
        };

        std::optional<RunningInterpreter> FindRunningInterpreter()
        {
            void* isInitialized = DynamicLibrary::FindLoadedSymbol("Py_IsInitialized");
            void* getVersion = DynamicLibrary::FindLoadedSymbol("Py_GetVersion");
            if (!isInitialized || !getVersion || !reinterpret_cast<int (*)()>(isInitialized)())
            {
                return std::nullopt;
            }
            // "3.14.1 (main, ...) [GCC ...]"
            const std::string text = reinterpret_cast<const char* (*)()>(getVersion)();
            const auto version = PythonVersion::Parse(text.substr(0, text.find(' ')));
            if (!version)
            {
                return std::nullopt;
            }
            return RunningInterpreter{*version, DynamicLibrary::GetPathOf(isInitialized)};
        }

        // The symbols must be global: in Linux, neither the core library nor most Python
        // extension modules are linked to libpython.
        bool TryLoadLibrary(const std::string& name)
        {
            return DynamicLibrary::Open(name, DynamicLibrary::GLOBAL) != nullptr;
        }

        // Returns the prefix that the interpreter has to use, or an empty string if it
        // comes from the system library paths. Nothing if the version is not installed.
        std::optional<std::string> TryLoadInstalled(const PythonVersion& version, std::string& error)
        {
            for (const auto& library : PythonInstallation::FindLibraries(version))
            {
                if (TryLoadLibrary(library.path))
                {
                    return library.prefix;
                }
                error = ". Loader error: " + DynamicLibrary::GetError();
            }
            return std::nullopt;
        }

        // Changes the version to the one that was found, and returns its prefix as above.
        std::string LoadNewestInstalled(PythonVersion& version)
        {
            std::string error;
            for (int minor = NewestMinorToSearch; minor >= PythonRuntime::MinimumVersion.minor; --minor)
            {
                version = {3, minor};
                if (const auto prefix = TryLoadInstalled(version, error))
                {
                    return *prefix;
                }
            }
            throw std::runtime_error(
                "No Python installation found. Python " + PythonRuntime::MinimumVersion.ToString() +
                " or newer is needed. " + PythonInstallation::Advice);
        }

        // Returns the prefix as above.
        std::string LoadVersion(const PythonVersion& version, const std::string& basePrefix)
        {
            if (!basePrefix.empty())
            {
                const std::string candidate = PythonInstallation::LibraryPath(basePrefix, version);
                if (Paths::IsFile(candidate))
                {
                    if (!TryLoadLibrary(candidate))
                    {
                        throw std::runtime_error("Failed to load " + candidate + ": " + DynamicLibrary::GetError());
                    }
                    return basePrefix;
                }
            }
            std::string error;
            const auto prefix = TryLoadInstalled(version, error);
            if (!prefix)
            {
                throw std::runtime_error(
                    "Python " + version.ToString() + " is not available (" + PythonInstallation::LibraryName(version) +
                    "). " + PythonInstallation::Advice + ", or select another version" + error);
            }
            return *prefix;
        }

        // The prefix is the one of the loaded interpreter.
        void LoadStableLibrary(const std::string& prefix)
        {
            const std::string path = PythonInstallation::StableLibraryPath(prefix);
            if (!path.empty() && !TryLoadLibrary(path))
            {
                throw std::runtime_error("Failed to load " + path + ": " + DynamicLibrary::GetError());
            }
        }

        IPythonCore* LoadCore(const PythonRuntimeOptions& options)
        {
            const std::string pluginPath = DynamicLibrary::GetPathOf(reinterpret_cast<const void*>(&LoadCore));
            if (pluginPath.empty())
            {
                throw std::runtime_error("Cannot locate the folder of the Python plugin");
            }
            const std::string path =
                Paths::Join(Paths::Parent(Paths::Absolute(pluginPath)), PYSYSLINK_PYTHON_CORE_FILENAME);

            void* handle = DynamicLibrary::Open(path);
            if (!handle)
            {
                throw std::runtime_error("Failed to load the Python core library: " + DynamicLibrary::GetError());
            }
            const auto create =
                reinterpret_cast<CreatePythonCoreFunction>(DynamicLibrary::FindSymbol(handle, CreatePythonCoreFunctionName));
            if (!create)
            {
                throw std::runtime_error("Invalid Python core library: " + DynamicLibrary::GetError());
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
            if ((version && *version != running->version) || environment)
            {
                throw std::runtime_error(
                    "The simulation runs inside a Python " + running->version.ToString() +
                    " process, so its Python blocks cannot select another version or an environment");
            }
            if (running->version < MinimumVersion)
            {
                ParseVersionSetting(running->version.ToString()); // throws
            }
            selectedVersion = running->version;
            LoadStableLibrary(Paths::Parent(running->libraryPath));
            runtimeOptions.useRunningInterpreter = true;
        }
        else if (version)
        {
            selectedVersion = *version;
            runtimeOptions.pythonHome = LoadVersion(*version, environment ? environment->basePrefix : "");
            LoadStableLibrary(runtimeOptions.pythonHome);
        }
        else
        {
            runtimeOptions.pythonHome = LoadNewestInstalled(selectedVersion);
            LoadStableLibrary(runtimeOptions.pythonHome);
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
