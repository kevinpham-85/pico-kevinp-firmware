#include "app_impl.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace pico_page {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Luoi 3 x 3 tren man 684 x 1216. O 196 x 280, cach cot 20, cach dong 48,
// khoi luoi tu y = 192 den y = 1128, le trai phai 28.
constexpr int kCellWidth = 196, kCellHeight = 280;
constexpr int kColumnGap = 20, kRowGap = 48;
constexpr int kGridLeft = 28, kGridTop = 192;
constexpr int kIconSize = 112;

int cell_x(int column) { return kGridLeft + column * (kCellWidth + kColumnGap); }

// To mot hinh bat ky: moi diem anh lay 4 x 4 diem mau, dem so diem nam trong hinh
// roi pha mau voi nen dang co. inside(x, y) nhan toa do tinh tu tam o size x size.
template <class Inside>
void fill_shape(graphics::Canvas& canvas, int left, int top, int size, std::uint8_t gray, Inside inside) {
    const float half = static_cast<float>(size) / 2.0f;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            int hit = 0;
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx)
                    if (inside(static_cast<float>(x) + (static_cast<float>(sx) + 0.5f) / 4.0f - half,
                               static_cast<float>(y) + (static_cast<float>(sy) + 0.5f) / 4.0f - half)) ++hit;
            if (!hit) continue;
            const float coverage = static_cast<float>(hit) / 16.0f;
            const float base = static_cast<float>(canvas.pixel(left + x, top + y));
            canvas.pixel(left + x, top + y,
                         static_cast<std::uint8_t>(base + coverage * (static_cast<float>(gray) - base) + 0.5f));
        }
    }
}
int cell_y(int row) { return kGridTop + row * (kCellHeight + kRowGap); }

}  // namespace

// ---------------------------------------------------------------------------
// Hai hinh co ban. Canvas chi co pixel, fill_rect va line, nen hinh tron va
// goc bo phai tu ve; dung 16 muc xam de vien muot nhu icon Wi-Fi.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::filled_circle(int center_x, int center_y, double radius, std::uint8_t gray) {
    const int bound = static_cast<int>(radius) + 2;
    for (int row = -bound; row <= bound; ++row) {
        for (int col = -bound; col <= bound; ++col) {
            const double distance = std::sqrt(static_cast<double>(row * row + col * col));
            if (distance > radius + 0.6) continue;
            const double coverage = std::min(1.0, radius + 0.6 - distance);
            // Pha voi diem anh dang co, KHONG ghi de bang nen trang: ban dau tinh theo
            // nen trang nen phan mep mo cua goc bo tron de vet cung nhat len phan da
            // to den (tac gia thay vien tron o nut bat, 17/12). Mo phong: 110 diem
            // nhat lot vao giua nut -> 0 diem sau khi sua.
            const int x = center_x + col, y = center_y + row;
            if (x < 0 || y < 0 || x >= canvas.width() || y >= canvas.height()) continue;
            const double base = static_cast<double>(canvas.pixel(x, y));
            const double level = base + coverage * (static_cast<double>(gray) - base);
            canvas.pixel(x, y, static_cast<std::uint8_t>(level + 0.5));
        }
    }
}

void ReaderApp::Impl::filled_round_rect(int x, int y, int w, int h, int radius, std::uint8_t gray) {
    const int r = std::min(radius, std::min(w, h) / 2);
    canvas.fill_rect(x + r, y, w - 2 * r, h, gray);
    canvas.fill_rect(x, y + r, r, h - 2 * r, gray);
    canvas.fill_rect(x + w - r, y + r, r, h - 2 * r, gray);
    filled_circle(x + r, y + r, r, gray);
    filled_circle(x + w - r - 1, y + r, r, gray);
    filled_circle(x + r, y + h - r - 1, r, gray);
    filled_circle(x + w - r - 1, y + h - r - 1, r, gray);
}

