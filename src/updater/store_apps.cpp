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
        // Number: only skipped over, never needed.
        const size_t start = pos_;
        while (pos_ < s_.size() &&
               (std::isdigit(static_cast<unsigned char>(s_[pos_])) || s_[pos_] == '-' ||
                s_[pos_] == '+' || s_[pos_] == '.' || s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
        }
        out.type = Json::Type::Number;
        return pos_ > start;
    }

    const std::string& s_;
    size_t pos_ = 0;
};

// Adds the apps of one catalog object ({"apps": [...]}); returns false if it has none.
bool add_catalog(const Json& catalog, std::map<std::string, std::string>& out) {
    const Json* apps = catalog.get("apps");
    if (!apps || apps->type != Json::Type::Array) {
        return false;
    }
    for (const auto& app : apps->items) {
        if (app.type != Json::Type::Object) {
            continue;
        }
        // Same lookup order as the AppStore: download.package, package, deb_package.
        std::string package;
        if (const Json* download = app.get("download")) {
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
        std::string title = app.str("title");
        auto& slot = out[package];
        if (slot.empty()) {
            slot = title.empty() ? package : title;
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

bool fetch_registry(const std::string& url, const std::string& dir, std::string& body,
                    const std::atomic<bool>* cancel, std::string& error) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string name = "store-registry.json";
    fs::remove(fs::path(dir) / name, ec);
    std::vector<std::string> argv = {"aria2c", "-q", "--allow-overwrite=true",
                                     "--auto-file-renaming=false", "--connect-timeout=15",
                                     "--timeout=30", "--max-tries=2", "-d", dir, "-o", name};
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
    if (code != 0) {
        error = "could not download " + url;
        return false;
    }
    body = read_file((fs::path(dir) / name).string(), kMaxRegistryBytes);
    fs::remove(fs::path(dir) / name, ec);
    return !body.empty();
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

bool parse_store_registry(const std::string& json, std::map<std::string, std::string>& out) {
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

StoreAppList list_store_apps(const std::atomic<bool>* cancel) {
    StoreAppList result;
    std::map<std::string, std::string> catalog;

    // 1. Every registry the AppStore has cached (global and/or CN).
    for (const auto& path : store_registry_cache_files()) {
        if (parse_store_registry(read_file(path, kMaxRegistryBytes), catalog) && result.source.empty()) {
            result.source = path;
        }
    }

    // 2. Nothing cached (the store was never opened): fetch the registry.
    if (catalog.empty()) {
        std::string dir = home_path("XDG_CACHE_HOME", "/.cache");
        dir = dir.empty() ? "/tmp/updoit" : dir + "/updoit";
        std::string last_error;
        for (const char* url : {kStoreRegistryUrl, kStoreRegistryUrlCn}) {
            std::string body;
            std::string error;
            if (fetch_registry(url, dir, body, cancel, error) && parse_store_registry(body, catalog)) {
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
    result.apps = match_installed_store_apps(catalog, dpkg);
    result.ok = true;
    return result;
}

} // namespace updater
