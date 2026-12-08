/*
 * SPDX-License-Identifier: MIT
 */

// Minimal self-contained tests for the apt parsers (no LVGL, no framework).

#include "apt_parse.h"
#include "status_cache.h"
#include "store_apps.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

namespace {
int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

using namespace updater;

void test_simulation() {
    const std::string out =
        "Reading package lists...\n"
        "The following packages have been kept back:\n"
        "  fonts-crosextra-caladea linux-image-rpi-v8\n"
        "The following packages will be upgraded:\n"
        "  apt libapt-pkg6.0t64\n"
        "2 upgraded, 1 newly installed, 1 to remove and 2 not upgraded.\n"
        "Remv oldpkg [1.0-1]\n"
        "Inst libapt-pkg6.0t64 [2.8.3] (2.8.4ubuntu0.1 Ubuntu:24.04/noble-updates [amd64])\n"
        "Conf libapt-pkg6.0t64 (2.8.4ubuntu0.1 Ubuntu:24.04/noble-updates [amd64])\n"
        "Inst apt [2.8.3] (2.8.4ubuntu0.1 Ubuntu:24.04/noble-updates [amd64]) []\n"
        "Inst newdep (3.1-2 Debian:13/stable [arm64])\n";
    const Plan plan = parse_simulation(out);
    CHECK(plan.actions.size() == 5);
    CHECK(plan.upgrades() == 2);
    CHECK(plan.new_installs() == 1);
    CHECK(plan.removals() == 1);
    CHECK(plan.kept_back.size() == 2);
    CHECK(plan.kept_back[1] == "linux-image-rpi-v8");
    CHECK(plan.actions[0].kind == PlanAction::Kind::Remove);
    CHECK(plan.actions[0].old_version == "1.0-1");
    CHECK(plan.actions[1].package == "libapt-pkg6.0t64");
    CHECK(plan.actions[1].old_version == "2.8.3");
    CHECK(plan.actions[1].new_version == "2.8.4ubuntu0.1");
    CHECK(plan.actions[4].old_version.empty());
    CHECK(plan.actions[4].new_version == "3.1-2");
    CHECK(!plan.empty());
    CHECK(parse_simulation("0 upgraded, 0 newly installed\n").empty());
}

void test_print_uris() {
    const std::string out =
        "'http://deb.debian.org/debian/pool/main/a/apt/apt_2.6.1_arm64.deb' apt_2.6.1_arm64.deb 1396574 SHA256:abcdef\n"
        "'http://archive.ubuntu.com/x/libapt.deb' libapt.deb 985236 MD5Sum:63138e\n"
        "garbage line\n";
    const auto items = parse_print_uris(out);
    CHECK(items.size() == 2);
    CHECK(items[0].uri == "http://deb.debian.org/debian/pool/main/a/apt/apt_2.6.1_arm64.deb");
    CHECK(items[0].filename == "apt_2.6.1_arm64.deb");
    CHECK(items[0].size == 1396574);
    CHECK(aria2_checksum(items[0]) == "sha-256=abcdef");
    CHECK(aria2_checksum(items[1]) == "md5=63138e");
}

void test_status_lines() {
    StatusLine s;
    CHECK(parse_status_line("pmstatus:libgl1-mesa-dri:4.7619:Unpacking libgl1-mesa-dri (amd64)", s));
    CHECK(s.kind == StatusLine::Kind::PmStatus);
    CHECK(s.item == "libgl1-mesa-dri");
    CHECK(s.percent > 4.76 && s.percent < 4.77);
    CHECK(s.message == "Unpacking libgl1-mesa-dri (amd64)");

    CHECK(parse_status_line("pmstatus:libc6:arm64:50.0:Configuring libc6:arm64", s));
    CHECK(s.item == "libc6:arm64");
    CHECK(s.percent == 50.0);
    CHECK(s.message == "Configuring libc6:arm64");

    CHECK(parse_status_line("dlstatus:5:100.0000:Retrieving file 5 of 5", s));
    CHECK(s.kind == StatusLine::Kind::DlStatus);
    CHECK(s.percent == 100.0);

    CHECK(parse_status_line("pmerror:/var/cache/apt/archives/x.deb:30:trying to overwrite", s));
    CHECK(s.kind == StatusLine::Kind::PmError);

    CHECK(!parse_status_line("Get:1 http://archive.ubuntu.com noble/main", s));
    CHECK(!parse_status_line("Setting up apt (2.8.4) ...", s));
}

void test_status_cache_stamp() {
    const std::string dir = "/tmp/updoit_stamp_test";
    std::system(("rm -rf " + dir + " && mkdir -p " + dir).c_str());
    const std::string status = dir + "/status", stamp = dir + "/stamp";
    { std::ofstream(status) << "checked=5\nupdated=1000\nupgradable=1\n"; }
    // No stamp: the cached time stands.
    CHECK(read_status_cache(status, stamp).updated == 1000);
    // Older stamp: the cached time stands.
    { std::ofstream(stamp) << ""; }
    std::system(("touch -d @500 " + stamp).c_str());
    CHECK(read_status_cache(status, stamp).updated == 1000);
    // Newer stamp (apt update run outside Updoit) wins.
    std::system(("touch -d @2000 " + stamp).c_str());
    CHECK(read_status_cache(status, stamp).updated == 2000);
    // No status file yet: still shows the stamp.
    const auto none = read_status_cache(dir + "/missing", stamp);
    CHECK(!none.valid && none.updated == 2000);
    std::system(("rm -rf " + dir).c_str());
}

void test_status_cache() {
    const auto c = parse_status_cache("checked=1763560000\nupgradable=3\npackages=a b c\n");
    CHECK(c.valid);
    CHECK(c.checked == 1763560000);
    CHECK(c.upgradable == 3);
    CHECK(c.packages.size() == 3);
    const auto d = parse_status_cache("checked=5\nupdated=4\nupgradable=1\nfull_upgradable=7\nautoremovable=2\n");
    CHECK(d.updated == 4 && d.full_upgradable == 7 && d.autoremovable == 2);
    CHECK(parse_status_cache("upgradable=1\n").updated == 0);
    const auto e = parse_status_cache("upgradable=0\ncache_bytes=1048576\n");
    CHECK(e.has_cache_bytes && e.cache_bytes == 1048576);
    CHECK(!parse_status_cache("upgradable=0\n").has_cache_bytes);
    CHECK(!parse_status_cache("").valid);
}

void test_format_bytes() {
    CHECK(format_bytes(512) == "512 B");
    CHECK(format_bytes(2048) == "2 kB");
    CHECK(format_bytes(11 * 1024 * 1024 + 100000) == "11.1 MB");
}

} // namespace