// ---------------------------------------------------------------------------
// Cong tac bat tat kieu iPhone. Bat: nen den (xam 1), num trang ben phai.
// Tat: nen xam nhe (xam 11), num trang ben trai.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_switch(int id, int x, int middle, bool on) {
    // Rong 100 (dai hon 30% so voi 76 ban dau, tac gia chot 17/12). Khong ve
    // vien: hai duong thang tren va duoi truoc day lo ra ngoai goc bo tron.
    constexpr int width = 100, height = 44, knob = 18;
    const int y = middle - height / 2;
    filled_round_rect(x, y, width, height, height / 2, on ? 1 : 11);
    filled_circle(on ? x + width - height / 2 : x + height / 2, middle, knob, 15);
    hits.push_back({x - 8, y - 8, width + 16, height + 16, id});
}

// ---------------------------------------------------------------------------
// Bon icon 112 x 112, net day 5 px cho ro tren man e-ink.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_menu_icon(int id, int x, int y, std::uint8_t ink) {
    constexpr int size = kIconSize, stroke = 5;
    switch (id) {
    case MenuLibrary: {
        // Ke sach: ba gay sach dung, mot cuon nghieng, thanh ke ben duoi.
        canvas.fill_rect(x + 4, y + size - 14, size - 8, 8, ink);
        static constexpr int lefts[] = {10, 32, 56}, heights[] = {74, 84, 66};
        for (int i = 0; i < 3; ++i) {
            const int top = y + size - 14 - heights[i];
            canvas.fill_rect(x + lefts[i], top, 18, heights[i], ink);
            canvas.fill_rect(x + lefts[i] + 4, top + 12, 10, 4, 15);
        }
        // Cuon nghieng tua vao cuon thu ba.
        fill_shape(canvas, x, y, size, ink, [](float px, float py) {
            const float c = 0.940f, s = 0.342f;  // nghieng 20 do
            const float u = (px - 30.0f) * c + (py - 14.0f) * s, v = -(px - 30.0f) * s + (py - 14.0f) * c;
            return u > -9.0f && u < 9.0f && v > -38.0f && v < 38.0f;
        });
        break;
    }
    case MenuCalendar: {
        // To lich: khung bo goc, dai dau den, hai vong treo, luoi ngay 3 x 3 voi
        // trang khuyet o goc duoi phai (lich am duong, 1.7.3).
        const int left = x + 8, top = y + 16, w = size - 16, h = size - 20;
        filled_round_rect(left, top, w, h, 10, ink);
        filled_round_rect(left + stroke, top + 26, w - 2 * stroke, h - 26 - stroke, 4, 15);
        canvas.fill_rect(x + 30, y + 4, 9, 24, ink);
        canvas.fill_rect(x + size - 39, y + 4, 9, 24, ink);
        canvas.fill_rect(x + 28, y + 8, 13, 4, 15);
        canvas.fill_rect(x + size - 41, y + 8, 13, 4, 15);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) {
                if (r == 2 && c == 2) continue;
                canvas.fill_rect(left + 14 + c * 26, top + 36 + r * 20, 14, 12, ink);
            }
        const int mx = left + 14 + 2 * 26 + 7, my = top + 36 + 2 * 20 + 6;
        filled_circle(mx, my, 11, ink);
        filled_circle(mx + 6, my - 4, 9.5, 15);
        break;
    }
    case MenuBattery:
        // Vien pin dung, day khoang hai phan ba.
        draw_standing_battery(x + 28, y + 2, 56, 108, 66, ink);
        break;
    case MenuStatistics: {
        // Quyen sach dong (bia dac, gay sach, nhan ten) va dong ho bam gio de len
        // goc duoi ben phai (tac gia chon 18/12). Quanh dong ho co vien trang de
        // tach khoi bia sach.
        filled_round_rect(x + 6, y + 4, 62, 92, 6, ink);
        canvas.fill_rect(x + 18, y + 4, 3, 92, 15);           // gay sach
        canvas.fill_rect(x + 28, y + 20, 30, 5, 15);          // nhan ten
        canvas.fill_rect(x + 28, y + 31, 22, 5, 15);
        const int cx = x + 76, cy = y + 76;
        filled_circle(cx, cy, 36, 15);                        // vien trang tach
        canvas.fill_rect(cx - 11, cy - 49, 22, 16, 15);
        canvas.fill_rect(cx - 8, cy - 45, 16, 7, ink);        // num bam
        canvas.fill_rect(cx - 3, cy - 40, 6, 8, ink);
        filled_circle(cx, cy, 30, ink);                       // mat dong ho
        filled_circle(cx, cy, 24, 15);
        for (int tick = 0; tick < 4; ++tick) {
            const double angle = tick * kPi / 2.0;
            canvas.line(cx + static_cast<int>(std::cos(angle) * 17), cy + static_cast<int>(std::sin(angle) * 17),
                        cx + static_cast<int>(std::cos(angle) * 23), cy + static_cast<int>(std::sin(angle) * 23),
                        ink, 3);
        }
        canvas.line(cx, cy, cx + 11, cy - 13, ink, 4);        // kim chi khoang 2 gio
        filled_circle(cx, cy, 4, ink);
        break;
    }
    case MenuImport: {
        // Khay nhan va mui ten xuong.
        canvas.line(x + 56, y + 6, x + 56, y + 60, ink, stroke + 1);
        for (int row = 0; row < 22; ++row) canvas.fill_rect(x + 56 - 22 + row, y + 52 + row, 2 * (22 - row) + 1, 1, ink);
        canvas.line(x + 8, y + 74, x + 8, y + 104, ink, stroke);
        canvas.line(x + 8, y + 104, x + size - 8, y + 104, ink, stroke);
        canvas.line(x + size - 8, y + 74, x + size - 8, y + 104, ink, stroke);
        break;
    }
    case MenuStocks: {
        // Bon cot cao dan kem mui ten cheo len.
        static constexpr int heights[] = {26, 44, 36, 62};
        for (int column = 0; column < 4; ++column) {
            const int bar_x = x + 6 + column * 26;
            canvas.fill_rect(bar_x, y + size - 12 - heights[column], 18, heights[column], 1);
        }
        canvas.line(x + 8, y + 40, x + size - 14, y + 8, 1, stroke);
        for (int row = 0; row < 16; ++row)
            canvas.fill_rect(x + size - 20 + row / 2, y + 4 + row, 16 - row, 1, 1);
        break;
    }
    case MenuWeather: {
        // Mat troi co tia, dam may che goc duoi ben phai.
        const int sun_x = x + 40, sun_y = y + 38;
        filled_circle(sun_x, sun_y, 20, 1);
        filled_circle(sun_x, sun_y, 14, 15);
        for (int ray = 0; ray < 8; ++ray) {
            const double angle = ray * kPi / 4.0;
            canvas.line(sun_x + static_cast<int>(std::cos(angle) * 27),
                        sun_y + static_cast<int>(std::sin(angle) * 27),
                        sun_x + static_cast<int>(std::cos(angle) * 36),
                        sun_y + static_cast<int>(std::sin(angle) * 36), 1, 4);
        }
        filled_circle(x + 52, y + 80, 20, 1);
        filled_circle(x + 78, y + 84, 16, 1);
        filled_circle(x + 34, y + 86, 14, 1);
        canvas.fill_rect(x + 34, y + 86, 60, 16, 1);
        break;
    }
    case MenuEnglish: {
        // Quyen sach mo: hai trang nghieng, gay sach o giua.
        canvas.line(x + 56, y + 20, x + 56, y + 94, 1, stroke);
        canvas.line(x + 6, y + 26, x + 52, y + 18, 1, stroke);
        canvas.line(x + 6, y + 26, x + 6, y + 92, 1, stroke);
        canvas.line(x + 6, y + 92, x + 52, y + 98, 1, stroke);
        canvas.line(x + size - 6, y + 26, x + 60, y + 18, 1, stroke);
        canvas.line(x + size - 6, y + 26, x + size - 6, y + 92, 1, stroke);
        canvas.line(x + size - 6, y + 92, x + 60, y + 98, 1, stroke);
        break;
    }
    default: {
        // Banh rang mau B (tac gia chon 17/12/2026 trong ba mau): 6 rang to, vai
        // rang bo tron, than dac, lo tron giua. Than ban kinh 41, dinh rang 54, lo 16.
        // Chi vung rang (41..54,5) moi can tinh goc; than va lo quyet dinh theo ban kinh.
        fill_shape(canvas, x, y, size, 1, [](float px, float py) {
            const float r = std::sqrt(px * px + py * py);
            if (r < 16.0f || r > 54.5f) return false;
            if (r <= 41.0f) return true;
            const float c = std::cos(6.0f * std::atan2(py, px));  // 1 o giua rang
            float k = std::clamp((c + 0.15f) / 0.55f, 0.0f, 1.0f);
            k = k * k * (3.0f - 2.0f * k);                        // bo tron vai rang
            return r <= 41.0f + 13.0f * k;
        });
        break;
    }
    }
}

