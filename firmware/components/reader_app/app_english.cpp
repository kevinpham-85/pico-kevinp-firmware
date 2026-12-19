// App Tieng Anh (KevinP 1.7.0): man cai dat, danh sach, the chi tiet, va cau
// tren vung 2 cua trang chu. Logic chon cau o english_rotation.h.

#include "app_impl.h"
#include "english_data.h"
#include "english_rotation.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <string>
#include <vector>

namespace pico_page {

namespace {

constexpr int kListRows = 8, kListRowHeight = 112, kListTop = 216;

std::string hour_label(int hour) { return std::to_string(hour) + ":00"; }

}  // namespace

// ---------------------------------------------------------------------------
// Kho cau: cac nhom dang bat, theo thu tu co dinh cua english_category_keys.
// ---------------------------------------------------------------------------
std::vector<english_rotation::Pool> ReaderApp::Impl::english_pools() const {
    std::vector<english_rotation::Pool> pools;
    for (std::size_t i = 0; i < english::kCategoryCount; ++i) {
        const auto& item = english::category(i);
        if (std::find(settings.english_categories.begin(), settings.english_categories.end(), item.key) ==
            settings.english_categories.end()) continue;
        const std::string* learned = i < settings.english_learned.size() ? &settings.english_learned[i] : nullptr;
        pools.push_back({i, item.count, learned});
    }
    return pools;
}

std::int64_t ReaderApp::Impl::english_slot(std::int64_t local_seconds) const {
    return english_rotation::slot(local_seconds, settings.english_start_hour, settings.english_end_hour,
                                  settings.english_interval_minutes);
}

english_rotation::Id ReaderApp::Impl::english_current(bool clock_known, std::int64_t local_seconds) const {
    const auto pools = english_pools();
    if (pools.empty()) return {};
    if (!clock_known) return {pools.front().category, 0};
    return english_rotation::pick(english_slot(local_seconds), pools);
}

bool ReaderApp::Impl::english_learned(std::size_t category, std::size_t index) const {
    return category < settings.english_learned.size() &&
           english_rotation::learned(settings.english_learned[category], index);
}

std::optional<std::int64_t> ReaderApp::Impl::english_local_now() const {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (!clock_time::valid(now)) return std::nullopt;
    return clock_time::local_seconds(now, settings.timezone_offset_minutes);
}

// ---------------------------------------------------------------------------
// Luu thong so theo quy trinh apply_settings (persist() KHONG luu thong so).
// ---------------------------------------------------------------------------
bool ReaderApp::Impl::save_english_settings(const ReaderSettings& wanted) {
    if (!begin_settings_edit(true)) return false;
    auto values = edit_snapshot.global_settings;
    values.english_categories = wanted.english_categories;
    values.english_interval_minutes = wanted.english_interval_minutes;
    values.english_start_hour = wanted.english_start_hour;
    values.english_end_hour = wanted.english_end_hour;
    values.english_learned = wanted.english_learned;
    std::string detail;
    if (store.apply_settings(edit_snapshot, values, false, detail) != StoreStatus::Ok) {
        error(trf("英语设置未保存。{reason}。", {{"reason", reason(detail)}}));
        return false;
    }
    settings.english_categories = values.english_categories;
    settings.english_interval_minutes = values.english_interval_minutes;
    settings.english_start_hour = values.english_start_hour;
    settings.english_end_hour = values.english_end_hour;
    settings.english_learned = values.english_learned;
    return true;
}

bool ReaderApp::Impl::toggle_english_learned(std::size_t category, std::size_t index) {
    auto wanted = settings;
    wanted.english_learned.resize(english::kCategoryCount);
    english_rotation::set_learned(wanted.english_learned[category], index, !english_learned(category, index));
    return save_english_settings(wanted);
}

// ---------------------------------------------------------------------------
// Dau man kieu mo-dun: "‹ <noi ve>" ben trai, tieu de 40 dam ben phai, ke o 120.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::english_header(const std::string& back, const std::string& title) {
    const std::string label = "‹ " + back;
    const int label_width = std::min(text_width(label, kRowSize), 330);
    text(label, 28, top_for_middle(ui, kRowSize, 60), kRowSize, label_width, 1);
    hits.push_back({0, 0, label_width + 48, 120, Back});
    const int title_width = std::min(text_width(title, kHeaderSize), 628 - label_width - 24);
    text(title, 656 - title_width, top_for_middle(ui, kHeaderSize, 60, true), kHeaderSize, title_width, 1, true);
    canvas.line(28, 120, 656, 120, 1, 2);
}

