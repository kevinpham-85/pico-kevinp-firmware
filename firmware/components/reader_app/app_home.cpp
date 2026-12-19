#include "app_impl.h"

#include "clock_panel.h"
#include "reading_footer.h"
#include "pico_page/clock_time.h"
#include "slang_phrases.h"
#include "english_data.h"
#include "market_data.h"
#include "market_format.h"
#include "market_schedule.h"
#include "lunar_almanac.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <ctime>

namespace pico_page {
namespace {

// ---------------------------------------------------------------------------
// Âm lịch Việt Nam (múi giờ +7). Thuật toán thiên văn của Hồ Ngọc Đức: tìm ngày
// sóc (trăng mới) và kinh độ mặt trời, không cần mạng và không cần bảng tra.
// ---------------------------------------------------------------------------
constexpr double kPi = 3.14159265358979323846;
// Vung chi chua so gio, de ve lai rieng moi phut ma khong dung toi phan con lai.
constexpr int kClockTop = 110, kClockHeight = 136, kClockMiddle = 175, kClockSize = 156;
// Ba duong ke ngan vung, chot 17/12/2026 sau khi do chieu cao chu that voi
// phong PicoPageFallback: o co 36 px mot dong cao 55 px, co 40 px cao 61 px.
constexpr int kStatusRule = 84, kZoneOneRule = 490, kMarketRule = 845;

// Am lich chuyen sang lunar_almanac.h tu 1.7.3 de dung chung voi man Lich.
using lunar::LunarDate;
using lunar::to_lunar;
std::string can_chi(int lunar_year) { return lunar::year_name(lunar_year); }

// Tieng long My: tu 1.7.0 chon cau bang app Tieng Anh (english_rotation.h).
// Dat 7h-22h, moi gio mot cau, chi bat nhom tieng long thi ra dung chuoi cau cu.

}  // namespace

const char* ReaderApp::Impl::home_weekday(int tm_wday) const {
    switch (tm_wday) {
    case 0: return tr("星期日");
    case 1: return tr("星期一");
    case 2: return tr("星期二");
    case 3: return tr("星期三");
    case 4: return tr("星期四");
    case 5: return tr("星期五");
    default: return tr("星期六");
    }
}

void ReaderApp::Impl::home_center(const std::string& value, int middle, int size,
                                  std::uint8_t gray, bool bold) {
    const int width = text_width(value, size);
    text(value, (684 - width) / 2, top_for_middle(ui, size, middle, bold), size, 684, gray, bold);
}

void ReaderApp::Impl::draw_wifi_icon(int center_x, int bottom_y, std::uint8_t ink) {
    constexpr double radii[] = {8.0, 14.8, 21.6};
    constexpr double thickness = 1.1, half_angle = 46.0, dot = 2.9, feather = 0.85;
    for (int row = -24; row <= 4; ++row) {
        for (int col = -19; col <= 19; ++col) {
            const double dx = col, dy = -row;
            const double r = std::sqrt(dx * dx + dy * dy);
            double coverage = 0.0;
            if (r <= dot + 0.6) coverage = std::min(1.0, (dot + 0.6 - r) / feather);
            if (dy >= -0.2) {
                const double angle = r > 0.01 ? std::atan2(dy, dx) * 180.0 / kPi : 90.0;
                const double edge = std::clamp((half_angle + 2.0 - std::fabs(angle - 90.0)) / 2.0, 0.0, 1.0);
                if (edge > 0.0)
                    for (double ring : radii) {
                        const double distance = std::fabs(r - ring);
                        if (distance <= thickness + 0.75)
                            coverage = std::max(coverage,
                                edge * std::min(1.0, (thickness + 0.75 - distance) / feather));
                    }
            }
            if (coverage <= 0.02) continue;
            const double level = 15.0 - coverage * (15.0 - static_cast<double>(ink));
            canvas.pixel(center_x + col, bottom_y + row, static_cast<std::uint8_t>(level + 0.5));
        }
    }
}

void ReaderApp::Impl::draw_home() {
    view = View::Home;
    hits.clear();
    canvas.clear();

    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const int offset = settings.timezone_offset_minutes;
    const auto local = clock_time::local_seconds(now, offset);
    const bool clock_known = clock_time::valid(now) && local.has_value();
    std::tm date{};
    if (clock_known) {
        const auto local_time = static_cast<std::time_t>(*local);
        if (!gmtime_r(&local_time, &date)) return;
    }

    // --- thanh trạng thái ---------------------------------------------------
    // Chu 36 px theo san cua quy tac 22: muc chu nam trong 32..69, duong ke 84.
    constexpr int status_middle = 46;
    const int status_top = top_for_middle(ui, kMinFontSize, status_middle);
    draw_wifi_icon(48, status_middle + 12, home_network_ok ? 1 : 8);
    draw_home_battery(124, status_middle);
    const std::string battery = battery_percent ? std::to_string(*battery_percent) + "%" : "--%";
    text(battery, 166, status_top, kMinFontSize, 200, 1);
    // Dong bo: icon tron mui ten roi den gio, can phai tai x = 656.
    // Gio cap nhat gia gan nhat (quy tac 21): HH:MM neu la hom nay, dd/mm neu cu hon.
    market_load();
    home_sync_label = market_snapshot.fetched ? market_time_label() : std::string();
    const bool synced = !home_sync_label.empty();
    const std::string sync = synced ? home_sync_label : std::string("--:--");
    const int sync_width = text_width(sync, kMinFontSize);
    text(sync, 656 - sync_width, status_top, kMinFontSize, 300, synced ? 1 : 3);
    draw_sync_icon(656 - sync_width - 14 - 14, status_middle, synced ? 1 : 8);
    canvas.line(28, kStatusRule, 656, kStatusRule, 1, 2);

    // --- vùng 1: đồng hồ, ngày, âm lịch, thời tiết --------------------------
    home_center(clock_known ? reading_footer::clock(now, offset) : std::string("--:--"),
                kClockMiddle, kClockSize, 1, false);
    home_shown_minute = clock_known ? static_cast<int>((*local % clock_time::unix_seconds_per_day) / 60) : -1;
    home_shown_day = clock_known ? static_cast<int>(*local / clock_time::unix_seconds_per_day) : -1;
    home_shown_slang = clock_known ? english_slot(*local) : -1;

    if (clock_known) {
        const std::string date_line = std::string(home_weekday(date.tm_wday)) + "  •  " +
            trf("{month} 月 {day} 日", {{"day", std::to_string(date.tm_mday)},
                                        {"month", std::to_string(date.tm_mon + 1)}});
        home_center(date_line, 292, 40, 1, true);

        const LunarDate lunar = to_lunar(date.tm_mday, date.tm_mon + 1, date.tm_year + 1900);
        const std::string lunar_line = trf("农历 {day}/{month}{leap} · {cycle}",
            {{"day", std::to_string(lunar.day)},
             {"month", std::to_string(lunar.month)},
             {"leap", lunar.leap ? std::string(tr("闰")) : std::string()},
             {"cycle", can_chi(lunar.year)}});
        home_center(lunar_line, 362, kMinFontSize, 3, false);
    } else {
        home_center(tr("请先校准时间"), 292, 40, 3, true);
    }

    home_weather = weather_line();
    home_center(home_weather.empty() ? std::string(tr("暂无天气")) : home_weather, 426, kMinFontSize, 3, false);
    canvas.line(28, kZoneOneRule, 656, kZoneOneRule, 1, 2);

    // Cham dong thu ngay, am lich, thoi tiet (duoi dong ho): mo Lich (1.7.3).
    hits.push_back({0, 252, 684, kZoneOneRule - 254, HomeCalendar});

    // --- vùng 2: câu tiếng Anh hoặc thống kê đọc (chọn trong Cài đặt, 1.7.6) -
    if (settings.home_zone2 == "reading") draw_home_reading(kZoneOneRule + 8, kMarketRule - 6);
    else draw_home_slang(clock_known, clock_known ? *local : 0);
    canvas.line(28, kMarketRule, 656, kMarketRule, 1, 2);

    // --- vùng 3: thị trường, thống kê đọc, hoặc tự đổi theo giờ ---------------
    const bool zone3_reading = home_zone3_reading(clock_known ? *local : 0);
    home_shown_zone3 = zone3_reading ? 1 : 0;
    if (zone3_reading) draw_home_reading(kMarketRule + 8, 1210);
    else draw_home_market();
}

void ReaderApp::Impl::draw_home_slang(bool clock_known, std::int64_t local_seconds) {
    // Vung 2 nam giua hai duong ke y=573 va y=901.
    constexpr int left = 28, width = 628, zone_top = kZoneOneRule + 10, zone_bottom = kMarketRule - 8;
    constexpr int zone_height = zone_bottom - zone_top;
    constexpr int meaning_size = 40, example_size = kMinFontSize;
    // Tu 1.7.0 cau lay tu app Tieng Anh (nhieu nhom, nhip va khung gio chinh duoc).
    const auto picked = english_current(clock_known, local_seconds);
    const auto& group = english::category(picked.category);
    const SlangEntry& entry = group.entries[picked.index < group.count ? picked.index : 0];
    // Cham vung 2: mo thang app Tieng Anh (tac gia chot 18/12).
    hits.push_back({0, kZoneOneRule + 2, 684, kMarketRule - kZoneOneRule - 4, HomeEnglish});
    const int meaning_height = wrapped(entry.meaning, left, 0, width, meaning_size, false);
    const int example_height = wrapped(entry.example, left, 0, width, example_size, false);

    // Cum tu lay co lon nhat ma vua mot dong va ca khoi van lot vung. Nghia va
    // vi du khong bao gio ha xuong duoi san 36 px, nen chi co cum tu va hai
    // khoang cach duoc phep co lai.
    int gap_meaning = 14, gap_example = 22;
    // Cum tu 40 px in dam, hon san mot bac: du de tach khoi nghia va vi du o 36
    // px ma van gon. Cau dai nhat trong 640 cau rong 0 px qua 628, da kiem bang
    // chuong trinh do rieng ngay 17/12. Chi ha xuong san khi that su khong vua.
    int phrase_size = 40, phrase_height = wrapped(entry.phrase, left, 0, width, phrase_size, false);
    if (phrase_height + gap_meaning + meaning_height + gap_example + example_height > zone_height) {
        phrase_size = kMinFontSize;
        phrase_height = wrapped(entry.phrase, left, 0, width, phrase_size, false);
    }
    int block = phrase_height + gap_meaning + meaning_height + gap_example + example_height;
    if (block > zone_height) {
        gap_meaning = 8;
        gap_example = 12;
        block = phrase_height + gap_meaning + meaning_height + gap_example + example_height;
    }
    int y = zone_top + std::max(0, (zone_height - block) / 2);

    // wrapped() khong co tham so dam, nen cum tu phai di qua text(). An toan vi
    // ca 640 cau deu vua mot dong o co 40 (da do).
    text(entry.phrase, left, y, phrase_size, width, 1, true);
    y += phrase_height + gap_meaning;
    wrapped(entry.meaning, left, y, width, meaning_size, true, 1);
    y += meaning_height + gap_example;
    wrapped(entry.example, left, y, width, example_size, true, 3);
}

// ---------------------------------------------------------------------------
// Cuc pin rieng cho man hinh chinh: 62 x 28, to hon cuc pin 46 x 22 dung o man
// doc sach, de dung canh chu 36 px. Ham cu giu nguyen cho cac man khac.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_home_battery(int center_x, int center_y) {
    constexpr int width = 58, height = 28, terminal_width = 4, border = 3;
    const int x = center_x - (width + terminal_width) / 2, y = center_y - height / 2;
    outline(x, y, width, height, border, 3);
    canvas.fill_rect(x + width, center_y - 6, terminal_width, 12, 3);
    if (battery_charging) {
        // Tia set 9 x 13 cua ham cu, phong doi de can voi cuc pin to hon.
        static constexpr std::uint16_t bolt[] = {12, 28, 56, 112, 224, 510, 255, 14, 28, 56, 112, 224, 192};
        for (int row = 0; row < 13; ++row)
            for (int col = 0; col < 9; ++col)
                if (bolt[row] & (1U << (8 - col)))
                    canvas.fill_rect(x + (width - 18) / 2 + col * 2, y + 1 + row * 2, 2, 2, 3);
    }
}