// ---------------------------------------------------------------------------
// Man Menu: luoi 3 x 3. Bon o dau co noi dung, nam o con lai de trang va
// khong nhan cham. Vi tri chin o la co dinh, them muc moi khong lam xe dich
// nhung muc da quen tay.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_menu() {
    view = View::Menu;
    hits.clear();
    canvas.clear();

    // Tieu de rieng o co 48 dam, khong dung header() chung vi header() con ve
    // o co 32 va 28, duoi san cua quy tac 22; header() se duoc dung lai o 1.3.1.
    const std::string title = tr("菜单");
    center(title, 0, top_for_middle(ui, 48, 56, true), 684, 48, 1, true);
    canvas.line(28, 100, 656, 100, 1, 2);

    struct Item {
        int id;
        const char* label;
    };
    // Vi tri co dinh (tac gia chot 18/12): hang 1 Chung khoan, Thoi tiet, Tieng Anh;
    // hang 2 Cai dat (giu cho cu), Thong ke doc, Nhap sach; hang 3 Thu vien, Quan ly pin.
    const std::array<Item, 9> items{{{MenuStocks, tr("股票")},
                                     {MenuWeather, tr("天气")},
                                     {MenuEnglish, tr("英语学习")},
                                     {MenuDeviceSettings, tr("设置")},
                                     {MenuStatistics, statistics_entry(false)},
                                     {MenuImport, tr("导入书籍")},
                                     {MenuLibrary, tr("书库")},
                                     {MenuBattery, tr("电池管理")},
                                     {MenuCalendar, tr("日历")}}};
    for (std::size_t index = 0; index < items.size(); ++index) {
        // Ba muc can the TF: khong co the thi ve mo va khong nhan cham.
        const bool needs_card = items[index].id == MenuLibrary || items[index].id == MenuStatistics ||
                                items[index].id == MenuImport;
        const bool enabled = !needs_card || card_available;
        const int column = static_cast<int>(index) % 3, row = static_cast<int>(index) / 3;
        const int x = cell_x(column), y = cell_y(row);
        draw_menu_icon(items[index].id, x + (kCellWidth - kIconSize) / 2, y + 20, enabled ? 1 : 8);
        // Nhan bat dau o cung mot do cao trong moi o, du mot dong hay hai dong,
        // de hang icon khong bi xo lech.
        wrapped(items[index].label, x, y + 152, kCellWidth, kMinFontSize, false);
        const int label_width = text_width(items[index].label, kMinFontSize);
        const std::uint8_t ink = enabled ? 1 : 8;
        if (label_width <= kCellWidth)
            center(items[index].label, x, y + 152, kCellWidth, kMinFontSize, ink);
        else
            title_lines(items[index].label, x, y + 152, kCellWidth, kMinFontSize, false, 2, ink, true, true);
        if (enabled) hits.push_back({x, y, kCellWidth, kCellHeight, items[index].id});
    }
}

