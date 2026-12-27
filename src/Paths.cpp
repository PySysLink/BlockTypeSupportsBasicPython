#include "Paths.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace BlockTypeSupports::BasicPythonSupport::Paths
{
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
}
