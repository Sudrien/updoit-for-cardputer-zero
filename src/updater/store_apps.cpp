/*
 * SPDX-License-Identifier: MIT
 */

#include "store_apps.h"

#include "downloader.h"
#include "process.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <unistd.h>

namespace updater {
namespace fs = std::filesystem;

namespace {

// ---- a small JSON reader: just enough to walk the store catalog ----------------------

struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    std::string text; // String
    std::vector<Json> items; // Array
    std::vector<std::pair<std::string, Json>> members; // Object

    const Json* get(const std::string& key) const {
        if (type != Type::Object) {
            return nullptr;
        }
        for (const auto& m : members) {
            if (m.first == key) {
                return &m.second;
            }
        }
        return nullptr;
    }
    std::string str(const std::string& key) const {
        const Json* v = get(key);
        return v && v->type == Type::String ? v->text : std::string();
    }
};

class JsonReader {
public:
    explicit JsonReader(const std::string& s) : s_(s) {}

    bool document(Json& out) {
        if (!value(out, 0)) {
            return false;
        }
        space();
        return pos_ == s_.size();
    }

private:
    static constexpr int kMaxDepth = 64;

    void space() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }

    bool literal(const char* word) {
        const std::string w(word);
        if (s_.compare(pos_, w.size(), w) != 0) {
            return false;
        }
        pos_ += w.size();
        return true;
    }

    static void utf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        }
        else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool hex4(uint32_t& cp) {
        if (pos_ + 4 > s_.size()) {
            return false;
        }
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            cp <<= 4;
            if (c >= '0' && c <= '9') {
                cp |= static_cast<uint32_t>(c - '0');
            }
            else if (c >= 'a' && c <= 'f') {
                cp |= static_cast<uint32_t>(c - 'a' + 10);
            }
            else if (c >= 'A' && c <= 'F') {
                cp |= static_cast<uint32_t>(c - 'A' + 10);
            }
            else {
                return false;
            }
        }
        return true;
    }

    bool string(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') {
            return false;
        }
        ++pos_;
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                return false;
            }
            if (c != '\\') {
                out += c;
                continue;
            }
            if (pos_ >= s_.size()) {
                return false;
            }
            const char e = s_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!hex4(cp)) {
                        return false;
                    }
                    if (cp >= 0xD800 && cp < 0xDC00 && s_.compare(pos_, 2, "\\u") == 0) {
                        pos_ += 2;
                        uint32_t low = 0;
                        if (!hex4(low) || low < 0xDC00 || low > 0xDFFF) {
                            return false;
                        }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    }
                    else if (cp >= 0xD800 && cp < 0xE000) {
                        cp = 0xFFFD; // lone surrogate
                    }
                    utf8(out, cp);
                    break;
                }
                default:
                    return false;
            }
        }
        return false;
    }

    bool value(Json& out, int depth) {
        if (depth > kMaxDepth) {
            return false;
        }
        space();
        if (pos_ >= s_.size()) {
            return false;
        }
        const char c = s_[pos_];
        if (c == '"') {
            out.type = Json::Type::String;
            return string(out.text);
        }
        if (c == '{') {
            out.type = Json::Type::Object;
            ++pos_;
            space();
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            while (true) {
                space();
                std::string key;
                if (!string(key)) {
                    return false;
                }
                space();
                if (pos_ >= s_.size() || s_[pos_] != ':') {
                    return false;
                }
                ++pos_;
                Json member;
                if (!value(member, depth + 1)) {
                    return false;
                }
                out.members.emplace_back(std::move(key), std::move(member));
                space();
                if (pos_ < s_.size() && s_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < s_.size() && s_[pos_] == '}') {
                    ++pos_;
                    return true;
                }
                return false;
            }
        }
        if (c == '[') {
            out.type = Json::Type::Array;
            ++pos_;
            space();
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            while (true) {
                Json item;
                if (!value(item, depth + 1)) {
                    return false;
                }
                out.items.push_back(std::move(item));
                space();
                if (pos_ < s_.size() && s_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < s_.size() && s_[pos_] == ']') {
                    ++pos_;
                    return true;
                }
                return false;
            }
        }
        if (literal("true") || literal("false")) {
            out.type = Json::Type::Bool;
            return true;
        }
        if (literal("null")) {
            return true;
        }
        // Number: kept as its text (release asset sizes are read from it).
        const size_t start = pos_;
        while (pos_ < s_.size() &&
               (std::isdigit(static_cast<unsigned char>(s_[pos_])) || s_[pos_] == '-' ||
                s_[pos_] == '+' || s_[pos_] == '.' || s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
        }
        out.type = Json::Type::Number;
        out.text = s_.substr(start, pos_ - start);
        return pos_ > start;
    }

    const std::string& s_;
    size_t pos_ = 0;
};

