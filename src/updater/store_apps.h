/*
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace updater {

// An installed package that the CardputerZero app store publishes.
struct StoreApp {
    std::string package;
    std::string title;      // store title, or the package name when the store has none
    std::string version;    // installed version
    uint64_t installed_kb = 0;
};

struct StoreAppList {
    bool ok = false;
    std::vector<StoreApp> apps; // sorted by title
    std::string source;         // where the store catalog came from (file path or URL)
    std::string error;
};

// Store catalogs. The AppStore keeps a copy of each registry it has synced in its cache
// directory; when there is none, the registry is fetched from the network.
constexpr const char* kStoreRegistryUrl = "https://cardputerzero.github.io/generated/registry.json";
constexpr const char* kStoreRegistryUrlCn =
    "https://cardputer-zero-repo.oss-cn-shenzhen.aliyuncs.com/packages/cn/registry.json";

// Packages never offered for removal: Updoit itself (it is listed in the store).
const std::set<std::string>& protected_store_packages();

// Debian package name rules (policy 5.6.1), so a name is safe to pass to a shell.
bool valid_package_name(const std::string& name);

// package -> title from a registry document. Accepts the published catalog
// ({"apps": [...]}) and the AppStore's cache record ({"index": {...}, "full": {...}}).
// Returns false if the text is not JSON or holds no catalog.
bool parse_store_registry(const std::string& json, std::map<std::string, std::string>& out);

// Installed store apps, from `dpkg-query -W -f` output in kDpkgQueryFormat.
// Essential and protected packages are left out.
std::vector<StoreApp> match_installed_store_apps(const std::map<std::string, std::string>& catalog,
                                                 const std::string& dpkg_output);
extern const char* const kDpkgQueryFormat;

// The AppStore's registry cache files (registry-*.json), newest first.
std::vector<std::string> store_registry_cache_files();

// Cached catalog first, then the network. Blocks; run it off the UI thread.
StoreAppList list_store_apps(const std::atomic<bool>* cancel);

} // namespace updater
