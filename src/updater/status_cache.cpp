/*
 * SPDX-License-Identifier: MIT
 */

#include "status_cache.h"

#include <sys/stat.h>

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace updater {

StatusCache parse_status_cache(const std::string& text) {
    StatusCache cache;
    std::istringstream in(text);
    std::string line;
    bool has_count = false;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const auto key = line.substr(0, eq);
        const auto value = line.substr(eq + 1);
        if (key == "checked") {
            cache.checked = std::strtoll(value.c_str(), nullptr, 10);
        }
        else if (key == "updated") {
            cache.updated = std::strtoll(value.c_str(), nullptr, 10);
        }
        else if (key == "full_upgradable") {
            cache.full_upgradable = std::atoi(value.c_str());
        }
        else if (key == "cache_bytes") {
            cache.cache_bytes = std::strtoull(value.c_str(), nullptr, 10);
            cache.has_cache_bytes = true;
        }
        else if (key == "autoremovable") {
            cache.autoremovable = std::atoi(value.c_str());
        }
        else if (key == "upgradable") {
            cache.upgradable = std::atoi(value.c_str());
            has_count = true;
        }
        else if (key == "packages") {
            std::istringstream words(value);
            std::string word;
            while (words >> word) {
                cache.packages.push_back(word);
            }
        }
        else if (key == "error") {
            cache.error = value;
        }
    }
    cache.valid = has_count;
    return cache;
}

int64_t file_mtime(const std::string& path) {
    struct stat st {};
    if (path.empty() || ::stat(path.c_str(), &st) != 0) {
        return 0;
    }
    return static_cast<int64_t>(st.st_mtime);
}

StatusCache read_status_cache(const std::string& path, const std::string& update_stamp) {
    StatusCache cache;
    if (std::ifstream file(path); file) {
        std::ostringstream text;
        text << file.rdbuf();
        cache = parse_status_cache(text.str());
    }
    const int64_t stamp = file_mtime(update_stamp);
    if (stamp > cache.updated) {
        cache.updated = stamp;
    }
    return cache;
}

} // namespace updater