// Adds the apps of one catalog object ({"apps": [...]}); returns false if it has none.
bool add_catalog(const Json& catalog, std::map<std::string, StoreCatalogEntry>& out) {
    const Json* apps = catalog.get("apps");
    if (!apps || apps->type != Json::Type::Array) {
        return false;
    }
    for (const auto& app : apps->items) {
        if (app.type != Json::Type::Object) {
            continue;
        }
        // Same lookup order as the AppStore: download.package, package, deb_package.
        const Json* download = app.get("download");
        std::string package;
        if (download) {
            package = download->str("package");
        }
        if (package.empty()) {
            package = app.str("package");
        }
        if (package.empty()) {
            package = app.str("deb_package");
        }
        if (!valid_package_name(package)) {
            continue;
        }
        auto& slot = out[package];
        if (!slot.title.empty()) {
            continue; // first catalog wins, as in the AppStore's merged list
        }
        const std::string title = app.str("title");
        slot.title = title.empty() ? package : title;
        slot.version = app.str("version");
        // The AppStore strips a leading "v" before comparing.
        if (!slot.version.empty() && (slot.version[0] == 'v' || slot.version[0] == 'V')) {
            slot.version.erase(0, 1);
        }
        std::string review = app.str("review_status");
        if (const Json* r = app.get("review"); review.empty() && r) {
            review = r->str("status");
        }
        slot.approved = review == "approved";
        if (download) {
            slot.url = download->str("url");
            slot.md5 = download->str("md5");
            if (slot.md5.empty()) {
                slot.md5 = download->str("md5sum");
            }
        }
    }
    return true;
}

bool is_md5(const std::string& hex) {
    if (hex.size() != 32) {
        return false;
    }
    for (unsigned char c : hex) {
        if (!std::isxdigit(c)) {
            return false;
        }
    }
    return true;
}

std::string read_file(const std::string& path, size_t max_bytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    std::string data;
    char buf[64 * 1024];
    while (in && data.size() < max_bytes) {
        in.read(buf, sizeof(buf));
        data.append(buf, static_cast<size_t>(in.gcount()));
    }
    return data;
}

std::string home_path(const char* env, const char* fallback_under_home) {
    if (const char* v = std::getenv(env); v && v[0]) {
        std::string s = v;
        if (s.rfind("~/", 0) == 0) {
            const char* home = std::getenv("HOME");
            s = std::string(home ? home : ".") + s.substr(1);
        }
        return s;
    }
    const char* home = std::getenv("HOME");
    if (!home || home[0] != '/') {
        return {};
    }
    return std::string(home) + fallback_under_home;
}

constexpr size_t kMaxRegistryBytes = 16 * 1024 * 1024;

// Downloads `url` into `dir`/`name` with aria2c (honouring apt's proxy) and returns the body.
bool fetch_text(const std::string& url, const std::string& dir, const std::string& name,
                const std::vector<std::string>& headers, size_t max_bytes, std::string& body,
                const std::atomic<bool>* cancel, std::string& error) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    fs::remove(fs::path(dir) / name, ec);
    std::vector<std::string> argv = {"aria2c", "-q", "--allow-overwrite=true",
                                     "--auto-file-renaming=false", "--connect-timeout=15",
                                     "--timeout=30", "--max-tries=2", "-d", dir, "-o", name};
    for (const auto& header : headers) {
        argv.push_back("--header=" + header);
    }
    const std::string proxy = apt_http_proxy();
    if (!proxy.empty()) {
        argv.push_back("--all-proxy=" + proxy);
    }
    argv.push_back(url);
    std::string output;
    const int code = run_capture(argv, output, cancel);
    if (code == kCancelled) {
        error = "cancelled";
        return false;
    }
    if (code == kExecFailed) {
        error = "aria2c not found";
        return false;
    }
    if (code != 0) {
        error = "could not download " + url;
        return false;
    }
    body = read_file((fs::path(dir) / name).string(), max_bytes);
    fs::remove(fs::path(dir) / name, ec);
    return !body.empty();
}

