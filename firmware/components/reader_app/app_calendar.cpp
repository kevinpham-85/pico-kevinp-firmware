// Lich thang am duong (KevinP 1.7.3): luoi thang, chi tiet ngay, gio hoang dao,
// viec nen lam / nen tranh, ngay le va ngay rieng (PicoPage/calendar.txt).
// Chay offline hoan toan. Logic o lunar_almanac.h.

#include "app_impl.h"
#include "lunar_almanac.h"
#include "pico_page/clock_time.h"

#include <algorithm>
#include <ctime>
#include <string>

namespace pico_page {

namespace {

constexpr int kGridLeft = 6, kCellWidth = 96, kGridTop = 244, kRowHeight = 104;

int weekday_monday_first(long jd) { return static_cast<int>(((jd % 7) + 7) % 7); }  // 0 = thu Hai
int tm_weekday(long jd) { return static_cast<int>(((jd + 1) % 7 + 7) % 7); }        // 0 = Chu nhat

int days_in_month(int month, int year) {
    static constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) return 29;
    return days[month - 1];
}

std::string join(const std::vector<std::string>& items, const char* separator) {
    std::string out;
    for (const auto& item : items) {
        if (!out.empty()) out += separator;
        out += item;
    }
    return out;
}

const char* weekday_key(long jd) {
    // Ten thu viet thuong (trang chu dung ban in hoa).
    static const char* const names[] = {"日历星期日", "日历星期一", "日历星期二", "日历星期三",
                                        "日历星期四", "日历星期五", "日历星期六"};
    return names[tm_weekday(jd)];
}

}  // namespace

long ReaderApp::Impl::calendar_today() const {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (!clock_time::valid(now)) return 0;
    std::time_t local = static_cast<std::time_t>(now + static_cast<std::int64_t>(settings.timezone_offset_minutes) * 60);
    std::tm parts{};
    gmtime_r(&local, &parts);
    return lunar::julian_day(parts.tm_mday, parts.tm_mon + 1, parts.tm_year + 1900);
}

void ReaderApp::Impl::open_calendar() {
    calendar_events_loaded = false;
    calendar_selected = calendar_today();
    if (calendar_selected) {
        const auto date = lunar::from_julian_day(calendar_selected);
        calendar_month = date.month;
        calendar_year = date.year;
    }
    draw_calendar();
}

void ReaderApp::Impl::load_calendar_events() {
    if (calendar_events_loaded) return;
    calendar_events_loaded = true;
    calendar_events.clear();
    if (!card_available) return;
    std::string bytes;
    if (store.load_calendar(bytes) == StoreStatus::Ok) calendar_events = lunar::parse_events(bytes);
}

