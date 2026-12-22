/*
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <array>

#include "base_screen.h"

namespace screen {

class PasswordScreen : public BaseScreen {
public:
    PasswordScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

private:
    void build_content(lv_obj_t* content) override;
    bool handle_key(uint32_t key) override;
};

class MenuScreen : public BaseScreen {
public:
    MenuScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

private:
    void build_content(lv_obj_t* content) override;
    bool handle_key(uint32_t key) override;
    void show_page();
    static void index_cb(lv_observer_t* observer, lv_subject_t* subject);

    std::array<lv_obj_t*, model::kMenuItemCount> columns_{};
    std::array<lv_obj_t*, model::kMenuItemCount> notches_{};
    lv_obj_t* less_{nullptr};
    lv_obj_t* more_{nullptr};
};

class ConfirmScreen : public BaseScreen {
public:
    ConfirmScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

private:
    void build_content(lv_obj_t* content) override;
    bool handle_key(uint32_t key) override;
    lv_obj_t* list_{nullptr};
};

class ProgressScreen : public BaseScreen {
public:
    ProgressScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

private:
    void build_content(lv_obj_t* content) override;
    bool handle_key(uint32_t key) override;
};

class ResultScreen : public BaseScreen {
public:
    ResultScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

private:
    void build_content(lv_obj_t* content) override;
    bool handle_key(uint32_t key) override;
    lv_obj_t* scroller_{nullptr};
};

class AppsScreen : public BaseScreen {
public:
    AppsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    // Rebuilds the rows from the view model (list loaded or a mark toggled).
    void rebuild_rows();

private:
    void build_content(lv_obj_t* content) override;
    bool handle_key(uint32_t key) override;
    lv_obj_t* list_{nullptr};
};

} // namespace screen