// ---------------------------------------------------------------------------
// Icon dong bo: vong tron ho o phia tren ben phai, kem mot mui ten tam giac.
// Ve bang 16 muc xam nhu icon Wi-Fi de vien muot tren man e-ink.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_sync_icon(int center_x, int center_y, std::uint8_t ink) {
    constexpr double radius = 10.0, thickness = 1.6, feather = 0.85;
    for (int row = -13; row <= 13; ++row) {
        for (int col = -13; col <= 13; ++col) {
            const double dx = col, dy = -row;
            const double r = std::sqrt(dx * dx + dy * dy);
            // Cat mot doan cung o goc tren ben phai de chua mui ten.
            const double angle = r > 0.01 ? std::atan2(dy, dx) * 180.0 / kPi : 0.0;
            if (angle > 20.0 && angle < 85.0) continue;
            const double distance = std::fabs(r - radius);
            if (distance > thickness + 0.75) continue;
            const double coverage = std::min(1.0, (thickness + 0.75 - distance) / feather);
            if (coverage <= 0.02) continue;
            const double level = 15.0 - coverage * (15.0 - static_cast<double>(ink));
            canvas.pixel(center_x + col, center_y + row, static_cast<std::uint8_t>(level + 0.5));
        }
    }
    // Mui ten tam giac dat o dau cung tren.
    for (int row = 0; row < 7; ++row)
        canvas.fill_rect(center_x + 4 + row / 2, center_y - 13 + row, 7 - row, 1, ink);
}

