/*
 * SPDX-License-Identifier: MIT
 */

#include "updoit_screens.h"

#include "screen_style.h"
#include "arrow.h"
#include "i18n.h"

#include <algorithm>
#include <array>

namespace screen {
namespace {

// A statistic's tone, in the launcher badge's colours (scripts/render-icons.sh);
// held in the USER_1 state so that it outranks the muted text colour.
void tone_cb(lv_observer_t* observer, lv_subject_t* subject) {
    auto* label = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
    const int32_t tone = lv_subject_get_int(subject);
    uint32_t hex = 0;
    switch (tone) {
        case viewmodel::BaseViewModel::kToneGreen: hex = 0x2E9E4F; break;
        case viewmodel::BaseViewModel::kToneYellow: hex = 0xFFC107; break;
        case viewmodel::BaseViewModel::kToneRed: hex = 0xE5383B; break;
        default: break;
    }
    if (hex == 0) {
        lv_obj_remove_state(label, LV_STATE_USER_1);
        return;
    }
    lv_obj_set_style_text_color(label, lv_color_hex(hex), LV_STATE_USER_1);
    lv_obj_add_state(label, LV_STATE_USER_1);
}

// The keys' centres, 4 to 8, as the bar's (navbar.cpp); 3 and 9 are at the
// screen's edges.
constexpr std::array<int32_t, model::kMenuPageSize> kKeyCentreX = {54, 109, 162, 213, 266};
constexpr int32_t kColumnWidth = 50;
constexpr int32_t kTop = 18;         // under the counts line
constexpr int32_t kNotchHeight = 4;  // the tick down to each key, as the bottom bar's
constexpr int32_t kLabelHeight = 30; // two lines of the option's name, at the foot
constexpr int32_t kArrowInset = 6;

// Each option's name, in two lines at most, over its key. apt's own stay as
// they are.
constexpr std::array<const char*, model::kMenuItemCount> kColumnLabels = {
    "apt\nupdate", "pre-\nfetch", "apt\nupgrade", "dist-\nupgrade", "auto-\nremove",
    "apt\nclean",  "store\napps",   "daily\ncheck", "GitHub\nreleases",
};

int page_of(int index) { return index / model::kMenuPageSize; }

} // namespace

MenuScreen::MenuScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void MenuScreen::build_content(lv_obj_t* content) {
    auto* dark = view_model().dark_mode_subject();

    // Down to the keys, over the bottom bar: the options name themselves.
    lv_obj_set_height(content, view::kScreenHeight - view::kTitleBarHeight);

    auto* status = style::label(content, dark, style::font(assets(), 12));
    reactive::bind_label_text(status, view_model().updates_text_subject());
    style::accent(status, dark, style::Accent::Part::Text, style::Accent::Tone::Muted);
    lv_obj_set_width(status, LV_PCT(100));
    lv_label_set_long_mode(status, LV_LABEL_LONG_DOT);
    lv_obj_set_style_pad_hor(status, 8, 0);
    lv_obj_align(status, LV_ALIGN_TOP_LEFT, 0, 2);

    // A column over each key: its name at the foot, its count or state written
    // up it, each in two lines at most.
    const int32_t height = view::kScreenHeight - view::kTitleBarHeight - kTop - kNotchHeight;
    for (int i = 0; i < model::kMenuItemCount; ++i) {
        auto* column = style::box(content);
        lv_obj_set_size(column, kColumnWidth, height);
        lv_obj_align(column, LV_ALIGN_TOP_LEFT, kKeyCentreX[i % model::kMenuPageSize] - kColumnWidth / 2,
                     kTop);
        lv_obj_set_style_radius(column, 6, 0);
        lv_obj_set_style_bg_opa(column, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_opa(column, LV_OPA_COVER, LV_STATE_CHECKED);
        lv_obj_set_style_border_width(column, 0, 0);
        lv_obj_set_style_border_width(column, 1, LV_STATE_CHECKED);
        style::accent(column, dark, style::Accent::Part::Bg, style::Accent::Tone::Card);
        style::accent(column, dark, style::Accent::Part::Border, style::Accent::Tone::Primary);
        lv_obj_add_flag(column, LV_OBJ_FLAG_OVERFLOW_VISIBLE); // the turned text, before it is turned

        auto* label = style::label(column, dark, style::font(assets(), 11),
                                   i18n::tr(kColumnLabels[static_cast<size_t>(i)]));
        lv_obj_set_width(label, kColumnWidth);
        lv_obj_set_style_max_height(label, kLabelHeight, 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_line_space(label, -1, 0);
        lv_obj_set_style_text_letter_space(label, -1, 0); // "upgrade" in a column
        lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -3);

        // Turned a quarter, to read upward, as a book's spine. Its height is
        // its lines', so that one line sits in the middle as two do.
        const int32_t length = height - kLabelHeight - 8;
        auto* stat = style::label(column, dark, style::font(assets(), 12));
        reactive::bind_label_text(stat, view_model().menu_hint_subject(i));
        lv_obj_set_width(stat, length);
        lv_obj_set_height(stat, LV_SIZE_CONTENT);
        lv_obj_set_style_max_height(stat, 36, 0);
        lv_label_set_long_mode(stat, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_line_space(stat, -1, 0);
        lv_obj_set_style_text_align(stat, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_transform_pivot_x(stat, LV_PCT(50), 0);
        lv_obj_set_style_transform_pivot_y(stat, LV_PCT(50), 0);
        lv_obj_set_style_transform_rotation(stat, 2700, 0);
        lv_obj_align(stat, LV_ALIGN_CENTER, 0, -(kLabelHeight / 2));
        style::accent(stat, dark, style::Accent::Part::Text, style::Accent::Tone::Muted);
        lv_subject_add_observer_obj(view_model().menu_tone_subject(i), tone_cb, stat, nullptr);

        // A tick from the column down to its key, as under the bottom bar's
        // words, so the number below reads as the key that runs it.
        auto* notch = lv_obj_create(content);
        lv_obj_remove_style_all(notch);
        lv_obj_set_size(notch, 2, kNotchHeight);
        lv_obj_remove_flag(notch, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_opa(notch, LV_OPA_70, 0);
        style::accent(notch, dark, style::Accent::Part::Bg, style::Accent::Tone::Muted);
        lv_obj_set_pos(notch, kKeyCentreX[i % model::kMenuPageSize] - 1, kTop + height);
        columns_[static_cast<size_t>(i)] = column;
        notches_[static_cast<size_t>(i)] = notch;
    }

    // Over 3 and 9, the red arrows, where there is a page that way.
    using view::widgets::Arrow;
    less_ = view::widgets::arrow(content, Arrow::Left);
    lv_obj_align(less_, LV_ALIGN_TOP_LEFT, kArrowInset, kTop + height / 2 - view::widgets::arrow_h(Arrow::Left) / 2);
    more_ = view::widgets::arrow(content, Arrow::Right);
    lv_obj_align(more_, LV_ALIGN_TOP_RIGHT, -kArrowInset, kTop + height / 2 - view::widgets::arrow_h(Arrow::Right) / 2);

    reactive::observe_obj(content, view_model().menu_index_subject(), index_cb, this);
}

void MenuScreen::index_cb(lv_observer_t* observer, lv_subject_t*) {
    static_cast<MenuScreen*>(lv_observer_get_user_data(observer))->show_page();
}

void MenuScreen::show_page() {
    const int index = lv_subject_get_int(view_model().menu_index_subject());
    const int page = page_of(index);
    for (int i = 0; i < model::kMenuItemCount; ++i) {
        auto* column = columns_[static_cast<size_t>(i)];
        for (auto* obj : {column, notches_[static_cast<size_t>(i)]}) {
            if (page_of(i) == page) {
                lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
            }
            else {
                lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
            }
        }
        if (i == index) {
            lv_obj_add_state(column, LV_STATE_CHECKED);
        }
        else {
            lv_obj_remove_state(column, LV_STATE_CHECKED);
        }
    }
    if (page > 0) {
        lv_obj_remove_flag(less_, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_add_flag(less_, LV_OBJ_FLAG_HIDDEN);
    }
    if (page + 1 < model::kMenuPages) {
        lv_obj_remove_flag(more_, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_add_flag(more_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool MenuScreen::handle_key(uint32_t key) {
    auto& vm = view_model();
    const int index = lv_subject_get_int(vm.menu_index_subject());
    const int page = page_of(index);
    switch (key) {
        case LV_KEY_UP:
        case LV_KEY_LEFT:
        case 'f': // f/x: up/down without fn
        case 'F':
        case 'z': // z/c: left/right, as labelled on the keys
        case 'Z':
            vm.menu_move(-1);
            return true;
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
        case 'x':
        case 'X':
        case 'c':
        case 'C':
            vm.menu_move(1);
            return true;
        case '3': // the page before, the same column
            if (page > 0) {
                vm.menu_focus(index - model::kMenuPageSize);
            }
            return true;
        case '9': // the page after, the same column or its last
            if (page + 1 < model::kMenuPages) {
                vm.menu_focus(std::min(index + model::kMenuPageSize, model::kMenuItemCount - 1));
            }
            return true;
        case LV_KEY_ENTER:
            vm.menu_select();
            return true;
        case LV_KEY_ESC:
            vm.back();
            return true;
        default:
            break;
    }
    if (key >= '4' && key <= '8') {
        const int option = page * model::kMenuPageSize + static_cast<int>(key - '4');
        if (option < model::kMenuItemCount) {
            vm.menu_select(option);
        }
        return true;
    }
    return key == '1' || key == '2'; // nothing, but not typed anywhere either
}

} // namespace screen