bool fetch_registry(const std::string& url, const std::string& dir, std::string& body,
                    const std::atomic<bool>* cancel, std::string& error) {
    return fetch_text(url, dir, "store-registry.json", {}, kMaxRegistryBytes, body, cancel, error);
}

// Updoit's own cache directory for small downloads.
std::string updoit_cache_dir() {
    std::string dir = home_path("XDG_CACHE_HOME", "/.cache");
    return dir.empty() ? "/tmp/updoit" : dir + "/updoit";
}

// Characters allowed in a staged file name; nothing a shell or apt would read specially.
bool safe_file_name(const std::string& name) {
    if (name.empty() || name.size() > 200 || name[0] == '.' || name[0] == '-') {
        return false;
    }
    for (unsigned char c : name) {
        if (!(std::isalnum(c) || c == '.' || c == '_' || c == '+' || c == '~' || c == '-')) {
            return false;
        }
    }
    return true;
}

// A Debian version as published in an asset name (epoch allowed).
bool safe_version(const std::string& v) {
    if (v.empty() || v.size() > 128 || !std::isdigit(static_cast<unsigned char>(v[0]))) {
        return false;
    }
    for (unsigned char c : v) {
        if (!(std::isalnum(c) || c == '.' || c == '+' || c == '~' || c == '-' || c == ':' ||
              c == '_')) {
            return false;
        }
    }
    return true;
}

bool is_sha256(const std::string& hex) {
    if (hex.size() != 64) {
        return false;
    }
    for (unsigned char c : hex) {
        if (!std::isxdigit(c)) {
            return false;
        }
    }
    return true;
}

constexpr size_t kMaxReleaseBytes = 4 * 1024 * 1024;
constexpr const char* kGithubDownloadPrefix = "https://github.com/CardputerZero/";

const std::vector<std::string>& github_api_headers() {
    static const std::vector<std::string> kHeaders = {"Accept: application/vnd.github+json",
                                                      "X-GitHub-Api-Version: 2022-11-28"};
    return kHeaders;
}

bool version_newer(const std::string& latest, const std::string& installed) {
    std::string ignored;
    return run_capture({"dpkg", "--compare-versions", latest, "gt", installed}, ignored) == 0;
}

// "<package>_<version>_arm64.deb", with the epoch colon escaped the way apt does it.
std::string staged_name(const std::string& package, const std::string& version) {
    std::string v;
    for (char c : version) {
        v += c == ':' ? std::string("%3a") : std::string(1, c);
    }
    return package + "_" + v + "_arm64.deb";
}

} // namespace

const char* const kDpkgQueryFormat =
    "${db:Status-Abbrev}\\t${Package}\\t${Version}\\t${Installed-Size}\\t${Essential}\\n";

const std::set<std::string>& protected_store_packages() {
    static const std::set<std::string> kProtected = {"updoit-for-cardputer-zero"};
    return kProtected;
}

