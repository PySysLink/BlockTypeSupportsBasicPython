#ifndef SRC_BASIC_PYTHON_ENVIRONMENT_H
#define SRC_BASIC_PYTHON_ENVIRONMENT_H

#include <optional>
#include <string>

namespace BlockTypeSupports::BasicPythonSupport
{
    struct PythonVersion
    {
        int major = 0;
        int minor = 0;

        // Accepts "3.12" and longer forms such as "3.12.4" or "3.12.4.final.0".
        static std::optional<PythonVersion> Parse(const std::string& text);

        std::string ToString() const;
        bool operator==(const PythonVersion& other) const { return major == other.major && minor == other.minor; }
        bool operator!=(const PythonVersion& other) const { return !(*this == other); }
        bool operator<(const PythonVersion& other) const
        {
            return major != other.major ? major < other.major : minor < other.minor;
        }
    };

    struct PythonEnvironment
    {
        std::string path;
        PythonVersion version;
        std::string sitePackages;
        bool includesSystemPackages = false;
        // Prefix of the Python installation the environment was created from.
        std::string basePrefix;

        // Supports virtual environments (pyvenv.cfg) and conda-like prefixes.
        static PythonEnvironment Read(const std::string& path);
    };
}

#endif // SRC_BASIC_PYTHON_ENVIRONMENT_H
