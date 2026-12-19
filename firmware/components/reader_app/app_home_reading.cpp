// Khoi thong ke doc tren trang chu va man chon noi dung vung 2, vung 3 (KevinP 1.7.6).
//
// Du lieu lay tu kho thong ke doc san co cua Pico Page qua mot viec nen
// (StatisticsWork::Kind::HomeSummary): so ms doc tung ngay trong 60 ngay gan nhat va
// cuon dang doc. Doc lai khi sang ngay moi, khi vua luu them thoi gian doc, hoac sau
// 5 phut; khong bao gio chan man hinh.

#include "app_impl.h"
#include "market_schedule.h"
#include "pico_page/clock_time.h"

#include <algorithm>
#include <ctime>

namespace pico_page {

namespace {
constexpr int kHomeReadingDays = 60;
constexpr std::uint64_t kHomeReadingStaleMs = 5 * 60 * 1000;
}  // namespace

// ---------------------------------------------------------------------------
// Vung nao dang hien thong ke.
// ---------------------------------------------------------------------------
bool ReaderApp::Impl::home_zone3_reading(std::int64_t local_seconds) const {
    if (settings.home_zone3 == "reading") return true;
    if (settings.home_zone3 != "auto") return false;
    // Tu doi: ngay giao dich 9:00-15:00 hien gia, ngoai gio hien thong ke doc.
    if (!local_seconds || !market_schedule::trading_day(local_seconds)) return true;
    const int minute = static_cast<int>((local_seconds % market_schedule::kSecondsPerDay) / 60);
    return minute < 9 * 60 || minute >= 15 * 60;
}

int ReaderApp::Impl::home_statistics_today() const {
    const auto now = statistics_now();
    if (!now.unix_seconds || *now.unix_seconds < 0) return -1;
    const auto day = clock_time::local_day(*now.unix_seconds, now.utc_offset_minutes);
    return day && *day >= kHomeReadingDays && *day < statistics_day_limit ? static_cast<int>(*day) : -1;
}

void ReaderApp::Impl::mark_home_reading_due() {
    const int today = home_statistics_today();
    if (today < 0 || !card_available) return;
    const auto now_ms = statistics_milliseconds();
    if (home_reading.today != today || home_reading.commits != statistics_commits || !home_reading.loaded ||
        now_ms - home_reading.at_ms > kHomeReadingStaleMs)
        home_reading_due = true;
}

std::shared_ptr<StatisticsWork> ReaderApp::Impl::home_reading_work() {
    home_reading_due = false;
    const int today = home_statistics_today();
    if (today < 0) return {};
    auto work = std::make_shared<StatisticsWork>();
    work->kind = StatisticsWork::Kind::HomeSummary;
    work->query.from_day = today - (kHomeReadingDays - 1);
    work->query.to_day = today;
    if (has_book())
        work->source = StatisticsBookSource{book_path, document.metadata().book_id, document.metadata().title, -1,
                                            revision_for(book_path, document.metadata())};
    work->mount = statistics_mount;
    work->request = statistics_commits;
    return work;
}

void ReaderApp::Impl::complete_home_reading(StatisticsWork& work) {
    if (work.status != StoreStatus::Ok) return;
    home_reading.loaded = true;
    home_reading.today = work.query.to_day;
    home_reading.commits = static_cast<unsigned>(work.request);
    home_reading.at_ms = statistics_milliseconds();
    home_reading.day_ms = work.report.day_ms;
    home_reading.day_ms.resize(kHomeReadingDays, 0);
    home_reading.book = work.home_book;
    home_reading.book_title = work.source ? work.source->title : std::string();
    if (home_reading.book_title.empty() && work.source) home_reading.book_title = basename(work.source->path);
    home_reading_redraw = view == View::Home;
}

// ---------------------------------------------------------------------------
// Khoi thong ke (vua vung 2 cao ~355 va vung 3 cao ~371).
// ---------------------------------------------------------------------------
std::string ReaderApp::Impl::reading_duration(std::uint64_t ms) const {
    const auto minutes = static_cast<unsigned>((ms + 30000) / 60000);
    if (minutes < 60) return trf("{minutes} 分钟", {{"minutes", std::to_string(minutes)}});
    if (minutes % 60 == 0) return trf("{hours} 小时", {{"hours", std::to_string(minutes / 60)}});
    return trf("{hours} 小时 {minutes} 分钟", {{"hours", std::to_string(minutes / 60)}, {"minutes", std::to_string(minutes % 60)}});
}

void ReaderApp::Impl::draw_home_reading(int zone_top, int zone_bottom) {
    hits.push_back({0, zone_top, 684, zone_bottom - zone_top, HomeReading});
    mark_home_reading_due();
    constexpr int left = 28, width = 628;
    if (!statistics_options.enabled) {
        text(tr("阅读统计已暂停"), left, top_for_middle(ui, kRowSize, (zone_top + zone_bottom) / 2), kRowSize, width, 3);
        return;
    }
    if (!home_reading.loaded) {
        text(tr("正在读取阅读统计…"), left, top_for_middle(ui, kRowSize, (zone_top + zone_bottom) / 2), kRowSize, width, 3);
        return;
    }
    const auto& days = home_reading.day_ms;
    const int last = kHomeReadingDays - 1;  // vi tri cua hom nay
    // Tuan T2 -> CN chua hom nay.
    const long jd_today = static_cast<long>(home_reading.today) + 2440588;  // ngay unix -> julian
    const int weekday = static_cast<int>(jd_today % 7);                       // 0 = thu Hai
    std::uint64_t top_ms = 30 * 60 * 1000;
    for (int i = 0; i < 7; ++i) {
        const int at = last - weekday + i;
        if (at <= last) top_ms = std::max<std::uint64_t>(top_ms, days[static_cast<std::size_t>(at)]);
    }
    // Muc tieu moi ngay (KevinP 1.7.6). Co muc tieu thi chuoi ngay tinh theo ngay dat
    // muc tieu; tat muc tieu thi ngay nao doc tu 1 phut tro len.
    const std::uint64_t goal_ms = static_cast<std::uint64_t>(statistics_options.goal_minutes) * 60000;
    const std::uint64_t kStreakMs = goal_ms ? goal_ms : 60 * 1000;
    top_ms = std::max(top_ms, goal_ms);
    int start = days[static_cast<std::size_t>(last)] >= kStreakMs ? last : last - 1, streak = 0;
    for (int i = start; i >= 0 && days[static_cast<std::size_t>(i)] >= kStreakMs; --i) ++streak;

    // Xep doc: hang 1 hom nay/muc tieu + chuoi ngay, hang 2 bieu do 7 cot T2 -> CN.
    int y = zone_top + 4;
    const auto today_ms = days[static_cast<std::size_t>(last)];
    // Trang chu chi hien so phut hom nay; muc tieu chinh trong app Thong ke (tac gia 19/12),
    // o day chi con vach muc tieu tren bieu do.
    text(trf("今天 {time}", {{"time", reading_duration(today_ms)}}), left, y, kRowSize, 400, 1, true);
    if (streak > 0) {
        const std::string label = trf("连续 {days} 天", {{"days", streak >= kHomeReadingDays - 1 ? std::to_string(kHomeReadingDays - 1) + "+" : std::to_string(streak)}});
        text(label, 656 - text_width(label, kRowSize), y, kRowSize, 300, 3);
    }
    y += kRowLine + 4;
    // Gon (tac gia 19/12: trang chu chat): bo dong "Tuan nay" va dong cuon dang doc,
    // bieu do cao het phan con lai cua vung (tru hang nhan T2..CN).
    constexpr int chart_left = left, chart_right = 656;
    const int bars = std::max(60, zone_bottom - y - kRowLine - 8);
    const int column = (chart_right - chart_left) / 7;
    const int chart_top = y, chart_bottom = y + bars;
    canvas.line(chart_left, chart_bottom, chart_right, chart_bottom, 1, 2);
    // Nhan ngan: "T2".."CN" (tieng Anh Mo..Su).
    static const char* const heads[] = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};
    for (int i = 0; i < 7; ++i) {
        const int x = chart_left + i * column;
        const int at = last - weekday + i;
        if (at <= last) {
            const auto ms = days[static_cast<std::size_t>(at)];
            const int h = static_cast<int>(static_cast<double>(ms) / static_cast<double>(top_ms) * (chart_bottom - chart_top));
            // Dat muc tieu: den; chua dat: xam nhat; hom nay chua dat: xam dam.
            const std::uint8_t ink = !goal_ms || ms >= goal_ms ? 1 : at == last ? 5 : 10;
            // Cot manh 22 px giua o (tac gia: cot to ngang nhin xau).
            if (h > 0) canvas.fill_rect(x + (column - 22) / 2, chart_bottom - h, 22, h, ink);
        }
        center(tr(heads[i]), x, chart_bottom + 2, column, kRowSize, i == weekday ? 1 : 3, i == weekday);
    }
    if (goal_ms) {  // vach muc tieu net dut
        const int goal_y = chart_bottom - static_cast<int>(static_cast<double>(goal_ms) / static_cast<double>(top_ms) * (chart_bottom - chart_top));
        for (int x = chart_left; x < chart_right; x += 14) canvas.line(x, goal_y, std::min(chart_right, x + 7), goal_y, 1, 2);
    }
}