// ---------------------------------------------------------------------------
// Vung 3: chi so moi cai mot dong trai het be ngang, ma chung khoan luoi 2 cot.
// Gia viet bang nghin dong, bien dong 1 chu so thap phan (market_format.h); dong
// dai nhat thuc te ("VNM 123,4 +14,9%") rong 309 px, vua cot 314 px.
// ---------------------------------------------------------------------------
std::vector<ReaderApp::Impl::MarketRow> ReaderApp::Impl::market_rows() const {
    std::vector<MarketRow> rows;
    // Chi so: ten day du, moi chi so mot dong rieng trai het be ngang (17/12).
    // Ma chua tung lay duoc thi gia va bien dong de trong -> ve "--" xam.
    const auto add = [&](const std::string& label, const std::string& symbol, bool index) {
        MarketRow row{label, {}, {}, index};
        if (const auto* quote = market_snapshot.find(symbol)) {
            row.price = index ? market_format::index_points(quote->price) : market_format::price_thousands(quote->price);
            row.change = market_format::change_magnitude(quote->change);
            row.direction = market_format::change_direction(quote->change);
        }
        rows.push_back(std::move(row));
    };
    if (settings.market_show_vnindex) add("VN-Index", "VNINDEX", true);
    if (settings.market_show_upcom) add("UPCoM", "UPCOM", true);
    if (settings.market_show_vn30) add("VN30", "VN30", true);
    for (const auto& code : settings.market_symbols)
        if (!code.empty()) add(code, code, false);
    return rows;
}

