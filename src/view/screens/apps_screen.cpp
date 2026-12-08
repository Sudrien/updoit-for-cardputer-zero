/*
 * SPDX-License-Identifier: MIT
 */

#include "updoit_screens.h"

#include "screen_style.h"

namespace screen {
namespace {

constexpr int kRowHeight = 17;
constexpr int kVisibleRows = 5;

void row_selected_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* row = lv_observer_get_target_obj(observer);
    const auto index = static_cast<int>(reinterpret_cast<intptr_t>(lv_observer_get_user_data(observer)));
    if (lv_subject_get_int(subject) == index) {
        lv_obj_add_state(row, LV_STATE_CHECKED);
        lv_obj_scroll_to_view(row, LV_ANIM_OFF);
    }
    else {
        lv_obj_remove_state(row, LV_STATE_CHECKED);
    }
}

void revision_observer(lv_observer_t* observer, lv_subject_t* /*subject*/) {
    static_cast<AppsScreen*>(lv_observer_get_user_data(observer))->rebuild_rows();
}

} // namespace

AppsScreen::AppsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void AppsScreen::build_content(lv_obj_t* content) {
    auto* dark = view_model().dark_mode_subject();

    auto* column = style::box(content);
    lv_obj_set_size(column, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(column, 8, 0);
    lv_obj_set_style_pad_top(column, 3, 0);
    lv_obj_set_style_pad_row(column, 0, 0);

    const auto* status_font = style::font(assets(), 12);
    auto* status = style::label(column, dark, status_font);
    // One line, cut with dots (a fixed height stops the label from wrapping).
    lv_label_set_long_mode(status, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(status, LV_PCT(100), lv_font_get_line_height(status_font));
    reactive::bind_label_text(status, view_model().apps_status_subject());
    style::accent(status, dark, style::Accent::Part::Text, style::Accent::Tone::Muted);

    list_ = style::box(column);
    lv_obj_set_width(list_, LV_PCT(100));
    lv_obj_set_height(list_, kVisibleRows * kRowHeight);
    lv_obj_add_flag(list_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(list_, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(list_, LV_DIR_VER);
    lv_obj_remove_flag(list_, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);

    // Fires once now (initial build) and on every change of the list or the marks.
    reactive::observe_obj(list_, view_model().apps_revision_subject(), revision_observer, this);
}

void AppsScreen::rebuild_rows() {
    if (!list_) {
        return;
    }
    auto* dark = view_model().dark_mode_subject();
    const int32_t scroll = lv_obj_get_scroll_y(list_);
    lv_obj_clean(list_); // the rows' observers go with them

    const auto rows = view_model().app_rows();
    for (size_t i = 0; i < rows.size(); ++i) {
        auto* row = style::box(list_);
        lv_obj_set_size(row, LV_PCT(100), kRowHeight);
        lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_hor(row, 6, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_20, LV_STATE_CHECKED);
        style::accent(row, dark, style::Accent::Part::Bg, style::Accent::Tone::Primary);

        // Mark column, in the accent colour like the menu's hotkeys.
        auto* mark = style::label(row, dark, style::font(assets(), 14, true), rows[i].marked ? "[x]" : "[ ]");
        style::accent(mark, dark, style::Accent::Part::Text,
                      rows[i].marked ? style::Accent::Tone::Primary : style::Accent::Tone::Muted);
        lv_obj_align(mark, LV_ALIGN_LEFT_MID, 0, 0);

        auto* detail = style::label(row, dark, style::font(assets(), 12), rows[i].detail.c_str());
        lv_obj_align(detail, LV_ALIGN_RIGHT_MID, 0, 0);
        // An available update ("1.2 > 1.3") stands out in the accent colour.
        style::accent(detail, dark, style::Accent::Part::Text,
                      rows[i].update ? style::Accent::Tone::Primary : style::Accent::Tone::Muted);

        const auto* name_font = style::font(assets(), 14, true);
        auto* name = style::label(row, dark, name_font, rows[i].title.c_str());
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        // One line, leaving room for the size (or versions) on the right.
        lv_obj_update_layout(row);
        const int32_t room = lv_obj_get_content_width(row) - 26 - lv_obj_get_width(detail) - 6;
        lv_obj_set_size(name, room > 60 ? (room < 200 ? room : 200) : 60,
                        lv_font_get_line_height(name_font));
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 26, 0);

        reactive::observe_obj(row, view_model().apps_index_subject(), row_selected_observer,
                              reinterpret_cast<void*>(static_cast<intptr_t>(i)));
    }
    lv_obj_update_layout(list_);
    lv_obj_scroll_to_y(list_, scroll, LV_ANIM_OFF);
    // Keep the selected row in view after the restore.
    const int sel = lv_subject_get_int(view_model().apps_index_subject());
    if (sel >= 0 && sel < static_cast<int>(lv_obj_get_child_count(list_))) {
        lv_obj_scroll_to_view(lv_obj_get_child(list_, sel), LV_ANIM_OFF);
    }
}

bool AppsScreen::handle_key(uint32_t key) {
    auto& vm = view_model();
    switch (key) {
        case LV_KEY_UP:
        case LV_KEY_LEFT:
        case 'f':
        case 'F':
        case 'z':
        case 'Z':
            vm.apps_move(-1);
            return true;
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
        case 'x':
        case 'X':
        case 'c':
        case 'C':
            vm.apps_move(1);
            return true;
        case ' ':
            vm.apps_toggle();
            return true;
        case 'r':
        case 'R':
            vm.apps_reload();
            return true;
        case 'u':
        case 'U':
            vm.apps_update();
            return true;
        case LV_KEY_ENTER:
            vm.apps_remove();
            return true;
        case LV_KEY_ESC:
            vm.back();
            return true;
        default:
            return false;
    }
}

} // namespace screen