bool valid_package_name(const std::string& name) {
    if (name.size() < 2 || name.size() > 128) {
        return false;
    }
    if (!std::isalnum(static_cast<unsigned char>(name[0])) ||
        std::isupper(static_cast<unsigned char>(name[0]))) {
        return false;
    }
    for (char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '-' ||
                        c == '.';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool parse_store_catalog(const std::string& json, std::map<std::string, StoreCatalogEntry>& out) {
    Json root;
    if (!JsonReader(json).document(root) || root.type != Json::Type::Object) {
        return false;
    }
    bool found = add_catalog(root, out);
    // AppStore cache record: the full catalog and the index both carry "apps".
    for (const char* key : {"full", "index"}) {
        if (const Json* part = root.get(key)) {
            found = add_catalog(*part, out) || found;
        }
    }
    return found;
}

bool parse_store_registry(const std::string& json, std::map<std::string, std::string>& out) {
    std::map<std::string, StoreCatalogEntry> catalog;
    if (!parse_store_catalog(json, catalog)) {
        return false;
    }
    for (const auto& entry : catalog) {
        auto& slot = out[entry.first];
        if (slot.empty()) {
            slot = entry.second.title;
        }
    }
    return true;
}

bool store_update_file(const std::string& package, const StoreCatalogEntry& entry,
                       DownloadItem& file) {
    if (!entry.approved || entry.url.rfind("https://", 0) != 0 || !is_md5(entry.md5) ||
        !safe_version(entry.version)) {
        return false;
    }
    for (unsigned char c : entry.url) {
        if (c <= ' ' || c == '"' || c == '\'' || c == '\\' || c >= 0x7f) {
            return false; // goes into aria2's input file, one URL per line
        }
    }
    file = DownloadItem{};
    file.uri = entry.url;
    file.size = 0; // the catalog's size is a display string ("42K"); md5 is what counts
    file.filename = staged_name(package, entry.version);
    file.hash_type = "MD5";
    file.hash = entry.md5;
    return safe_file_name(file.filename);
}

std::vector<StoreApp> match_installed_store_apps(const std::map<std::string, std::string>& catalog,
                                                 const std::string& dpkg_output) {
    std::vector<StoreApp> apps;
    std::istringstream in(dpkg_output);
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::istringstream fields(line);
        std::string field;
        while (std::getline(fields, field, '\t')) {
            f.push_back(field);
        }
        if (f.size() < 4) {
            continue;
        }
        // "ii " = wanted and installed; also offer half-installed/unpacked ones ("iU", "iF"...)
        // so a broken store app can still be removed. Not-installed rows are skipped.
        const std::string& status = f[0];
        if (status.size() < 2 || status[1] == 'n' || status[1] == 'c') {
            continue;
        }
        const std::string& package = f[1];
        const auto it = catalog.find(package);
        if (it == catalog.end() || protected_store_packages().count(package)) {
            continue;
        }
        if (f.size() >= 5 && f[4] == "yes") {
            continue; // Essential
        }
        StoreApp app;
        app.package = package;
        app.fully_installed = status[0] == 'i' && status[1] == 'i';
        app.title = it->second;
        app.version = f[2];
        app.installed_kb = std::strtoull(f[3].c_str(), nullptr, 10);
        apps.push_back(std::move(app));
    }
    std::sort(apps.begin(), apps.end(), [](const StoreApp& a, const StoreApp& b) {
        std::string x = a.title;
        std::string y = b.title;
        std::transform(x.begin(), x.end(), x.begin(), [](unsigned char c) { return std::tolower(c); });
        std::transform(y.begin(), y.end(), y.begin(), [](unsigned char c) { return std::tolower(c); });
        return x != y ? x < y : a.package < b.package;
    });
    return apps;
}

std::vector<std::string> store_registry_cache_files() {
    const std::string dir = home_path("M5APPSTORE_CACHE_DIR", "/.cache/cardputerzero-appstore");
    std::vector<std::pair<fs::file_time_type, std::string>> found;
    std::error_code ec;
    if (dir.empty()) {
        return {};
    }
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("registry-", 0) != 0 || entry.path().extension() != ".json") {
            continue;
        }
        std::error_code tec;
        found.emplace_back(entry.last_write_time(tec), entry.path().string());
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<std::string> paths;
    for (auto& f : found) {
        paths.push_back(std::move(f.second));
    }
    return paths;
}