std::string ReaderApp::Impl::market_price_fit(const std::string& price, int available) {
    // Gia da viet bang nghin dong (market_format.h) nen moi ma that tren san
    // deu vua cot 314 px. Ham nay chi la luoi an toan cho gia tu 1 trieu dong
    // tro len, chua co ma nao nhu vay: bo phan thap phan, roi bo dau cham.
    if (price.empty() || text_width(price, kMinFontSize) <= available) return price;
    std::string step = price;
    const auto comma = step.find(',');
    if (comma != std::string::npos) step = step.substr(0, comma);
    if (text_width(step, kMinFontSize) <= available) return step;
    std::string plain;
    for (const char c : step) if (c != '.') plain += c;
    return plain;
}

namespace {
// Thong so o gia, chot 17/12/2026. Mui ten 20 x 17 px (tac gia muon to hon 12 x 11).
constexpr int kMarketInnerGap = 10, kMarketPillGap = 6, kMarketPad = 6;
constexpr int kMarketArrow = 20, kMarketArrowHeight = 17, kMarketArrowGap = 5;
std::string integer_part(const std::string& price) {
    const auto comma = price.find(',');
    return comma == std::string::npos ? price : price.substr(0, comma);
}
}  // namespace

int ReaderApp::Impl::market_pill_width(const MarketRow& row) {
    const bool known = !row.change.empty();
    const int marker = known && row.direction ? kMarketArrow + kMarketArrowGap : 0;
    return kMarketPad + marker + text_width(known ? row.change : std::string("--"), kMinFontSize) + kMarketPad;
}

