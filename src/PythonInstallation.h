#ifndef SRC_BASIC_PYTHON_INSTALLATION_H
#define SRC_BASIC_PYTHON_INSTALLATION_H

#include <optional>
#include <string>
#include <vector>

#include "PythonEnvironment.h"

// Names and folders of an installation of Python, different in each system. A prefix is the main folder of an installation or
// of an environment.
namespace BlockTypeSupports::BasicPythonSupport::PythonInstallation
{
    // File with the interpreter: libpython3.12.so.1.0 or python312.dll
    std::string LibraryName(const PythonVersion& version);
    std::string LibraryPath(const std::string& prefix, const PythonVersion& version);

    // The library with the stable ABI, that the core is linked to and that has to be loaded before it. Empty in Linux, where
    // the core finds the symbols of the interpreter because they are global.
    std::string StableLibraryPath(const std::string& prefix);

    std::string SitePackages(const std::string& prefix, const PythonVersion& version);

    // From "home" in pyvenv.cfg, the folder with the program of Python
    std::string PrefixOfHome(const std::string& home);

    // Version of a prefix without pyvenv.cfg, from its files
    std::optional<PythonVersion> FindVersion(const std::string& prefix);

    struct InstalledLibrary
    {
        std::string path;
        // Empty if the interpreter finds its modules without it
        std::string prefix;
    };

    // Where the library of a version can be. In Linux it is only its name, that the system searches.
    std::vector<InstalledLibrary> FindLibraries(const PythonVersion& version);

    // How to install Python, for the errors
    extern const char* const Advice;
}

#endif // SRC_BASIC_PYTHON_INSTALLATION_H