void test_store_apps() {
    // Published catalog: download.package wins, \u escapes decode, junk names are skipped.
    const std::string catalog = R"({"schema": 1, "apps": [
        {"title": "Doody Calls", "version": "2.0.11", "download": {"package": "doodycalls", "size": 12}},
        {"title": "Caf\u00e9 \ud83d\ude00", "package": "cafe-app"},
        {"title": "Bad", "download": {"package": "rm -rf /"}},
        {"title": "Updoit", "download": {"package": "updoit-for-cardputer-zero"}},
        {"title": "Core", "download": {"package": "corepkg"}},
        {"download": {"package": "untitled"}}
    ]})";
    std::map<std::string, std::string> map;
    CHECK(updater::parse_store_registry(catalog, map));
    CHECK(map.size() == 5);
    CHECK(map["doodycalls"] == "Doody Calls");
    CHECK(map["cafe-app"] == "Caf\xc3\xa9 \xf0\x9f\x98\x80");
    CHECK(map["untitled"] == "untitled");
    CHECK(map.count("rm -rf /") == 0);

    // AppStore cache record wraps the catalog in "index" / "full".
    std::map<std::string, std::string> cached;
    CHECK(updater::parse_store_registry(
        R"({"status": "ok", "index": {"apps": [{"title": "A", "download": {"package": "aa"}}]},
            "full": {"apps": [{"title": "B", "download": {"package": "bb"}}]}})",
        cached));
    CHECK(cached.size() == 2);
    CHECK(cached["aa"] == "A" && cached["bb"] == "B");

    std::map<std::string, std::string> none;
    CHECK(!updater::parse_store_registry("{\"apps\": [", none));
    CHECK(!updater::parse_store_registry("{\"other\": 1}", none));
    CHECK(!updater::parse_store_registry("[1, 2]", none));

    // dpkg-query rows: status, package, version, installed-size (kB), essential.
    const std::string dpkg =
        "ii \tdoodycalls\t2.0.11\t20480\tno\n"
        "ii \tcafe-app\t1.0\t\t\n"
        "rc \tuntitled\t0.1\t10\t\n"            // removed, config left: not offered
        "ii \tupdoit-for-cardputer-zero\t0.2.9\t900\t\n" // protected
        "ii \tcorepkg\t1\t1\tyes\n"              // essential
        "ii \tlibc6\t2.36\t9000\tno\n";          // not a store app
    const auto apps = updater::match_installed_store_apps(map, dpkg);
    CHECK(apps.size() == 2);
    if (apps.size() == 2) {
        CHECK(apps[0].package == "cafe-app"); // sorted by title, case-insensitive
        CHECK(apps[0].installed_kb == 0);
        CHECK(apps[1].package == "doodycalls");
        CHECK(apps[1].title == "Doody Calls");
        CHECK(apps[1].version == "2.0.11");
        CHECK(apps[1].installed_kb == 20480);
    }

    CHECK(updater::valid_package_name("lib++-dev.2"));
    CHECK(!updater::valid_package_name("a"));
    CHECK(!updater::valid_package_name("Upper"));
    CHECK(!updater::valid_package_name("x;reboot"));
    CHECK(!updater::valid_package_name("-dash"));
}