void ReaderApp::Impl::menu_control(int id) {
    switch (id) {
    case MenuStocks:
        market_slot = -1;
        draw_market_settings();
        break;
    case MenuWeather:
        draw_weather_settings();
        break;
    case MenuEnglish:
        draw_english_settings();
        break;
    case MenuDeviceSettings:
        draw_settings();
        break;
    case MenuLibrary:
        scan_library();
        draw_library();
        break;
    case MenuStatistics:
        open_statistics(false);  // tu ve va lam moi man hinh
        return;
    case MenuBattery:
        draw_battery();
        break;
    case MenuCalendar:
        open_calendar();
        break;
    case MenuImport:
        if (chapter_session_in_library) release_chapter_session();
        import_from_settings = false;
        draw_import();
        break;
    default:
        return;
    }
    overlay();
}

// ---------------------------------------------------------------------------
// Khung rong cho mo-dun chua lam. Co san tieu de va duong ke de ban sau chi
// viec do noi dung vao, khong phai dung lai bo cuc.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_module_placeholder(View target, const std::string& title) {
    view = target;
    hits.clear();
    canvas.clear();
    const std::string back = "‹ " + std::string(tr("菜单"));
    text(back, 28, top_for_middle(ui, kMinFontSize, 60), kMinFontSize, 300, 1);
    hits.push_back({0, 0, 320, 120, Back});
    // Tieu de 40 px, bang co "Ma theo doi" va "Chi so" (tac gia chot 17/12; truoc la 44).
    const int title_width = text_width(title, 40);
    text(title, 656 - title_width, top_for_middle(ui, 40, 60, true), 40, title_width + 4, 1, true);
    canvas.line(28, 120, 656, 120, 1, 2);
    center(tr("暂无参数"), 0, top_for_middle(ui, kMinFontSize, 620), 684, kMinFontSize, 3);
}