StoreAppList list_store_apps(const std::atomic<bool>* cancel, bool fetch) {
    StoreAppList result;
    std::map<std::string, StoreCatalogEntry> catalog;

    // 1. Every registry the AppStore has cached (global and/or CN).
    for (const auto& path : store_registry_cache_files()) {
        if (parse_store_catalog(read_file(path, kMaxRegistryBytes), catalog) && result.source.empty()) {
            result.source = path;
        }
    }

    // 2. Nothing cached (the store was never opened): fetch the registry.
    if (catalog.empty() && !fetch) {
        result.error = "no store cache";
        return result;
    }
    if (catalog.empty()) {
        const std::string dir = updoit_cache_dir();
        std::string last_error;
        for (const char* url : {kStoreRegistryUrl, kStoreRegistryUrlCn}) {
            std::string body;
            std::string error;
            if (fetch_registry(url, dir, body, cancel, error) && parse_store_catalog(body, catalog)) {
                result.source = url;
                break;
            }
            if (cancel && *cancel) {
                result.error = "cancelled";
                return result;
            }
            last_error = error.empty() ? std::string("invalid store catalog from ") + url : error;
        }
        if (catalog.empty()) {
            result.error = last_error;
            return result;
        }
    }

    std::string dpkg;
    const int code = run_capture({"dpkg-query", "-W", "-f", kDpkgQueryFormat}, dpkg, cancel);
    if (code != 0) {
        result.error = code == kCancelled ? "cancelled" : "dpkg-query failed";
        return result;
    }
    std::map<std::string, std::string> titles;
    for (const auto& entry : catalog) {
        titles[entry.first] = entry.second.title;
    }
    result.apps = match_installed_store_apps(titles, dpkg);

    // Updates: a catalog version newer than the installed one (dpkg's ordering, so a
    // catalog that lags behind never offers a downgrade, unlike the AppStore's "differs").
    for (auto& app : result.apps) {
        if (cancel && *cancel) {
            result.error = "cancelled";
            return result;
        }
        const auto& entry = catalog.at(app.package);
        if (!app.fully_installed || app.version.empty() || !version_newer(entry.version, app.version)) {
            continue;
        }
        if (store_update_file(app.package, entry, app.update_file)) {
            app.latest = entry.version;
            ++result.updates;
        }
    }
    result.ok = true;
    return result;
}

// ---------------------------------------------------------------------------- GitHub releases

const std::vector<ReleaseSpec>& release_specs() {
    // Same list as the launcher's Settings > Software page
    // (CardputerZero/launcher, settings_software_model.cpp).
    static const std::vector<ReleaseSpec> kSpecs = {
        {"m5cardputerzero-recorder", "Recorder", "m5cardputerzero-recorder_"},
        {"m5cardputerzero-compass", "Compass", "m5cardputerzero-compass_"},
        {"camera", "CameraApp", "Camera_"},
        {"factorytest", "FactoryTest", "FactoryTest_"},
        {"m5cardputerzero-files", "Files", "m5cardputerzero-files_"},
        {"m5cardputerzero-music", "Music", "m5cardputerzero-music_"},
        {"m5cardputerzero-ir-chat", "IR-Chat", "m5cardputerzero-ir-chat_"},
        {"m5cardputerzero-piano", "Piano", "m5cardputerzero-piano_"},
        {"m5cardputerzero-ir-remote", "IR-Remote", "m5cardputerzero-ir-remote_"},
        {"m5cardputerzero-cap-cc1101-subg-chat", "Cap-CC1101-SubG-Chat",
         "m5cardputerzero-cap-cc1101-subg-chat_"},
        {"m5cardputerzero-cap-cc1101-nfc", "Cap-CC1101-NFC", "m5cardputerzero-cap-cc1101-nfc_"},
        {"m5cardputerzero-cap-lora-1262", "Cap-LoRa-1262", "m5cardputerzero-cap-lora-1262_"},
        {"m5cardputerzero-cap-lora-1262-gps", "Cap-LoRa-1262-GPS",
         "m5cardputerzero-cap-lora-1262-gps_"},
        {"m5cardputerzero-keyboard-guide", "Keyboard-Guide", "m5cardputerzero-keyboard-guide_"},
    };
    return kSpecs;
}

