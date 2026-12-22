/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

namespace model {

enum class AppPage {
    Password = 0, // sudo password entry
    Menu     = 1, // pick an apt operation
    Confirm  = 2, // review the plan
    Progress = 3, // downloading / installing
    Result   = 4, // done / failed / cancelled
    Apps     = 5, // installed store apps, pick some to remove
};

constexpr int kMenuItemCount = 9;
// The menu's options come five to a page, one over each of the keys 4 to 8;
// 3 and 9 turn the page.
constexpr int kMenuPageSize = 5;
constexpr int kMenuPages = (kMenuItemCount + kMenuPageSize - 1) / kMenuPageSize;
// Opens the store-apps page (not an apt operation by itself).
constexpr int kMenuStoreApps = 6;
// Switch APT's daily list refresh on/off (not an apt operation).
constexpr int kMenuDailyRefresh = 7;
// Last row: check CardputerZero's GitHub releases (launcher + bundled apps) and install
// newer packages. Started by hand only.
constexpr int kMenuReleases = 8;

class BaseModel {
public:
    const char* app_title() const;

    bool dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    AppPage current_page() const;
    void set_current_page(AppPage page);

    int menu_index() const;
    void move_menu(int delta);
    void set_menu_index(int index);

private:
    bool dark_mode_ = true;
    AppPage current_page_ = AppPage::Menu;
    int menu_index_ = 0;
};

} // namespace model