void test_releases() {
    // GitHub REST release: name, browser_download_url, size (a number), digest.
    const std::string release = R"({"tag_name": "v0.1.9", "assets": [
        {"name": "m5cardputerzero-recorder_0.1.9_m5stack1_arm64.deb", "size": 123456,
         "browser_download_url": "https://github.com/CardputerZero/Recorder/releases/download/v0.1.9/m5cardputerzero-recorder_0.1.9_m5stack1_arm64.deb",
         "digest": "sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"},
        {"name": "notes.txt", "size": 1e3, "browser_download_url": "https://github.com/x", "digest": null},
        {"name": "no-url"}
    ]})";
    std::vector<updater::ReleaseAsset> assets;
    CHECK(updater::parse_release_assets(release, assets));
    CHECK(assets.size() == 2);
    if (assets.size() == 2) {
        CHECK(assets[0].size == 123456);
        CHECK(assets[0].sha256.size() == 64);
        CHECK(assets[1].sha256.empty());
    }
    CHECK(!updater::parse_release_assets("{\"message\": \"API rate limit exceeded\"}", assets));
    CHECK(!updater::parse_release_assets("not json", assets));

    CHECK(updater::release_asset_version("m5cardputerzero-recorder_0.1.9_m5stack1_arm64.deb",
                                         "m5cardputerzero-recorder_",
                                         updater::kReleaseAssetSuffix) == "0.1.9");
    CHECK(updater::release_asset_version("Camera_1.2.0_m5stack1_arm64.deb", "Camera_",
                                         updater::kReleaseAssetSuffix) == "1.2.0");
    CHECK(updater::release_asset_version("Camera__m5stack1_arm64.deb", "Camera_",
                                         updater::kReleaseAssetSuffix).empty());
    CHECK(updater::release_asset_version("Camera_1;reboot_m5stack1_arm64.deb", "Camera_",
                                         updater::kReleaseAssetSuffix).empty());
    CHECK(updater::release_asset_version("Other_1.0_m5stack1_arm64.deb", "Camera_",
                                         updater::kReleaseAssetSuffix).empty());

    CHECK(updater::parse_launcher_update_info(
              "format=1\r\nversion=1.4.0\r\npackage_version=1.4.0-1\r\ncommit=abcdef1\r\n") ==
          "1.4.0-1");
    CHECK(updater::parse_launcher_update_info("format=1\nversion=1.4.0\n") == "1.4.0");
    CHECK(updater::parse_launcher_update_info("version=1.4.0\n").empty());
    CHECK(updater::parse_launcher_update_info("format=1\nversion=$(reboot)\n").empty());
    CHECK(updater::operation_downloads(updater::Operation::Releases));
    CHECK(!updater::operation_is_direct(updater::Operation::Releases));
}

void test_store_catalog() {
    const std::string md5 = "0123456789abcdef0123456789abcdef";
    const std::string catalog = R"({"apps": [
        {"title": "Demo", "version": "v1.3.0", "review_status": "approved",
         "download": {"type": "deb", "package": "demo-package", "size": "42K",
                      "url": "https://example.com/demo_1.3.0.deb", "md5": ")" + md5 + R"("}},
        {"title": "Pending", "version": "2.0", "review": {"status": "pending"},
         "download": {"package": "pending-app", "url": "https://example.com/p.deb", "md5sum": ")" + md5 + R"("}},
        {"title": "Plain", "version": "1.0", "review_status": "approved",
         "download": {"package": "plain-http", "url": "http://example.com/p.deb", "md5": ")" + md5 + R"("}}
    ]})";
    std::map<std::string, updater::StoreCatalogEntry> entries;
    CHECK(updater::parse_store_catalog(catalog, entries));
    CHECK(entries.size() == 3);
    const auto& demo = entries["demo-package"];
    CHECK(demo.version == "1.3.0"); // "v" stripped, as the AppStore does
    CHECK(demo.approved && demo.md5 == md5);
    CHECK(!entries["pending-app"].approved);
    CHECK(entries["pending-app"].md5 == md5);

    updater::DownloadItem file;
    CHECK(updater::store_update_file("demo-package", demo, file));
    CHECK(file.filename == "demo-package_1.3.0_arm64.deb");
    CHECK(file.size == 0);
    CHECK(updater::aria2_checksum(file) == "md5=" + md5);
    CHECK(!updater::store_update_file("pending-app", entries["pending-app"], file));
    CHECK(!updater::store_update_file("plain-http", entries["plain-http"], file));
    auto bad = demo;
    bad.url = "https://example.com/a b.deb";
    CHECK(!updater::store_update_file("demo-package", bad, file));
    bad = demo;
    bad.md5 = "nothex";
    CHECK(!updater::store_update_file("demo-package", bad, file));

    // The title map is unchanged for the removal list.
    std::map<std::string, std::string> titles;
    CHECK(updater::parse_store_registry(catalog, titles));
    CHECK(titles["demo-package"] == "Demo");

    CHECK(updater::operation_installs_files(updater::Operation::StoreUpdate));
    CHECK(updater::operation_downloads(updater::Operation::StoreUpdate));
    CHECK(!updater::operation_installs_files(updater::Operation::Upgrade));
}

int main() {
    test_store_catalog();
    test_releases();
    test_simulation();
    test_print_uris();
    test_status_lines();
    test_status_cache();
    test_status_cache_stamp();
    test_format_bytes();
    test_store_apps();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("all updater tests passed\n");
    return 0;
}
