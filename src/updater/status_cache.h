/*
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace updater {

constexpr const char* kStatusCachePath = "/var/lib/updoit-for-cardputer-zero/status";

// Touched by Debian's apt (/etc/apt/apt.conf.d/15update-stamp) after every successful
// "apt update", whoever ran it: the app, apt-daily.timer or a shell.
constexpr const char* kAptUpdateStampPath = "/var/lib/apt/periodic/update-success-stamp";

// Written by updoit-check (root, systemd timer). Format, one key=value per line:
//   checked=<unix seconds>            when the counts were made
//   updated=<unix seconds, optional>  last successful apt-get update (the app also checks
//                                     kAptUpdateStampPath and shows the newer of the two)
//   upgradable=<count>                apt-get upgrade
//   full_upgradable=<count>           apt-get dist-upgrade
//   autoremovable=<count>             apt-get autoremove
//   cache_bytes=<bytes, optional>     size of /var/cache/apt/archives (apt-get clean)
//   packages=<space separated names>
//   error=<message, optional>
struct StatusCache {
    bool valid = false;
    int64_t checked = 0;
    int64_t updated = 0; // 0 = unknown
    int upgradable = 0;
    int full_upgradable = 0;
    int autoremovable = 0;
    bool has_cache_bytes = false;
    uint64_t cache_bytes = 0;
    std::vector<std::string> packages;
    std::string error;
};

StatusCache parse_status_cache(const std::string& text);
// Reads the cache, then raises `updated` to the stamp's mtime when that is newer
// (so the time is right even if the lists were refreshed outside Updoit).
StatusCache read_status_cache(const std::string& path = kStatusCachePath,
                              const std::string& update_stamp = kAptUpdateStampPath);

// Modification time of `path` in unix seconds, 0 if it cannot be read.
int64_t file_mtime(const std::string& path);

} // namespace updater
