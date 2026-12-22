/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "subjects.h"
#include "base_model.h"

#include "privilege.h"
#include "store_apps.h"
#include "upgrade_job.h"

#include "lvgl.h"

#include <atomic>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace viewmodel {

class BaseViewModel {
public:
    BaseViewModel();
    ~BaseViewModel();

    BaseViewModel(const BaseViewModel&) = delete;
    BaseViewModel& operator=(const BaseViewModel&) = delete;

    // Detects root/sudo and picks the first page. Call once after construction.
    void start();
    // Polls the worker thread and publishes its state. Call from an LVGL timer (UI thread).
    void tick();

    // ---- shared ----
    lv_subject_t* title_subject();
    lv_subject_t* dark_mode_subject();
    lv_subject_t* current_page_subject();
    lv_subject_t* quit_requested_subject();

    bool is_dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();
    model::AppPage current_page() const;
    void request_quit();
    // False while apt/dpkg is running: quitting then would only hide the window, but the
    // user should see the result.
    bool can_quit() const;
    // Whether back() would quit: there is no page to go back to.
    bool back_quits() const;

    // ---- password page ----
    lv_subject_t* password_mask_subject();
    lv_subject_t* password_message_subject();
    lv_subject_t* password_busy_subject();
    void password_append(char c);
    void password_backspace();
    void password_submit();

    // ---- menu page ----
    lv_subject_t* menu_index_subject();
    lv_subject_t* updates_text_subject();
    static const char* menu_label(int index);
    lv_subject_t* menu_hint_subject(int index);
    // The colour of each option's statistic, as on the launcher icon's badge.
    enum MenuTone : int32_t { kToneMuted = 0, kToneGreen, kToneYellow, kToneRed };
    lv_subject_t* menu_tone_subject(int index);
    // Label of the daily-refresh row, which changes with its state.
    lv_subject_t* daily_label_subject();
    void menu_move(int delta);
    void menu_select(int index = -1);
    // Move the focus to an option without running it.
    void menu_focus(int index);

    // ---- confirm page ----
    lv_subject_t* confirm_summary_subject();
    std::vector<std::string> plan_lines() const;
    void confirm();

    // ---- progress page ----
    lv_subject_t* progress_title_subject();
    lv_subject_t* progress_detail_subject();
    lv_subject_t* progress_value_subject(); // 0..1000
    lv_subject_t* file_name_subject(int slot);
    lv_subject_t* file_value_subject(int slot); // 0..1000, -1 = hidden
    lv_subject_t* log_line_subject();
    lv_subject_t* can_cancel_subject();
    lv_subject_t* syncing_subject(); // true while fetching from the network (header SYNC)

    // ---- result page ----
    lv_subject_t* result_title_subject();
    lv_subject_t* result_text_subject();
    lv_subject_t* result_tone_subject(); // 0 ok, 1 failed, 2 cancelled

    // ---- store apps page ----
    struct AppRow {
        std::string title;
        std::string detail; // installed size, or "old > new" when an update is available
        bool marked = false;
        bool update = false;
    };
    lv_subject_t* apps_status_subject();
    lv_subject_t* apps_index_subject();
    // Bumped whenever the rows change (list loaded, a mark toggled).
    lv_subject_t* apps_revision_subject();
    std::vector<AppRow> app_rows() const;
    void apps_move(int delta);
    void apps_toggle();
    void apps_reload();
    // Plans `apt-get remove` for the marked apps, or the selected one if none is marked.
    void apps_remove();
    // Downloads and installs the catalog version of the marked apps that have one, or of
    // the selected app if none of the marked ones does.
    void apps_update();

    // Esc on any page: cancel / back / quit, depending on where we are.
    void back();

    static constexpr int kFileSlots = 2;

private:
    void show_page(model::AppPage page);
    void refresh_updates_text();
    void refresh_daily_row();
    void toggle_daily_refresh();
    void publish_job(const updater::JobSnapshot& s);
    void publish_password_mask();
    void open_apps();
    void count_store_apps();
    void set_store_count(const updater::StoreAppList& list);
    void refresh_store_row();
    void finish_apps_load(const updater::StoreAppList& list);
    void begin_progress(updater::Operation op);

    model::BaseModel model_;
    updater::Privilege privilege_;
    std::unique_ptr<updater::UpgradeJob> job_;
    uint32_t job_revision_ = 0;
    updater::Phase last_phase_ = updater::Phase::Idle;

    std::string password_input_;
    std::future<bool> auth_future_;

    std::future<updater::StoreAppList> apps_future_;
    std::atomic<bool> apps_cancel_{false};
    // The menu's store apps statistic: counted from the AppStore's cache only (no
    // network) at start and on each return to the menu, and from every full load.
    std::future<updater::StoreAppList> store_count_future_;
    std::atomic<bool> store_count_cancel_{false};
    int store_apps_ = -1;    // -1: not known
    int store_updates_ = 0;
    std::vector<updater::StoreApp> apps_;
    std::vector<bool> apps_marked_;
    bool apps_loading_ = false;
    // A removal started from the apps page returns there instead of the menu.
    bool return_to_apps_ = false;

    reactive::StringSubject<32> title_subject_;
    reactive::BoolSubject dark_mode_subject_;
    reactive::IntSubject current_page_subject_;
    reactive::BoolSubject quit_requested_subject_;

    reactive::StringSubject<64> password_mask_subject_;
    reactive::StringSubject<64> password_message_subject_;
    reactive::BoolSubject password_busy_subject_;

    reactive::IntSubject menu_index_subject_;
    reactive::StringSubject<64> updates_text_subject_;

    reactive::StringSubject<96> confirm_summary_subject_;

    reactive::StringSubject<48> progress_title_subject_;
    reactive::StringSubject<96> progress_detail_subject_;
    reactive::IntSubject progress_value_subject_;
    reactive::StringSubject<64> menu_hint_subject_[model::kMenuItemCount]; // two lines, in any language
    reactive::IntSubject menu_tone_subject_[model::kMenuItemCount];
    reactive::StringSubject<32> daily_label_subject_;
    bool daily_refresh_on_ = false;
    reactive::StringSubject<64> file_name_subject_[kFileSlots];
    reactive::IntSubject file_value_subject_[kFileSlots];
    reactive::StringSubject<128> log_line_subject_;
    reactive::BoolSubject can_cancel_subject_;
    reactive::BoolSubject syncing_subject_;

    reactive::StringSubject<32> result_title_subject_;
    reactive::StringSubject<512> result_text_subject_;
    reactive::IntSubject result_tone_subject_;

    reactive::StringSubject<96> apps_status_subject_;
    reactive::IntSubject apps_index_subject_;
    reactive::IntSubject apps_revision_subject_;
};

} // namespace viewmodel