int ReaderApp::Impl::market_comma_offset(const std::vector<const MarketRow*>& rows, int cell_width) {
    // Can duoi: dong nao cung phai du cho "ma + khoang + phan nguyen" truoc dau phay.
    // Can tren: dong nao cung phai du cho "phan le + khoang + o %" sau dau phay.
    // Tinh THEO TUNG DONG (khong cong ma rong nhat voi gia dai nhat cua hai dong khac
    // nhau). Chon can duoi de gia sat ma; neu can duoi vuot can tren (hiem: ma san
    // UPCoM bien dong tren 10%) thi lay can tren, dau phay van thang hang.
    int lower = 0, upper = cell_width;
    for (const auto* row : rows) {
        const int label = text_width(row->label, kMinFontSize);
        const int fraction = text_width(row->index ? ",00" : ",0", kMinFontSize);
        const int integer = row->price.empty() ? 0 : text_width(integer_part(row->price), kMinFontSize);
        lower = std::max(lower, label + kMarketInnerGap + integer);
        upper = std::min(upper, cell_width - market_pill_width(*row) - kMarketPillGap - fraction);
    }
    return std::min(lower, upper);
}

void ReaderApp::Impl::draw_market_cell(int x, int top, int cell_width, int comma_offset, const MarketRow& row) {
    // Quy uoc mau, tac gia chot 17/12/2026: TANG -> o bien dong to xam nhat,
    // chu den, tam giac len; GIAM -> o to xam dam, chu trang, tam giac xuong;
    // dung gia hoac chua co so -> khong to, khong mui ten.
    // Gia dung sat sau ma (17/12), can theo DAU PHAY: dau phay cua moi dong trong
    // nhom nam o cung x + comma_offset. O bien dong bam mep phai.
    constexpr int pill_height = 44, radius = 8;
    constexpr std::uint8_t up_fill = 12, down_fill = 4;
    const bool known = !row.change.empty();
    const std::string change = known ? row.change : std::string("--");
    const int direction = known ? row.direction : 0;
    const int middle = top - top_for_middle(ui, kMinFontSize, 0);  // tam net chu so

    const int label_width = text_width(row.label, kMinFontSize);
    const int change_width = text_width(change, kMinFontSize);
    const int marker = direction ? kMarketArrow + kMarketArrowGap : 0;
    const int pill_width = kMarketPad + marker + change_width + kMarketPad;
    const int pill_x = x + cell_width - pill_width;
    text(row.label, x, top, kMinFontSize, label_width + 4, 1, true);

    std::uint8_t ink = known ? 1 : 3;
    if (direction) {
        filled_round_rect(pill_x, middle - pill_height / 2, pill_width, pill_height, radius,
                          direction > 0 ? up_fill : down_fill);
        if (direction < 0) ink = 15;
        const int tri_x = pill_x + kMarketPad, tri_top = middle - kMarketArrowHeight / 2;
        for (int r = 0; r < kMarketArrowHeight; ++r) {
            const int span = 1 + (kMarketArrow - 1) * r / (kMarketArrowHeight - 1);
            const int row_y = direction > 0 ? tri_top + r : tri_top + kMarketArrowHeight - 1 - r;
            canvas.fill_rect(tri_x + (kMarketArrow - span) / 2, row_y, span, 1, ink);
        }
    }
    text(change, pill_x + kMarketPad + marker, top, kMinFontSize, change_width + 4, ink);

    const int comma_x = x + comma_offset;
    if (row.price.empty()) {
        // Chua co so: "--" ket thuc o dung cho cac gia khac ket thuc.
        const int end = comma_x + text_width(row.index ? ",00" : ",0", kMinFontSize);
        text("--", end - text_width("--", kMinFontSize), top, kMinFontSize, 60, 3);
        return;
    }
    // Dau phay dat dung comma_x (da chon vua moi dong trong nhom). Chi khi nhom
    // co dong khong the xep (can duoi vuot can tren) thi dong do moi lech hoac bo
    // so le; cot % khong bao gio bi cat.
    const int nearest = x + label_width + kMarketInnerGap;
    const int limit = pill_x - kMarketPillGap;
    const int price_x = std::max(comma_x - text_width(integer_part(row.price), kMinFontSize), nearest);
    const std::string price = market_price_fit(row.price, limit - price_x);
    text(price, price_x, top, kMinFontSize, text_width(price, kMinFontSize) + 4, 1);
}

