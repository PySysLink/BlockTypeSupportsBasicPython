#include "PythonInstallation.h"

#include <cstdlib>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <filesystem>
#include <sstream>
#endif

#include "Paths.h"

namespace BlockTypeSupports::BasicPythonSupport::PythonInstallation
{
#ifdef _WIN32
    namespace
    {
        // The default value of a key of the registry, empty if it does not exist
        std::string ReadRegistry(HKEY root, const std::wstring& key)
        {
            DWORD size = 0;
            if (RegGetValueW(root, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS)
            {
                return "";
            }
            std::wstring value(size / sizeof(wchar_t), L'\0');
            if (RegGetValueW(root, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, value.data(), &size) != ERROR_SUCCESS)
            {
                return "";
            }
            return std::filesystem::path(value.c_str()).u8string();
        }
    }

    const char* const Advice = "Install it from python.org (64 bits)";

    std::string LibraryName(const PythonVersion& version)
    {
        return "python" + std::to_string(version.major) + std::to_string(version.minor) + ".dll";
    }

    std::string LibraryPath(const std::string& prefix, const PythonVersion& version)
    {
        return prefix + "\\" + LibraryName(version);
    }

    std::string StableLibraryPath(const std::string& prefix)
    {
        return prefix + "\\python3.dll";
    }

    std::string SitePackages(const std::string& prefix, const PythonVersion&)
    {
        return prefix + "\\Lib\\site-packages";
    }

    std::string PrefixOfHome(const std::string& home)
    {
        return home;
    }

    std::optional<PythonVersion> FindVersion(const std::string& prefix)
    {
        if (!Paths::IsDirectory(prefix + "\\Lib\\site-packages"))
        {
            return std::nullopt;
        }
        std::optional<PythonVersion> found;
        for (const auto& name : Paths::List(prefix))
        {
            // "python312.dll", and neither "python3.dll" nor "python313t.dll"
            if (name.size() > 11 && name.rfind("python3", 0) == 0)
            {
                const auto version = PythonVersion::Parse("3." + name.substr(7, name.size() - 11));
                if (version && LibraryName(*version) == name && (!found || *found < *version))
                {
                    found = version;
                }
            }
        }
        return found;
    }

    std::vector<InstalledLibrary> FindLibraries(const PythonVersion& version)
    {
        // The installers write their folder in the registry, for the user or for all of them
        std::vector<std::string> candidates;
        const std::string text = version.ToString();
        const std::wstring key = L"Software\\Python\\PythonCore\\" + std::wstring(text.begin(), text.end());
        for (const HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
        {
            for (const wchar_t* architecture : {L"", L"-64"})
            {
                candidates.push_back(ReadRegistry(root, key + architecture + L"\\InstallPath"));
            }
        }
        // Others, like the active environment of conda, are only in PATH
        const wchar_t* path = _wgetenv(L"PATH");
        std::wistringstream folders(path ? path : L"");
        std::wstring folder;
        while (std::getline(folders, folder, L';'))
        {
            candidates.push_back(std::filesystem::path(folder).u8string());
        }

        std::vector<InstalledLibrary> libraries;
        for (std::string& candidate : candidates)
        {
            candidate.erase(candidate.find_last_not_of("\\/") + 1);
            // Other programs also have the library, but without the modules of Python it ends the process
            if (!candidate.empty() && Paths::IsFile(LibraryPath(candidate, version)) && Paths::IsFile(candidate + "\\Lib\\os.py"))
            {
                libraries.push_back({LibraryPath(candidate, version), candidate});
            }
        }
        return libraries;
    }
#else
    const char* const Advice = "Install it with its shared library";

    std::string LibraryName(const PythonVersion& version)
    {
        return "libpython" + version.ToString() + ".so.1.0";
    }

    std::string LibraryPath(const std::string& prefix, const PythonVersion& version)
    {
        return prefix + "/lib/" + LibraryName(version);
    }

    std::string StableLibraryPath(const std::string&)
    {
        return "";
    }

    std::string SitePackages(const std::string& prefix, const PythonVersion& version)
    {
        return prefix + "/lib/python" + version.ToString() + "/site-packages";
    }

    std::string PrefixOfHome(const std::string& home)
    {
        return Paths::Parent(home);
    }

    std::optional<PythonVersion> FindVersion(const std::string& prefix)
    {
        std::optional<PythonVersion> found;
        for (const auto& name : Paths::List(prefix + "/lib"))
        {
            if (name.rfind("python", 0) != 0 || !Paths::IsDirectory(prefix + "/lib/" + name + "/site-packages"))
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

    std::vector<InstalledLibrary> FindLibraries(const PythonVersion& version)
    {
        return {{LibraryName(version), ""}};
    }
#endif
}