// ---------------------------------------------------------------------------
// Man "Trang chu" trong Cai dat: chon noi dung vung 2 va vung 3.
// ---------------------------------------------------------------------------
std::string ReaderApp::Impl::home_zones_summary() const {
    const char* zone2 = settings.home_zone2 == "reading" ? tr("阅读统计") : tr("英语短句");
    const char* zone3 = settings.home_zone3 == "reading" ? tr("阅读统计")
        : settings.home_zone3 == "auto" ? tr("按时间切换") : tr("股票");
    return std::string(zone2) + " · " + zone3;
}

void ReaderApp::Impl::draw_home_settings() {
    view = View::HomeSettings;
    hits.clear();
    canvas.clear();
    english_header(tr("设置"), tr("主页"));
    int y = 128;
    const auto choice = [&](int id, const char* label, bool on, int x, int top, int w) {
        button(id, label, x, top, w, 84, on, kRowSize);
    };
    text(tr("中间区域"), 28, y, kHeaderSize, 628, 1, true);
    y += 64;
    choice(HomeZone2English, tr("英语短句"), settings.home_zone2 != "reading", 24, y, 306);
    choice(HomeZone2Reading, tr("阅读统计"), settings.home_zone2 == "reading", 354, y, 306);
    y += 84 + 40;
    canvas.line(28, y - 20, 656, y - 20, 12, 2);
    text(tr("底部区域"), 28, y, kHeaderSize, 628, 1, true);
    y += 64;
    choice(HomeZone3Market, tr("股票"), settings.home_zone3 == "market", 24, y, 306);
    choice(HomeZone3Reading, tr("阅读统计"), settings.home_zone3 == "reading", 354, y, 306);
    y += 84 + 12;
    choice(HomeZone3Auto, tr("按时间切换"), settings.home_zone3 == "auto", 24, y, 636);
    y += 84 + 16;
    title_lines(tr("按时间切换：交易日 9:00–15:00 显示股票，其余时间显示阅读统计。"), 28, y, 628, kRowSize, false, 3, 3);
}

bool ReaderApp::Impl::save_home_zones(const std::string& zone2, const std::string& zone3) {
    if (!begin_settings_edit(true)) return false;
    auto values = edit_snapshot.global_settings;
    values.home_zone2 = zone2;
    values.home_zone3 = zone3;
    std::string detail;
    if (store.apply_settings(edit_snapshot, values, false, detail) != StoreStatus::Ok) {
        error(trf("设置未保存。{reason}。", {{"reason", reason(detail)}}));
        return false;
    }
    settings.home_zone2 = zone2;
    settings.home_zone3 = zone3;
    return true;
}

void ReaderApp::Impl::home_settings_control(int id) {
    std::string zone2 = settings.home_zone2, zone3 = settings.home_zone3;
    if (id == HomeZone2English) zone2 = "english";
    else if (id == HomeZone2Reading) zone2 = "reading";
    else if (id == HomeZone3Market) zone3 = "market";
    else if (id == HomeZone3Reading) zone3 = "reading";
    else if (id == HomeZone3Auto) zone3 = "auto";
    else return;
    if ((zone2 != settings.home_zone2 || zone3 != settings.home_zone3) && !save_home_zones(zone2, zone3)) return;
    draw_home_settings();
    overlay();
}

}  // namespace pico_page