// ---------------------------------------------------------------------------
// Man chinh cua app: 5 nhom bat/tat, nhip doi cau, khung gio, nut danh sach.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_english_settings() {
    view = View::EnglishSettings;
    hits.clear();
    canvas.clear();
    english_header(tr("菜单"), tr("英语学习"));

    constexpr int row_height = 110, rows_top = 128;
    for (std::size_t i = 0; i < english::kCategoryCount; ++i) {
        const auto& item = english::category(i);
        const int y = rows_top + static_cast<int>(i) * row_height;
        const bool on = std::find(settings.english_categories.begin(), settings.english_categories.end(), item.key) !=
                        settings.english_categories.end();
        const auto learned = i < settings.english_learned.size()
            ? english_rotation::count_learned(settings.english_learned[i], item.count) : 0;
        const int top = y + (row_height - 2 * kRowLine) / 2;
        text(tr(item.name), 28, top, kRowSize, 500, on ? 1 : 3, true);
        text(trf("{count} 条 · 已掌握 {learned}", {{"count", std::to_string(item.count)}, {"learned", std::to_string(learned)}}),
             28, top + kRowLine, kRowSize, 500, 3);
        draw_switch(EnglishCategoryBase + static_cast<int>(i), 656 - 100, y + row_height / 2, on);
        canvas.line(28, y + row_height - 1, 656, y + row_height - 1, 8, 1);
    }

    // Ba dong [-] gia tri [+]: nhip doi cau, gio bat dau, gio ket thuc.
    const auto stepper = [&](const char* label, const std::string& value, int middle, int down, bool can_down, bool can_up) {
        constexpr int step = 80, value_width = 168;
        const int plus_x = 656 - step, minus_x = plus_x - value_width - step, step_y = middle - step / 2;
        text(label, 28, top_for_middle(ui, kRowSize, middle), kRowSize, minus_x - 28 - 12, 1);
        if (can_down) button(down, "−", minus_x, step_y, step, step, false, 44);
        else disabled_button("−", minus_x, step_y, step, step, 44);
        if (can_up) button(down + 1, "+", plus_x, step_y, step, step, false, 44);
        else disabled_button("+", plus_x, step_y, step, step, 44);
        center(value, minus_x + step, top_for_middle(ui, kRowSize, middle, true), value_width, kRowSize, 1, true);
    };
    const auto& choices = ReaderSettings::english_interval_choices;
    const int minutes = settings.english_interval_minutes;
    const std::string interval = minutes >= 1440 ? std::string(tr("每天")) : minutes % 60 == 0
        ? std::to_string(minutes / 60) + tr(" 小时") : trf("{minutes} 分钟", {{"minutes", std::to_string(minutes)}});
    stepper(tr("换句间隔"), interval, 744, EnglishIntervalDown, minutes > choices[0],
            minutes < choices[std::size(choices) - 1]);
    const int start = settings.english_start_hour, end = settings.english_end_hour;
    stepper(tr("开始时间"), hour_label(start), 840, EnglishStartDown, start > 0, start + 1 < end);
    stepper(tr("结束时间"), hour_label(end), 936, EnglishEndDown, end - 1 > start, end < 23);
    canvas.line(28, 992, 656, 992, 1, 2);
    button(EnglishListOpen, tr("查看列表 ›"), 28, 1008, 628, 96, false, kRowSize);
    if (!english_notice.empty()) title_lines(english_notice, 28, 1116, 628, kRowSize, false, 1, 3);
    english_notice.clear();
}