// ---------------------------------------------------------------------------
// Man cai dat chung khoan: sau o ma va ba cong tac chi so.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_market_settings() {
    view = View::MarketSettings;
    hits.clear();
    canvas.clear();

    const std::string back = "‹ " + std::string(tr("菜单"));
    text(back, 28, top_for_middle(ui, kMinFontSize, 60), kMinFontSize, 300, 1);
    hits.push_back({0, 0, 320, 120, Back});
    const std::string title = tr("股票");
    // Tieu de 40 px, bang co "Ma theo doi" va "Chi so" (tac gia chot 17/12; truoc la 44).
    const int title_width = text_width(title, 40);
    text(title, 656 - title_width, top_for_middle(ui, 40, 60, true), 40, title_width + 4, 1, true);
    canvas.line(28, 120, 656, 120, 1, 2);

    // --- sau o ma theo doi ---------------------------------------------------
    text(tr("自选代码"), 28, top_for_middle(ui, 40, 180, true), 40, 628, 1, true);
    text(tr("点按空格输入代码"), 28, top_for_middle(ui, kMinFontSize, 240), kMinFontSize, 628, 3);

    constexpr int slot_width = 300, slot_height = 96, slot_gap = 28;
    for (std::size_t index = 0; index < ReaderSettings::market_symbol_slots; ++index) {
        const int column = static_cast<int>(index) % 2, row = static_cast<int>(index) / 2;
        const int x = 28 + column * (slot_width + slot_gap);
        const int y = 292 + row * (slot_height + 20);
        outline(x, y, slot_width, slot_height, 2, 1);
        const std::string& code = settings.market_symbols[index];
        if (code.empty())
            center("— — —", x, top_for_middle(ui, kMinFontSize, y + slot_height / 2), slot_width,
                   kMinFontSize, 8);
        else
            center(code, x, top_for_middle(ui, 44, y + slot_height / 2, true), slot_width, 44, 1, true);
        hits.push_back({x, y, slot_width, slot_height, MarketSlotBase + static_cast<int>(index)});
    }

    // --- ba cong tac chi so --------------------------------------------------
    text(tr("指数"), 28, top_for_middle(ui, 40, 696, true), 40, 628, 1, true);
    struct Row {
        int id;
        const char* label;
        bool on;
    };
    const std::array<Row, 3> rows{{{MarketVnIndex, "VN-Index", settings.market_show_vnindex},
                                   {MarketUpcom, "UPCoM", settings.market_show_upcom},
                                   {MarketVn30, "VN30", settings.market_show_vn30}}};
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const int middle = 790 + static_cast<int>(index) * 104;
        text(rows[index].label, 28, top_for_middle(ui, kMinFontSize, middle), kMinFontSize, 460, 1);
        draw_switch(rows[index].id, 656 - 100, middle, rows[index].on);
        if (index + 1 < rows.size()) canvas.line(28, middle + 52, 656, middle + 52, 8, 1);
    }

    // --- nhip cap nhat gia: [-] 15 phut [+] ---------------------------------
    canvas.line(28, 1054, 656, 1054, 1, 2);
    constexpr int refresh_middle = 1124, step_size = 80;
    text(tr("更新间隔"), 28, top_for_middle(ui, kMinFontSize, refresh_middle), kMinFontSize, 300, 1);
    const auto& choices = ReaderSettings::market_refresh_choices;
    const int minutes = settings.market_refresh_minutes;
    const bool at_min = minutes <= choices[0];
    const bool at_max = minutes >= choices[std::size(choices) - 1];
    const int plus_x = 656 - step_size, minus_x = plus_x - 168 - step_size;
    const int step_y = refresh_middle - step_size / 2;
    if (at_min) disabled_button("−", minus_x, step_y, step_size, step_size, 44);
    else button(MarketRefreshDown, "−", minus_x, step_y, step_size, step_size, false, 44);
    if (at_max) disabled_button("+", plus_x, step_y, step_size, step_size, 44);
    else button(MarketRefreshUp, "+", plus_x, step_y, step_size, step_size, false, 44);
    const std::string value = trf("{minutes} 分钟", {{"minutes", std::to_string(minutes)}});
    center(value, minus_x + step_size, top_for_middle(ui, kMinFontSize, refresh_middle, true), 168,
           kMinFontSize, 1, true);
}