// ---------------------------------------------------------------------------
// Man luoi thang.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_calendar() {
    view = View::Calendar;
    hits.clear();
    canvas.clear();
    english_header(tr("菜单"), tr("日历"));
    const long today = calendar_today();
    if (!calendar_selected) {
        title_lines(tr("时钟未设置，暂无数据"), 28, 200, 628, kRowSize, false, 2, 3);
        return;
    }
    load_calendar_events();

    // Hang thang: ‹  Thang 12/2026  ›
    button(CalendarPrevMonth, "‹", 28, 118, 80, 66, false, 44);
    button(CalendarNextMonth, "›", 576, 118, 80, 66, false, 44);
    center(trf("{year} 年 {month} 月", {{"year", std::to_string(calendar_year)}, {"month", std::to_string(calendar_month)}}),
           108, top_for_middle(ui, kHeaderSize, 150, true), 468, kHeaderSize, 1, true);

    static const char* const heads[] = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};
    for (int c = 0; c < 7; ++c) center(tr(heads[c]), kGridLeft + c * kCellWidth, 192, kCellWidth, kRowSize, 3);

    const long first = lunar::julian_day(1, calendar_month, calendar_year);
    const int lead = weekday_monday_first(first);
    const int count = days_in_month(calendar_month, calendar_year);
    const int rows = (lead + count + 6) / 7;
    canvas.line(kGridLeft, kGridTop - 2, kGridLeft + 7 * kCellWidth, kGridTop - 2, 1, 2);
    for (int day = 1; day <= count; ++day) {
        const int index = lead + day - 1;
        const int x = kGridLeft + (index % 7) * kCellWidth, y = kGridTop + (index / 7) * kRowHeight;
        const long jd = first + day - 1;
        const auto lunar_date = lunar::to_lunar(day, calendar_month, calendar_year);
        const bool is_today = jd == today, selected = jd == calendar_selected;
        if (is_today) canvas.fill_rect(x + 3, y + 3, kCellWidth - 6, kRowHeight - 6, 1);
        else if (selected) outline(x + 3, y + 3, kCellWidth - 6, kRowHeight - 6);
        const std::uint8_t ink = is_today ? 15 : 1, soft = is_today ? 15 : 3;
        const std::string number = std::to_string(day);
        center(number, x, y + 2, kCellWidth, kRowSize, ink, true);
        if (!lunar::events_on(jd, calendar_events).empty()) {
            const int w = text_width(number, kRowSize) + 8;
            canvas.fill_rect(x + (kCellWidth - w) / 2, y + 50, w, 3, ink);
        }
        std::string lunar_label = std::to_string(lunar_date.day);
        if (lunar_date.day == 1) lunar_label += "/" + std::to_string(lunar_date.month) + (lunar_date.leap ? "n" : "");
        center(lunar_label, x, y + 48, kCellWidth, kRowSize, soft);
        // Cham tron goc tren phai: ngay hoang dao.
        if (lunar::spirit_good(lunar::day_spirit(jd, lunar_date.month))) filled_circle(x + kCellWidth - 15, y + 15, 5.5, ink);
        hits.push_back({x, y, kCellWidth, kRowHeight, CalendarDayBase + index});
    }
    const int grid_bottom = kGridTop + rows * kRowHeight;
    canvas.line(kGridLeft, grid_bottom + 2, kGridLeft + 7 * kCellWidth, grid_bottom + 2, 12, 2);

    // Tom tat ngay dang chon.
    const long jd = calendar_selected;
    const auto solar = lunar::from_julian_day(jd);
    const auto lunar_date = lunar::to_lunar(solar.day, solar.month, solar.year);
    const int spirit = lunar::day_spirit(jd, lunar_date.month);
    int y = grid_bottom + 14;
    const std::string first_line = std::string(tr(weekday_key(jd))) + " " + std::to_string(solar.day) + "/" +
        std::to_string(solar.month) + " · " +
        trf("农历 {day}/{month}", {{"day", std::to_string(lunar_date.day)},
                                    {"month", std::to_string(lunar_date.month) + (lunar_date.leap ? std::string(tr("闰")) : "")}});
    y += title_lines(first_line, 28, y, 628, kRowSize, true, 1, 1);
    std::string second = trf(lunar::spirit_good(spirit) ? "黄道日（{spirit}）" : "黑道日（{spirit}）",
                             {{"spirit", lunar::kSpirits[static_cast<std::size_t>(spirit)]}});
    second += " · " + trf("{officer}日", {{"officer", lunar::kOfficers[static_cast<std::size_t>(lunar::officer(jd))]}});
    y += title_lines(second, 28, y, 628, kRowSize, false, 2, 3);
    const auto events = lunar::events_on(jd, calendar_events);
    if (!events.empty()) y += title_lines(join(events, " · "), 28, y, 628, kRowSize, false, 2, 1);
    value_row(CalendarDetail, tr("查看当日详情"), "", "", std::max(y + 8, 1080), 92);
}