void ReaderApp::Impl::english_settings_control(int id) {
    if (id == EnglishListOpen) {
        // Mo dung trang chua cau dang hien tren trang chu (neu nhom do dang bat).
        const auto local = english_local_now();
        const auto current = english_current(local.has_value(), local.value_or(0));
        english_list_category = current.category;
        english_list_page = current.index / kListRows;
        draw_english_list();
        overlay();
        return;
    }
    auto wanted = settings;
    if (id >= EnglishCategoryBase && id < EnglishCategoryBase + static_cast<int>(english::kCategoryCount)) {
        const char* key = english::category(static_cast<std::size_t>(id - EnglishCategoryBase)).key;
        auto& list = wanted.english_categories;
        const auto found = std::find(list.begin(), list.end(), key);
        if (found != list.end()) {
            if (list.size() == 1) {
                english_notice = tr("至少保留一类");
                draw_english_settings();
                overlay();
                return;
            }
            list.erase(found);
        } else {
            // Giu thu tu chuan de tep cau hinh on dinh.
            std::vector<std::string> ordered;
            for (const char* candidate : ReaderSettings::english_category_keys)
                if (candidate == std::string(key) || std::find(list.begin(), list.end(), candidate) != list.end())
                    ordered.emplace_back(candidate);
            list = std::move(ordered);
        }
    } else if (id == EnglishIntervalDown || id == EnglishIntervalUp) {
        const auto& choices = ReaderSettings::english_interval_choices;
        const int count = static_cast<int>(std::size(choices));
        int index = 0;
        while (index + 1 < count && choices[index] < wanted.english_interval_minutes) ++index;
        index = std::clamp(index + (id == EnglishIntervalUp ? 1 : -1), 0, count - 1);
        wanted.english_interval_minutes = choices[index];
    } else if (id == EnglishStartDown || id == EnglishStartUp) {
        wanted.english_start_hour = std::clamp(wanted.english_start_hour + (id == EnglishStartUp ? 1 : -1), 0,
                                               wanted.english_end_hour - 1);
    } else if (id == EnglishEndDown || id == EnglishEndUp) {
        wanted.english_end_hour = std::clamp(wanted.english_end_hour + (id == EnglishEndUp ? 1 : -1),
                                             wanted.english_start_hour + 1, 23);
    } else return;
    if (!save_english_settings(wanted)) return;
    draw_english_settings();
    overlay();
}

// ---------------------------------------------------------------------------
// Danh sach: 8 muc mot trang, cham dong de mo the, cham o vuong de danh dau.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_english_list() {
    view = View::EnglishList;
    hits.clear();
    canvas.clear();
    const auto& item = english::category(english_list_category);
    english_header(tr("英语学习"), tr(item.name));
    const std::size_t pages = std::max<std::size_t>(1, (item.count + kListRows - 1) / kListRows);
    english_list_page = std::min(english_list_page, pages - 1);

    // Dong chuyen nhom: [‹] "Nhom 2/5 · da thuoc 12/300" [›]
    constexpr int switch_middle = 168, arrow = 80;
    button(EnglishListPrevCategory, "‹", 28, switch_middle - 36, arrow, 72, false, kHeaderSize);
    button(EnglishListNextCategory, "›", 656 - arrow, switch_middle - 36, arrow, 72, false, kHeaderSize);
    const auto learned_count = english_list_category < settings.english_learned.size()
        ? english_rotation::count_learned(settings.english_learned[english_list_category], item.count) : 0;
    center(trf("已掌握 {learned} / {count}", {{"learned", std::to_string(learned_count)}, {"count", std::to_string(item.count)}}),
           28 + arrow, top_for_middle(ui, kRowSize, switch_middle), 628 - 2 * arrow, kRowSize, 3);
    canvas.line(28, kListTop - 6, 656, kListTop - 6, 1, 2);

    const std::size_t first = english_list_page * kListRows;
    for (int row = 0; row < kListRows; ++row) {
        const std::size_t index = first + static_cast<std::size_t>(row);
        if (index >= item.count) break;
        const auto& entry = item.entries[index];
        const int y = kListTop + row * kListRowHeight;
        const int top = y + (kListRowHeight - 2 * kRowLine) / 2;
        text(entry.phrase, 28, top, kRowSize, 516, 1, true);
        text(entry.meaning, 28, top + kRowLine, kRowSize, 516, 3);
        hits.push_back({0, y, 560, kListRowHeight, EnglishItemBase + row});
        // O vuong 48: da thuoc thi to den kem dau tick trang.
        const bool done = english_learned(english_list_category, index);
        const int box_x = 596, box_y = y + kListRowHeight / 2 - 24;
        if (done) {
            canvas.fill_rect(box_x, box_y, 48, 48, 1);
            canvas.line(box_x + 10, box_y + 25, box_x + 20, box_y + 35, 15, 5);
            canvas.line(box_x + 20, box_y + 35, box_x + 39, box_y + 13, 15, 5);
        } else outline(box_x, box_y, 48, 48, 3);
        hits.push_back({564, y, 120, kListRowHeight, EnglishLearnedBase + row});
        canvas.line(28, y + kListRowHeight - 1, 656, y + kListRowHeight - 1, 8, 1);
    }
    footer_bar("", english_list_page, pages);
}