bool parse_release_assets(const std::string& json, std::vector<ReleaseAsset>& out) {
    Json root;
    if (!JsonReader(json).document(root) || root.type != Json::Type::Object) {
        return false;
    }
    const Json* assets = root.get("assets");
    if (!assets || assets->type != Json::Type::Array) {
        return false;
    }
    out.clear();
    for (const auto& a : assets->items) {
        if (a.type != Json::Type::Object) {
            continue;
        }
        ReleaseAsset asset;
        asset.name = a.str("name");
        asset.url = a.str("browser_download_url");
        if (const Json* size = a.get("size"); size && size->type == Json::Type::Number) {
            asset.size = std::strtoull(size->text.c_str(), nullptr, 10);
        }
        const std::string digest = a.str("digest");
        if (digest.rfind("sha256:", 0) == 0 && is_sha256(digest.substr(7))) {
            asset.sha256 = digest.substr(7);
        }
        if (!asset.name.empty() && !asset.url.empty()) {
            out.push_back(std::move(asset));
        }
    }
    return true;
}

std::string release_asset_version(const std::string& name, const std::string& prefix,
                                  const std::string& suffix) {
    if (name.size() <= prefix.size() + suffix.size() || name.rfind(prefix, 0) != 0 ||
        name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) {
        return {};
    }
    std::string version = name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
    return safe_version(version) ? version : std::string();
}

std::string parse_launcher_update_info(const std::string& text) {
    std::istringstream in(text);
    std::string line;
    std::string version;
    std::string package_version;
    bool format = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        if (key == "format") {
            format = value == "1";
        }
        else if (key == "version") {
            version = value;
        }
        else if (key == "package_version") {
            package_version = value;
        }
    }
    const std::string& v = package_version.empty() ? version : package_version;
    return format && safe_version(v) ? v : std::string();
}

namespace {

// Installed version of each package, from one dpkg-query call; absent = not installed.
std::map<std::string, std::string> installed_versions(const std::vector<std::string>& packages,
                                                      const std::atomic<bool>* cancel) {
    std::vector<std::string> argv = {"dpkg-query", "-W", "-f",
                                     "${db:Status-Abbrev}\\t${Package}\\t${Version}\\n"};
    argv.insert(argv.end(), packages.begin(), packages.end());
    std::string output;
    run_capture(argv, output, cancel); // exits 1 when some package is unknown; output still valid
    std::map<std::string, std::string> found;
    std::istringstream in(output);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string status;
        std::string package;
        std::string version;
        if (!std::getline(fields, status, '\t') || !std::getline(fields, package, '\t') ||
            !std::getline(fields, version)) {
            continue;
        }
        if (status.size() >= 2 && status[0] == 'i' && status[1] == 'i' && !version.empty()) {
            found[package] = version;
        }
    }
    return found;
}

// Fills `update.file` from a release asset; false if the asset is unusable.
bool make_download(const ReleaseAsset& asset, ReleaseUpdate& update, std::string& error) {
    if (asset.url.rfind(kGithubDownloadPrefix, 0) != 0) {
        error = update.package + ": unexpected download URL";
        return false;
    }
    if (asset.size == 0) {
        error = update.package + ": release asset has no size";
        return false;
    }
    update.file.uri = asset.url;
    update.file.size = asset.size;
    update.file.filename = staged_name(update.package, update.latest);
    if (!safe_file_name(update.file.filename)) {
        error = update.package + ": unusable file name";
        return false;
    }
    if (!asset.sha256.empty()) {
        update.file.hash_type = "SHA256";
        update.file.hash = asset.sha256;
    }
    return true;
}

} // namespace

