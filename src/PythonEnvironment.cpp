#include "PythonEnvironment.h"

#include <fstream>
#include <map>
#include <stdexcept>

#include "Paths.h"
#include "PythonInstallation.h"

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
            std::ifstream file = Paths::OpenFile(path);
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
        const std::string settingsPath = Paths::Join(environment.path, "pyvenv.cfg");
        if (Paths::IsFile(settingsPath))
        {
            const auto settings = ReadKeyValueFile(settingsPath);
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
                environment.basePrefix = PythonInstallation::PrefixOfHome(home->second);
            }
            const auto system = settings.find("include-system-site-packages");
            environment.includesSystemPackages = system != settings.end() && system->second == "true";
        }
        else
        {
            version = PythonInstallation::FindVersion(environment.path);
            environment.basePrefix = environment.path;
        }

        if (!version)
        {
            throw std::runtime_error("Not a Python environment (no pyvenv.cfg and no " +
                PythonInstallation::SitePackages("", {3, 12}).substr(1) + "): " + path);
        }
        environment.version = *version;
        environment.sitePackages = PythonInstallation::SitePackages(environment.path, *version);
        return environment;
    }
}