void ReaderApp::Impl::draw_home_market() {
    constexpr int zone_top = kMarketRule + 8, zone_bottom = 1216;
    // Khoang cach giua hai cot ma gap doi (12 -> 24, tac gia chot 17/12); giu
    // nguyen be ngang 652 nen moi cot hep lai con 314.
    constexpr int left = 16, column_gap = 24, cell_width = 314;
    constexpr int full_width = cell_width * 2 + column_gap;  // 652, cung be ngang luoi ma
    constexpr int group_gap = 8;                               // khoang cach giua chi so va ma
    const auto rows = market_rows();
    if (rows.empty()) {
        text(tr("暂无数据"), 28, top_for_middle(ui, kMinFontSize, (zone_top + zone_bottom) / 2),
             kMinFontSize, 628, 3);
        return;
    }
    // Cham bat ky dau trong vung 3: tai gia ngay, khong cho lich.
    hits.push_back({0, kMarketRule, 684, zone_bottom - kMarketRule, HomeMarketRefresh});
    std::vector<const MarketRow*> indices, stocks;
    for (const auto& row : rows) (row.index ? indices : stocks).push_back(&row);
    // Chieu cao mot dong lay tu chinh phong, khong dong cung trong ma.
    const int line = wrapped("A", 0, 0, 1 << 20, kMinFontSize, false);
    const int stock_lines = static_cast<int>((stocks.size() + 1) / 2);
    const int gap = !indices.empty() && !stocks.empty() ? group_gap : 0;
    const int block = static_cast<int>(indices.size()) * line + gap + stock_lines * line;
    int y = zone_top + std::max(0, (zone_bottom - zone_top - block) / 2);
    // Toi da 3 chi so + 3 dong ma = 6 dong x 55 + 8 = 338 px, vua vung 363 px.
    // Moi nhom (chi so; ma co phieu ca hai cot) dung chung mot vi tri dau phay.
    const int index_comma = market_comma_offset(indices, full_width);
    const int stock_comma = market_comma_offset(stocks, cell_width);
    for (const auto* row : indices) {
        draw_market_cell(left, y, full_width, index_comma, *row);
        y += line;
    }
    y += gap;
    for (std::size_t index = 0; index < stocks.size(); ++index) {
        const int column = static_cast<int>(index) % 2;
        const int x = left + column * (cell_width + column_gap);
        draw_market_cell(x, y + static_cast<int>(index) / 2 * line, cell_width, stock_comma, *stocks[index]);
    }
}