void ReaderApp::Impl::market_settings_control(int id) {
    if (id >= MarketSlotBase &&
        id < MarketSlotBase + static_cast<int>(ReaderSettings::market_symbol_slots)) {
        market_slot = id - MarketSlotBase;
        open_entry(TextEntry::Field::StockSymbol, settings.market_symbols[static_cast<std::size_t>(market_slot)]);
        return;
    }
    if (id == MarketRefreshDown || id == MarketRefreshUp) {
        // Buoc qua danh sach 5 / 10 / 15 / 30 / 60, dung o hai dau.
        const auto& choices = ReaderSettings::market_refresh_choices;
        const int count = static_cast<int>(std::size(choices));
        int index = 0;
        while (index < count && choices[index] != settings.market_refresh_minutes) ++index;
        if (index == count) index = 2;  // gia tri la thi ve mac dinh 15 phut
        index = std::clamp(index + (id == MarketRefreshUp ? 1 : -1), 0, count - 1);
        if (choices[index] == settings.market_refresh_minutes) return;
        auto wanted = settings;
        wanted.market_refresh_minutes = choices[index];
        if (!save_market_settings(wanted)) return;
        draw_market_settings();
        overlay();
        return;
    }
    auto wanted = settings;
    bool* target = nullptr;
    if (id == MarketVnIndex) target = &wanted.market_show_vnindex;
    else if (id == MarketUpcom) target = &wanted.market_show_upcom;
    else if (id == MarketVn30) target = &wanted.market_show_vn30;
    if (!target) return;
    *target = !*target;
    if (!save_market_settings(wanted)) return;
    market_last_attempt = 0;  // ve trang chu la tai ngay chi so vua bat
    draw_market_settings();
    overlay();
}

bool ReaderApp::Impl::save_market_settings(const ReaderSettings& wanted) {
    if (!begin_settings_edit(true)) return false;  // da bao loi neu tep cau hinh hong
    auto values = edit_snapshot.global_settings;
    values.market_symbols = wanted.market_symbols;
    values.market_show_vnindex = wanted.market_show_vnindex;
    values.market_show_upcom = wanted.market_show_upcom;
    values.market_show_vn30 = wanted.market_show_vn30;
    values.market_refresh_minutes = wanted.market_refresh_minutes;
    std::string detail;
    if (store.apply_settings(edit_snapshot, values, false, detail) != StoreStatus::Ok) {
        error(trf("股票设置未保存。{reason}。", {{"reason", reason(detail)}}));
        return false;
    }
    settings.market_symbols = values.market_symbols;
    settings.market_show_vnindex = values.market_show_vnindex;
    settings.market_show_upcom = values.market_show_upcom;
    settings.market_show_vn30 = values.market_show_vn30;
    settings.market_refresh_minutes = values.market_refresh_minutes;
    return true;
}

}  // namespace pico_page
