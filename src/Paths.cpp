#include "Paths.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <filesystem>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace BlockTypeSupports::BasicPythonSupport::Paths
{
#ifdef _WIN32
    namespace fs = std::filesystem;

    bool IsDirectory(const std::string& path)
    {
        std::error_code error;
        return fs::is_directory(fs::u8path(path), error);
    }

    bool IsFile(const std::string& path)
    {
        std::error_code error;
        return fs::is_regular_file(fs::u8path(path), error);
    }

    std::string Absolute(const std::string& path)
    {
        return fs::absolute(fs::u8path(path)).make_preferred().u8string();
    }

    std::string Canonical(const std::string& path)
    {
        const fs::path absolute = fs::absolute(fs::u8path(path));
        // Unlike fs::canonical, this also gives the real upper and lower case, so the same folder is always the same text
        const HANDLE file = CreateFileW(absolute.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            std::wstring buffer(32768, L'\0');
            const DWORD size = GetFinalPathNameByHandleW(file, buffer.data(), static_cast<DWORD>(buffer.size()), FILE_NAME_NORMALIZED);
            CloseHandle(file);
            buffer.resize(size < buffer.size() ? size : 0);
            // "\\?\C:\folder", but network folders ("\\?\UNC\server\folder") keep the name that was given
            if (buffer.size() > 6 && buffer.compare(0, 4, L"\\\\?\\") == 0 && buffer[5] == L':')
            {
                return fs::path(buffer.substr(4)).u8string();
            }
        }
        std::error_code error;
        const fs::path canonical = fs::canonical(absolute, error);
        if (error)
        {
            throw std::runtime_error("Cannot resolve the path " + path + ": " + error.message());
        }
        return fs::path(canonical).make_preferred().u8string();
    }

    std::string Parent(const std::string& path)
    {
        return fs::u8path(path).parent_path().u8string();
    }

    std::string Join(const std::string& folder, const std::string& name)
    {
        return (fs::u8path(folder) / fs::u8path(name)).make_preferred().u8string();
    }

    std::ifstream OpenFile(const std::string& path)
    {
        return std::ifstream(fs::u8path(path));
    }

    std::vector<std::string> List(const std::string& path)
    {
        std::vector<std::string> names;
        std::error_code error;
        for (fs::directory_iterator entry(fs::u8path(path), error), end; !error && entry != end; entry.increment(error))
        {
            names.push_back(entry->path().filename().u8string());
        }
        return names;
    }
#else
    bool IsDirectory(const std::string& path)
    {
        struct stat status;
        return stat(path.c_str(), &status) == 0 && S_ISDIR(status.st_mode);
    }

    bool IsFile(const std::string& path)
    {
        struct stat status;
        return stat(path.c_str(), &status) == 0 && S_ISREG(status.st_mode);
    }

    std::string Absolute(const std::string& path)
    {
        if (!path.empty() && path.front() == '/')
        {
            return path;
        }
        char buffer[PATH_MAX];
        if (!getcwd(buffer, sizeof(buffer)))
        {
            throw std::runtime_error(std::string("Cannot read the current folder: ") + std::strerror(errno));
        }
        return std::string(buffer) + "/" + path;
    }

    std::string Canonical(const std::string& path)
    {
        char buffer[PATH_MAX];
        if (!realpath(path.c_str(), buffer))
        {
            throw std::runtime_error("Cannot resolve the path " + path + ": " + std::strerror(errno));
        }
        return buffer;
    }

    std::string Parent(const std::string& path)
    {
        const auto end = path.find_last_not_of('/');
        const auto separator = end == std::string::npos ? end : path.find_last_of('/', end);
        if (separator == std::string::npos)
        {
            return path.empty() || path.front() != '/' ? "." : "/";
        }
        return separator == 0 ? "/" : path.substr(0, separator);
    }

    std::string Join(const std::string& folder, const std::string& name)
    {
        return folder + "/" + name;
    }

    std::ifstream OpenFile(const std::string& path)
    {
        return std::ifstream(path);
    }

    std::vector<std::string> List(const std::string& path)
    {
        std::vector<std::string> names;
        if (DIR* directory = opendir(path.c_str()))
        {
            while (const dirent* entry = readdir(directory))
            {
                names.push_back(entry->d_name);
            }
            closedir(directory);
        }
        return names;
    }
#endif
}