void ReaderApp::Impl::poll_home_clock() {
    if (view != View::Home || display.busy()) return;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (!clock_time::valid(now)) return;
    const auto local = clock_time::local_seconds(now, settings.timezone_offset_minutes);
    if (!local) return;
    const int day = static_cast<int>(*local / clock_time::unix_seconds_per_day);
    const int minute = static_cast<int>((*local % clock_time::unix_seconds_per_day) / 60);
    if (minute == home_shown_minute && day == home_shown_day) return;
    if (day != home_shown_day || english_slot(*local) != home_shown_slang ||
        (home_zone3_reading(*local) ? 1 : 0) != home_shown_zone3) {
        draw_home();
        overlay();
        return;
    }
    home_shown_minute = minute;
    canvas.fill_rect(0, kClockTop, 684, kClockHeight, 15);
    home_center(reading_footer::clock(now, settings.timezone_offset_minutes),
                kClockMiddle, kClockSize, 1, false);
    Frame frame{{"ui", 0, 0, ++ui_sequence}, {}, FramePurpose::Overlay, RefreshIntent::Content,
                RefreshRegion{0, kClockTop, 684, kClockHeight}};
    frame.preserves_input_targets = true;
    display.present(std::move(frame));
}

void ReaderApp::Impl::home_control(int id) {
    if (id == HomeLibrary) {
        scan_library();
        draw_library();
        overlay();
        return;
    }
    if (id == HomeOpenMenu) {
        draw_menu();
        overlay();
        return;
    }
    if (id == HomeOpen) {
        // K3 doc tiep cuon dang do, dung trang dang doc. Chua co cuon nao thi
        // mo ke sach de chon, van tien hon la khong lam gi.
        if (has_book()) { recover_body(); return; }
        scan_library();
        draw_library();
        overlay();
        return;
    }
    if (id == HomeReading) {
        open_statistics(false);
        return;
    }
    if (id == HomeCalendar) {
        open_calendar();
        overlay();
        return;
    }
    if (id == HomeEnglish) {
        draw_english_settings();
        overlay();
        return;
    }
    if (id == HomeMarketRefresh) {
        // Khong ve lai ngay: man e-ink nhay vo ich. Ket qua ve sau khi tram tra loi.
        market_begin(true);
        return;
    }
    if (id == HomeRefresh) {
        draw_home();
        overlay(true);
    }
}

// ---------------------------------------------------------------------------
// Gia chung khoan qua tram Cloudflare (relay/market.js). Bai hoc Metalio: tram
// lay nen 1 phut, KHONG lay nen ngay. May chi hoi tram, khong goi DNSE (quy tac
// 20); mat mang thi giu so cu kem gio cap nhat (quy tac 21); Wi-Fi bat de tai
// roi nha ngay (quy tac 19); pin duoi 15% khong tai nen.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::market_load() {
    if (market_loaded || !card_available) return;
    market_loaded = true;
    std::string cached;
    if (store.load_cache(market_data::cache_name, market_data::cache_limit, cached) == StoreStatus::Ok) {
        market_data::Snapshot saved;
        if (market_data::parse(cached, saved)) market_snapshot = std::move(saved);
    }
}

std::string ReaderApp::Impl::market_time_label() const {
    const auto fetched = clock_time::local_seconds(market_snapshot.fetched, settings.timezone_offset_minutes);
    const auto now = clock_time::local_seconds(static_cast<std::int64_t>(std::time(nullptr)),
                                               settings.timezone_offset_minutes);
    if (!fetched) return {};
    const std::int64_t day = clock_time::unix_seconds_per_day;
    const auto local_time = static_cast<std::time_t>(*fetched);
    std::tm when{};
    if (!gmtime_r(&local_time, &when)) return {};
    // Ghep tay hai chu so, khong dung snprintf: ban build ESP-IDF (-O2, -Werror)
    // bao loi format-truncation vi khong biet gio, phut, ngay, thang chi co hai chu so.
    const auto two = [](int value) {
        value = std::clamp(value, 0, 99);
        return std::string(1, static_cast<char>('0' + value / 10)) + static_cast<char>('0' + value % 10);
    };
    if (now && *now / day == *fetched / day) return two(when.tm_hour) + ":" + two(when.tm_min);
    return two(when.tm_mday) + "/" + two(when.tm_mon + 1);
}

