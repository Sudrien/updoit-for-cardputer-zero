/*
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "apt_parse.h"

#include <atomic>
#include <cstdint>
#include <functional>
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
    bool fully_installed = false; // dpkg status "ii"
    // Set when the catalog has a newer version than the installed one.
    std::string latest;
    DownloadItem update_file;
    bool has_update() const { return !latest.empty(); }
};

// What the store catalog says about one package.
struct StoreCatalogEntry {
    std::string title;
    std::string version; // leading "v" stripped
    std::string url;     // download.url
    std::string md5;     // download.md5 (or md5sum)
    bool approved = false; // review status; the AppStore only installs approved apps
};

struct StoreAppList {
    bool ok = false;
    std::vector<StoreApp> apps; // sorted by title
    std::string source;         // where the store catalog came from (file path or URL)
    std::string error;
    int updates = 0;            // apps with has_update()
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

// package -> catalog entry, same documents as parse_store_registry().
bool parse_store_catalog(const std::string& json, std::map<std::string, StoreCatalogEntry>& out);

// The download for updating `package` to `entry`'s version, or false when the entry
// cannot be installed (not approved, no https URL, no md5, odd version).
bool store_update_file(const std::string& package, const StoreCatalogEntry& entry,
                       DownloadItem& file);

// Installed store apps, from `dpkg-query -W -f` output in kDpkgQueryFormat.
// Essential and protected packages are left out.
std::vector<StoreApp> match_installed_store_apps(const std::map<std::string, std::string>& catalog,
                                                 const std::string& dpkg_output);
extern const char* const kDpkgQueryFormat;

// The AppStore's registry cache files (registry-*.json), newest first.
std::vector<std::string> store_registry_cache_files();

// Cached catalog first, then the network (unless fetch is false); fills in available
// updates (needs dpkg). Blocks; run it off the UI thread.
StoreAppList list_store_apps(const std::atomic<bool>* cancel, bool fetch = true);

// ---- CardputerZero packages published as GitHub release assets ------------------------
// The launcher's Settings > Software page updates these outside apt, so `apt upgrade`
// never sees them. Updoit checks the same releases on request.

struct ReleaseSpec {
    const char* package;      // Debian package name
    const char* repo;         // github.com/CardputerZero/<repo>
    const char* asset_prefix; // asset name: <prefix><version><kReleaseAssetSuffix>
};
constexpr const char* kReleaseAssetSuffix = "_m5stack1_arm64.deb";
const std::vector<ReleaseSpec>& release_specs();

// The launcher (APPLaunch) lives in a rolling release; its .update-info file names the version.
constexpr const char* kLauncherPackage = "applaunch";
constexpr const char* kLauncherAsset = "applaunch_arm64.deb";
constexpr const char* kLauncherReleaseApi =
    "https://api.github.com/repos/CardputerZero/launcher/releases/tags/launcher-latest";

struct ReleaseAsset {
    std::string name;
    std::string url;    // browser_download_url
    uint64_t size = 0;
    std::string sha256; // from the API's "digest", when GitHub has one
};

// Assets of a GitHub release (REST API JSON). False if the text is not a release.
bool parse_release_assets(const std::string& json, std::vector<ReleaseAsset>& out);
// <version> from "<prefix><version><suffix>", or empty if the name does not match.
std::string release_asset_version(const std::string& name, const std::string& prefix,
                                  const std::string& suffix);
// package_version (else version) from an .update-info file (format=1), or empty.
std::string parse_launcher_update_info(const std::string& text);

struct ReleaseUpdate {
    std::string package;
    std::string installed;
    std::string latest;
    DownloadItem file; // what to fetch; filename is <package>_<version>_arm64.deb
};

struct ReleaseCheck {
    int checked = 0;                   // installed packages looked up
    std::vector<ReleaseUpdate> updates;
    std::vector<std::string> failures; // "package: reason"
    bool cancelled = false;
};

// Looks up every installed package of release_specs() plus the launcher on GitHub
// (one API request each; unauthenticated requests are limited to 60 an hour).
// Blocks; run it off the UI thread.
ReleaseCheck check_release_updates(const std::atomic<bool>* cancel,
                                   const std::function<void(const std::string&)>& on_log = {});

} // namespace updater