// ---------------------------------------------------------------------------
// Man chi tiet mot ngay.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_calendar_day() {
    view = View::CalendarDay;
    hits.clear();
    canvas.clear();
    const long jd = calendar_selected;
    const auto solar = lunar::from_julian_day(jd);
    english_header(tr("日历"), std::to_string(solar.day) + "/" + std::to_string(solar.month) + "/" + std::to_string(solar.year));
    load_calendar_events();

    button(CalendarDayPrev, "‹", 28, 118, 80, 66, false, 44);
    button(CalendarDayNext, "›", 576, 118, 80, 66, false, 44);
    center(tr(weekday_key(jd)), 108, top_for_middle(ui, kHeaderSize, 150, true), 468, kHeaderSize, 1, true);

    const auto lunar_date = lunar::to_lunar(solar.day, solar.month, solar.year);
    const int spirit = lunar::day_spirit(jd, lunar_date.month);
    const bool good = lunar::spirit_good(spirit);
    int y = 204;
    y += title_lines(trf("农历 {day}/{month}", {{"day", std::to_string(lunar_date.day)},
                                                {"month", std::to_string(lunar_date.month) + (lunar_date.leap ? std::string(tr("闰")) : "")}}) +
                         " · " + lunar::year_name(lunar_date.year),
                     28, y, 628, kRowSize, true, 1, 1);
    y += title_lines(trf("{day}日 · {month}月", {{"day", lunar::day_name(jd)}, {"month", lunar::month_name(lunar_date.month, lunar_date.year)}}),
                     28, y, 628, kRowSize, false, 2, 3);
    const std::string term = lunar::kTerms[static_cast<std::size_t>(lunar::term_index(jd))];
    y += title_lines(lunar::term_starts(jd) ? trf("今日交节：{term}", {{"term", term}}) : trf("节气：{term}", {{"term", term}}),
                     28, y, 628, kRowSize, false, 1, 3);
    y += 8;
    canvas.line(28, y, 656, y, 12, 2);
    y += 10;
    std::string day_kind = trf(good ? "黄道日（{spirit}）" : "黑道日（{spirit}）", {{"spirit", lunar::kSpirits[static_cast<std::size_t>(spirit)]}});
    const int officer_index = lunar::officer(jd);
    day_kind += " · " + trf("{officer}日", {{"officer", lunar::kOfficers[static_cast<std::size_t>(officer_index)]}});
    y += title_lines(day_kind, 28, y, 628, kRowSize, true, 2, 1);
    if (const char* taboo = lunar::taboo(lunar_date.day))
        y += title_lines(trf("{taboo}日：避免大事", {{"taboo", taboo}}), 28, y, 628, kRowSize, false, 2, 1);

    // Gio hoang dao: 3 cot x 2 hang.
    text(tr("黄道吉时"), 28, y + 4, kRowSize, 628, 3);
    y += 4 + kRowLine;
    const auto hours = lunar::good_hours(jd);
    for (std::size_t i = 0; i < hours.size(); ++i) {
        const int column = static_cast<int>(i % 3), row = static_cast<int>(i / 3);
        text(lunar::hour_label(hours[i]), 28 + column * 212, y + row * kRowLine, kRowSize, 204, 1);
    }
    y += 2 * kRowLine + 8;
    canvas.line(28, y, 656, y, 12, 2);
    y += 10;

    const auto& advice = lunar::kOfficerAdvice[static_cast<std::size_t>(officer_index)];
    y += title_lines(trf("宜：{items}", {{"items", advice.good}}), 28, y, 628, kRowSize, false, 2, 1);
    y += title_lines(trf("忌：{items}", {{"items", advice.avoid}}), 28, y, 628, kRowSize, false, 2, 1);
    if (!good) y += title_lines(tr("黑道日：大事宜另择日"), 28, y, 628, kRowSize, false, 2, 1);

    const auto events = lunar::events_on(jd, calendar_events);
    if (!events.empty()) {
        y += 8;
        canvas.line(28, y, 656, y, 12, 2);
        y += 10;
        for (const auto& name : events) {
            if (y + kRowLine > 1150) break;
            y += title_lines(name, 28, y, 628, kRowSize, true, 1, 1);
        }
    }
    const int note_height = title_lines(tr("宜忌依通书，仅供参考。"), 28, 0, 628, kRowSize, false, 2, 3, false);
    if (y + 12 + note_height <= 1210) title_lines(tr("宜忌依通书，仅供参考。"), 28, 1210 - note_height, 628, kRowSize, false, 2, 3);
}

void ReaderApp::Impl::calendar_control(int id) {
    if (id == CalendarPrevMonth || id == CalendarNextMonth) {
        calendar_month += id == CalendarNextMonth ? 1 : -1;
        if (calendar_month < 1) { calendar_month = 12; --calendar_year; }
        if (calendar_month > 12) { calendar_month = 1; ++calendar_year; }
        calendar_year = std::clamp(calendar_year, 1901, 2199);
        // Chon hom nay neu nam trong thang, khong thi ngay 1.
        const long today = calendar_today();
        const auto t = lunar::from_julian_day(today);
        calendar_selected = t.month == calendar_month && t.year == calendar_year ? today
                                                                                   : lunar::julian_day(1, calendar_month, calendar_year);
        draw_calendar();
    } else if (id >= CalendarDayBase && id < CalendarDayBase + 42) {
        const long first = lunar::julian_day(1, calendar_month, calendar_year);
        const long jd = first + (id - CalendarDayBase) - weekday_monday_first(first);
        if (jd == calendar_selected) { draw_calendar_day(); }  // cham lan hai: mo chi tiet
        else { calendar_selected = jd; draw_calendar(); }
    } else if (id == CalendarDetail) {
        draw_calendar_day();
    } else if (id == CalendarDayPrev || id == CalendarDayNext) {
        calendar_selected += id == CalendarDayNext ? 1 : -1;
        const auto date = lunar::from_julian_day(calendar_selected);
        calendar_month = date.month;
        calendar_year = date.year;
        draw_calendar_day();
    } else return;
    overlay();
}

}  // namespace pico_page
