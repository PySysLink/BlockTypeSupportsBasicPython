#include "PythonEnvironment.h"

#include <fstream>
#include <map>
#include <stdexcept>

#include "Paths.h"

namespace BlockTypeSupports::BasicPythonSupport
{
    std::optional<PythonVersion> PythonVersion::Parse(const std::string& text)
    {
        std::size_t position = 0;
        const auto readNumber = [&]() -> std::optional<int> {
            const auto begin = position;
            while (position < text.size() && text[position] >= '0' && text[position] <= '9')
            {
                ++position;
            }
            if (position == begin || position - begin > 3)
            {
                return std::nullopt;
            }
            return std::stoi(text.substr(begin, position - begin));
        };
        const auto atDot = [&] { return position < text.size() && text[position] == '.'; };

        const auto major = readNumber();
        if (!major || !atDot())
        {
            return std::nullopt;
        }
        ++position;
        const auto minor = readNumber();
        if (!minor || (position != text.size() && !atDot()))
        {
            return std::nullopt;
        }
        return PythonVersion{*major, *minor};
    }

    std::string PythonVersion::ToString() const
    {
        return std::to_string(major) + "." + std::to_string(minor);
    }

    namespace
    {
        std::string Trim(const std::string& text)
        {
            const auto begin = text.find_first_not_of(" \t\r\n");
            if (begin == std::string::npos)
            {
                return "";
            }
            return text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
        }

        std::map<std::string, std::string> ReadKeyValueFile(const std::string& path)
        {
            std::map<std::string, std::string> values;
            std::ifstream file(path);
            std::string line;
            while (std::getline(file, line))
            {
                const auto separator = line.find('=');
                if (separator != std::string::npos)
                {
                    values[Trim(line.substr(0, separator))] = Trim(line.substr(separator + 1));
                }
            }
            return values;
        }

        // Version of a prefix without pyvenv.cfg, from its lib/pythonX.Y folder.
        std::optional<PythonVersion> FindVersionInPrefix(const std::string& prefix)
        {
            std::optional<PythonVersion> found;
            for (const auto& name : Paths::List(prefix + "/lib"))
            {
                if (name.rfind("python", 0) != 0 ||
                    !Paths::IsDirectory(prefix + "/lib/" + name + "/site-packages"))
                {
                    continue;
                }
                const auto version = PythonVersion::Parse(name.substr(6));
                if (version && (!found || *found < *version))
                {
                    found = version;
                }
            }
            return found;
        }
    }

    PythonEnvironment PythonEnvironment::Read(const std::string& path)
    {
        if (!Paths::IsDirectory(path))
        {
            throw std::runtime_error("Python environment not found: " + path);
        }

        PythonEnvironment environment;
        environment.path = Paths::Canonical(path);

        std::optional<PythonVersion> version;
        if (Paths::IsFile(environment.path + "/pyvenv.cfg"))
        {
            const auto settings = ReadKeyValueFile(environment.path + "/pyvenv.cfg");
            // "version" is written by venv, "version_info" by virtualenv and uv.
            for (const char* key : {"version", "version_info"})
            {
                const auto it = settings.find(key);
                if (!version && it != settings.end())
                {
                    version = PythonVersion::Parse(it->second);
                }
            }
            const auto home = settings.find("home");
            if (home != settings.end())
            {
                environment.basePrefix = Paths::Parent(home->second);
            }
            const auto system = settings.find("include-system-site-packages");
            environment.includesSystemPackages = system != settings.end() && system->second == "true";
        }
        else
        {
            version = FindVersionInPrefix(environment.path);
            environment.basePrefix = environment.path;
        }

        if (!version)
        {
            throw std::runtime_error("Not a Python environment (no pyvenv.cfg and no lib/pythonX.Y): " + path);
        }
        environment.version = *version;
        environment.sitePackages =
            environment.path + "/lib/python" + version->ToString() + "/site-packages";
        return environment;
    }
}