ReleaseCheck check_release_updates(const std::atomic<bool>* cancel,
                                   const std::function<void(const std::string&)>& on_log) {
    ReleaseCheck result;
    const std::string dir = updoit_cache_dir();
    const auto log = [&](const std::string& line) {
        if (on_log) {
            on_log(line);
        }
    };
    const auto cancelled = [&] { return cancel && *cancel; };

    std::vector<std::string> packages = {kLauncherPackage};
    for (const auto& spec : release_specs()) {
        packages.push_back(spec.package);
    }
    const auto installed = installed_versions(packages, cancel);

    // 1. The launcher: a rolling "launcher-latest" release whose .update-info names the version.
    if (const auto it = installed.find(kLauncherPackage); it != installed.end() && !cancelled()) {
        ++result.checked;
        log(std::string("checking ") + kLauncherPackage);
        std::string json;
        std::string error;
        std::vector<ReleaseAsset> assets;
        if (!fetch_text(kLauncherReleaseApi, dir, "release-launcher.json", github_api_headers(),
                        kMaxReleaseBytes, json, cancel, error) ||
            !parse_release_assets(json, assets)) {
            result.failures.push_back(std::string(kLauncherPackage) + ": " +
                                      (error.empty() ? "bad release data" : error));
        }
        else {
            const ReleaseAsset* deb = nullptr;
            const ReleaseAsset* info = nullptr;
            const ReleaseAsset* sum = nullptr;
            for (const auto& a : assets) {
                if (a.name == kLauncherAsset) deb = &a;
                else if (a.name == std::string(kLauncherAsset) + ".update-info") info = &a;
                else if (a.name == std::string(kLauncherAsset) + ".sha256") sum = &a;
            }
            std::string text;
            std::string latest;
            if (!deb || !info) {
                result.failures.push_back(std::string(kLauncherPackage) + ": release has no package");
            }
            else if (info->url.rfind(kGithubDownloadPrefix, 0) != 0 ||
                     !fetch_text(info->url, dir, "launcher.update-info", {}, 4096, text, cancel,
                                 error) ||
                     (latest = parse_launcher_update_info(text)).empty()) {
                result.failures.push_back(std::string(kLauncherPackage) + ": " +
                                          (error.empty() ? "bad update-info" : error));
            }
            else if (version_newer(latest, it->second)) {
                ReleaseUpdate update;
                update.package = kLauncherPackage;
                update.installed = it->second;
                update.latest = latest;
                ReleaseAsset asset = *deb;
                if (asset.sha256.empty() && sum && sum->url.rfind(kGithubDownloadPrefix, 0) == 0) {
                    std::string line;
                    std::string sum_error;
                    if (fetch_text(sum->url, dir, "launcher.sha256", {}, 4096, line, cancel,
                                   sum_error) &&
                        is_sha256(line.substr(0, 64))) {
                        asset.sha256 = line.substr(0, 64);
                    }
                }
                if (make_download(asset, update, error)) {
                    result.updates.push_back(std::move(update));
                }
                else {
                    result.failures.push_back(error);
                }
            }
        }
    }

    // 2. The bundled apps: the latest release of each repo carries
    //    <prefix><version>_m5stack1_arm64.deb.
    for (const auto& spec : release_specs()) {
        if (cancelled()) {
            break;
        }
        const auto it = installed.find(spec.package);
        if (it == installed.end()) {
            continue; // not installed: nothing to update
        }
        ++result.checked;
        log(std::string("checking ") + spec.package);
        const std::string url =
            std::string("https://api.github.com/repos/CardputerZero/") + spec.repo + "/releases/latest";
        std::string json;
        std::string error;
        std::vector<ReleaseAsset> assets;
        if (!fetch_text(url, dir, std::string("release-") + spec.package + ".json",
                        github_api_headers(), kMaxReleaseBytes, json, cancel, error) ||
            !parse_release_assets(json, assets)) {
            result.failures.push_back(std::string(spec.package) + ": " +
                                      (error.empty() ? "bad release data" : error));
            continue;
        }
        const ReleaseAsset* match = nullptr;
        std::string latest;
        for (const auto& a : assets) {
            latest = release_asset_version(a.name, spec.asset_prefix, kReleaseAssetSuffix);
            if (!latest.empty()) {
                match = &a;
                break;
            }
        }
        if (!match) {
            result.failures.push_back(std::string(spec.package) + ": no package in latest release");
            continue;
        }
        if (!version_newer(latest, it->second)) {
            continue;
        }
        ReleaseUpdate update;
        update.package = spec.package;
        update.installed = it->second;
        update.latest = latest;
        if (make_download(*match, update, error)) {
            result.updates.push_back(std::move(update));
        }
        else {
            result.failures.push_back(error);
        }
    }
    result.cancelled = cancelled();
    return result;
}

} // namespace updater