bool ReaderApp::Impl::market_begin(bool manual) {
    if (market_request_id || update_waiting()) return false;
    if (!wifi_enabled() || active_network || portal_live || wifi_worker) return false;
    const auto symbols = market_data::wanted(settings.market_show_vnindex, settings.market_show_upcom,
                                             settings.market_show_vn30, settings.market_symbols);
    if (symbols.empty()) return false;
    std::string problem;
    auto targets = wifi_targets(problem, true);  // thu moi mang da luu: o nha hay o van phong deu duoc
    if (targets.networks.empty()) return false;
    // Dia chi tram lay tu dia chi manifest: .../picopage/manifest.json -> .../picopage/gia?ma=...
    std::string url = update::manifest_url;
    url = url.substr(0, url.rfind('/') + 1) + "gia?ma=";
    for (std::size_t i = 0; i < symbols.size(); ++i) url += (i ? "," : "") + symbols[i];
    const auto local = clock_time::local_seconds(static_cast<std::int64_t>(std::time(nullptr)),
                                                 settings.timezone_offset_minutes);
    market_last_attempt = local ? *local : 0;
    market_hold = std::make_shared<std::atomic_bool>(false);
    market_request_id = ++update_sequence;
    update_request = UpdateOperation{UpdateOperation::Kind::Market, market_request_id, url, 0, {}, {},
                                     std::move(targets), market_hold};
    (void)manual;
    return true;
}

void ReaderApp::Impl::poll_market() {
    if (view != View::Home || display.busy()) return;
    if (market_redraw_pending) {
        market_redraw_pending = false;
        draw_home();
        overlay();
        return;
    }
    if (market_request_id || update_waiting()) return;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (!clock_time::valid(now)) return;
    const auto local = clock_time::local_seconds(now, settings.timezone_offset_minutes);
    if (!local) return;
    if (home_zone3_reading(*local)) return;  // vung 3 dang hien thong ke doc: khong tai gia (1.7.6)
    market_load();
    const auto symbols = market_data::wanted(settings.market_show_vnindex, settings.market_show_upcom,
                                             settings.market_show_vn30, settings.market_symbols);
    if (symbols.empty()) return;
    // Lan cap nhat gan nhat theo lich 9:16-14:46 T2-T6. So dang giu cu hon moc
    // do, va chua hoi tram tu sau moc do, thi tai. Ngoai gio: chi tai mot lan
    // de co gia dong cua phien gan nhat, roi nghi toi phien sau.
    const auto slot = market_schedule::last_refresh(*local, settings.market_refresh_minutes);
    const auto fetched = market_snapshot.fetched
        ? clock_time::local_seconds(market_snapshot.fetched, settings.timezone_offset_minutes) : std::nullopt;
    const std::int64_t fetched_local = fetched ? *fetched : 0;
    bool due = slot && fetched_local < slot && market_last_attempt < slot;
    // Ma moi them chua co gia: thu lai, nhung khong qua 15 phut mot lan.
    if (!due)
        for (const auto& symbol : symbols)
            if (!market_snapshot.find(symbol) && *local - market_last_attempt >= 15 * 60) { due = true; break; }
    if (!due) return;
    if (!background_fetch_allowed()) return;  // quy tac 19; nguong chinh trong Quan ly pin (1.7.1)
    market_begin(false);
}

void ReaderApp::Impl::market_complete(UpdateFailure failure, int status, const std::string& body) {
    bool fresh_any = false;
    if (failure == UpdateFailure::None && status == 200) {
        market_data::Snapshot fresh;
        if (market_data::parse(body, fresh) && market_data::merge(market_snapshot, fresh) > 0) {
            fresh_any = true;
            if (card_available) store.save_cache(market_data::cache_name, market_data::encode(market_snapshot));
        }
    }
    home_network_ok = fresh_any;
    if (view != View::Home) return;
    if (display.busy()) { market_redraw_pending = true; return; }
    draw_home();
    overlay();
}

// ---------------------------------------------------------------------------
// Lui mot cap tu man Menu va ba man mo-dun: man con ve Menu, Menu ve trang chu.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::menu_back() {
    if (view == View::Menu) draw_home();
    else draw_menu();
    overlay();
}

}  // namespace pico_page