void ReaderApp::Impl::english_list_control(int id) {
    const auto& item = english::category(english_list_category);
    const std::size_t pages = std::max<std::size_t>(1, (item.count + kListRows - 1) / kListRows);
    if (id == Prev || id == Next) {
        if (id == Prev && english_list_page) --english_list_page;
        else if (id == Next && english_list_page + 1 < pages) ++english_list_page;
        else return;
    } else if (id == EnglishListPrevCategory || id == EnglishListNextCategory) {
        const auto count = english::kCategoryCount;
        english_list_category = (english_list_category + (id == EnglishListNextCategory ? 1 : count - 1)) % count;
        english_list_page = 0;
    } else if (id >= EnglishItemBase && id < EnglishItemBase + kListRows) {
        english_item_index = english_list_page * kListRows + static_cast<std::size_t>(id - EnglishItemBase);
        if (english_item_index >= item.count) return;
        draw_english_item();
        overlay();
        return;
    } else if (id >= EnglishLearnedBase && id < EnglishLearnedBase + kListRows) {
        const auto index = english_list_page * kListRows + static_cast<std::size_t>(id - EnglishLearnedBase);
        if (index >= item.count || !toggle_english_learned(english_list_category, index)) return;
    } else return;
    draw_english_list();
    overlay();
}

// ---------------------------------------------------------------------------
// The chi tiet: cum tu 44 dam, nghia, vi du, nut da thuoc; lat truoc/sau.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_english_item() {
    view = View::EnglishItem;
    hits.clear();
    canvas.clear();
    const auto& item = english::category(english_list_category);
    english_item_index = std::min(english_item_index, item.count ? item.count - 1 : 0);
    const auto& entry = item.entries[english_item_index];
    english_header(tr(item.name), "");
    int y = 152;
    y += title_lines(entry.phrase, 28, y, 628, 44, true, 3) + 24;
    y += wrapped(entry.meaning, 28, y, 628, kRowSize) + 36;
    canvas.line(28, y - 18, 200, y - 18, 8, 2);
    wrapped(entry.example, 28, y, 628, kRowSize, true, 3);
    const bool done = english_learned(english_list_category, english_item_index);
    button(EnglishItemToggle, done ? tr("已掌握") : tr("标记为已掌握"), 28, 992, 628, 96, done, kRowSize);
    const std::string middle = std::to_string(english_item_index + 1) + " / " + std::to_string(item.count);
    footer_bar(english_item_index ? tr("‹ 上一个") : "", middle, english_item_index + 1 < item.count ? tr("下一个 ›") : "");
}

void ReaderApp::Impl::english_item_control(int id) {
    const auto& item = english::category(english_list_category);
    if (id == Prev && english_item_index) --english_item_index;
    else if (id == Next && english_item_index + 1 < item.count) ++english_item_index;
    else if (id == EnglishItemToggle) {
        if (!toggle_english_learned(english_list_category, english_item_index)) return;
    } else return;
    english_list_page = english_item_index / kListRows;  // ve danh sach thi dung trang
    draw_english_item();
    overlay();
}

// K1 lui mot cap: the -> danh sach -> man app -> Menu.
void ReaderApp::Impl::english_back() {
    if (view == View::EnglishItem) draw_english_list();
    else if (view == View::EnglishList) draw_english_settings();
    else { menu_back(); return; }
    overlay();
}

}  // namespace pico_page
