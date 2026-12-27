#ifndef SRC_BASIC_PYTHON_PATHS_H
#define SRC_BASIC_PYTHON_PATHS_H

#include <string>
#include <vector>

// Used instead of std::filesystem, whose binary layout changed after GCC 8: a plugin
// built with GCC 8 (as in the released packages) crashes inside a program that exports
// the symbols of a newer libstdc++, and vice versa.
namespace BlockTypeSupports::BasicPythonSupport::Paths
{
    bool IsDirectory(const std::string& path);
    bool IsFile(const std::string& path);
    // Relative to the current folder, without resolving symbolic links.
    std::string Absolute(const std::string& path);
    // Absolute and without symbolic links. The path must exist.
    std::string Canonical(const std::string& path);
    std::string Parent(const std::string& path);
    // Names of the entries of a folder. Empty if it cannot be read.
    std::vector<std::string> List(const std::string& path);
}

#endif // SRC_BASIC_PYTHON_PATHS_H
