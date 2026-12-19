#include "app_impl.h"

#include "weather_data.h"
#include "pico_page/clock_time.h"

#include <ctime>

namespace pico_page {

// ---------------------------------------------------------------------------
// Thoi tiet va AQI qua tram Cloudflare (relay/weather.js), KevinP 1.5.0.
// Tac gia chot 17/12/2026: mac dinh vi tri tu dong theo mang, sai thi chon trong
// danh sach; 1 gio mot lan tu 6h den 22h; AQI hien so kem muc. Dung chung khe viec
// mang voi gia chung khoan va kiem cap nhat; Wi-Fi bat de tai roi nha ngay (quy tac
// 19); mat mang giu so cu (quy tac 21); pin duoi 15% khong tai nen.
// ---------------------------------------------------------------------------

void ReaderApp::Impl::weather_load() {
    if (weather_loaded || !card_available) return;
    weather_loaded = true;
    std::string cached;
    if (store.load_cache(weather_data::cache_name, weather_data::cache_limit, cached) == StoreStatus::Ok) {
        weather_data::Snapshot saved;
        if (weather_data::parse(cached, saved)) weather_snapshot = std::move(saved);
    }
}

std::string ReaderApp::Impl::weather_line() {
    weather_load();
    const auto& s = weather_snapshot;
    if (!s.has_temp && !s.has_sky) return {};
    std::string base;
    if (s.has_temp) base = weather_data::temperature(s.temp_tenths);
    if (s.has_sky) base += (base.empty() ? "" : " · ") + s.sky;
    if (!s.has_aqi) return base;
    // Uu tien: day du "AQI 152 Xau"; qua 628 px thi bo chu muc, giu con so.
    const std::string full = base + " · AQI " + std::to_string(s.aqi) + (s.level.empty() ? "" : " " + s.level);
    if (text_width(full, kMinFontSize) <= 628) return full;
    const std::string shorter = base + " · AQI " + std::to_string(s.aqi);
    return text_width(shorter, kMinFontSize) <= 628 ? shorter : base;
}

bool ReaderApp::Impl::weather_begin() {
    if (weather_request_id || market_request_id || update_waiting()) return false;
    if (!wifi_enabled() || active_network || portal_live || wifi_worker) return false;
    std::string problem;
    auto targets = wifi_targets(problem, true);
    if (targets.networks.empty()) return false;
    std::string url = update::manifest_url;
    url = url.substr(0, url.rfind('/') + 1) + "thoitiet?" + weather_data::query(settings.weather_place);
    const auto local = clock_time::local_seconds(static_cast<std::int64_t>(std::time(nullptr)),
                                                 settings.timezone_offset_minutes);
    weather_last_attempt = local ? *local : 0;
    weather_hold = std::make_shared<std::atomic_bool>(false);
    weather_request_id = ++update_sequence;
    update_request = UpdateOperation{UpdateOperation::Kind::Weather, weather_request_id, url, 0, {}, {},
                                     std::move(targets), weather_hold};
    return true;
}

void ReaderApp::Impl::poll_weather() {
    if (view != View::Home || display.busy()) return;
    if (weather_request_id || market_request_id || update_waiting()) return;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (!clock_time::valid(now)) return;
    const auto local = clock_time::local_seconds(now, settings.timezone_offset_minutes);
    if (!local) return;
    weather_load();
    const auto slot = weather_data::last_slot(*local);
    const auto fetched = weather_snapshot.fetched
        ? clock_time::local_seconds(weather_snapshot.fetched, settings.timezone_offset_minutes) : std::nullopt;
    const std::int64_t fetched_local = fetched ? *fetched : 0;
    bool due = fetched_local < slot && weather_last_attempt < slot;
    // Chua co so nao (moi cai, vua doi noi): thu lai, nhung khong qua 15 phut mot lan.
    if (!due && !weather_snapshot.has_temp && !weather_snapshot.has_sky &&
        *local - weather_last_attempt >= 15 * 60) due = true;
    if (!due) return;
    if (!background_fetch_allowed()) return;  // quy tac 19; nguong chinh trong Quan ly pin (1.7.1)
    weather_begin();
}

void ReaderApp::Impl::weather_complete(UpdateFailure failure, int status, const std::string& body) {
    if (failure == UpdateFailure::None && status == 200) {
        weather_data::Snapshot fresh;
        if (weather_data::parse(body, fresh) && weather_data::merge(weather_snapshot, fresh) && card_available)
            store.save_cache(weather_data::cache_name, weather_data::encode(weather_snapshot));
    }
    if (view == View::WeatherSettings) { draw_weather_settings(); overlay(); return; }  // cap nhat "Dang nhan"
    if (view != View::Home) return;
    if (display.busy()) { market_redraw_pending = true; return; }
    draw_home();
    overlay();
}

// ---------------------------------------------------------------------------
// Man chon dia diem: "Tu dong theo mang" o tren, duoi la luoi 2 cot 12 noi.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_weather_settings() {
    view = View::WeatherSettings;
    hits.clear();
    canvas.clear();
    weather_load();

    const std::string back = "‹ " + std::string(tr("菜单"));
    text(back, 28, top_for_middle(ui, kMinFontSize, 60), kMinFontSize, 300, 1);
    hits.push_back({0, 0, 320, 120, Back});
    const std::string title = tr("天气");
    const int title_width = text_width(title, 40);
    text(title, 656 - title_width, top_for_middle(ui, 40, 60, true), 40, title_width + 4, 1, true);
    canvas.line(28, 120, 656, 120, 1, 2);

    const bool automatic = weather_data::find_place(settings.weather_place) == nullptr;
    text(tr("地点"), 28, top_for_middle(ui, 40, 180, true), 40, 628, 1, true);
    button(WeatherAuto, tr("按网络自动定位"), 28, 224, 628, 96, automatic, kMinFontSize);
    const std::string found = weather_snapshot.place.empty()
        ? std::string(tr("尚未获取位置"))
        : trf("当前定位：{place}", {{"place", weather_snapshot.place}});
    text(found, 28, top_for_middle(ui, kMinFontSize, 360), kMinFontSize, 628, 3);

    text(tr("定位不对时，选择城市"), 28, top_for_middle(ui, 40, 444, true), 40, 628, 1, true);
    constexpr int cell_width = 304, cell_height = 84, gap_x = 20, gap_y = 16, top = 488;
    for (std::size_t index = 0; index < weather_data::places.size(); ++index) {
        const auto& place = weather_data::places[index];
        const int column = static_cast<int>(index) % 2, row = static_cast<int>(index) / 2;
        button(WeatherPlaceBase + static_cast<int>(index), place.name, 28 + column * (cell_width + gap_x),
               top + row * (cell_height + gap_y), cell_width, cell_height,
               settings.weather_place == place.key, kMinFontSize);
    }
}

bool ReaderApp::Impl::save_weather_place(const std::string& key) {
    // Luu theo dung quy trinh cua Pico Page (xem save_market_settings), khong dung persist().
    if (!begin_settings_edit(true)) return false;
    auto values = edit_snapshot.global_settings;
    values.weather_place = key;
    std::string detail;
    if (store.apply_settings(edit_snapshot, values, false, detail) != StoreStatus::Ok) {
        error(trf("天气设置未保存。{reason}。", {{"reason", reason(detail)}}));
        return false;
    }
    settings.weather_place = key;
    return true;
}

void ReaderApp::Impl::weather_settings_control(int id) {
    std::string key;
    if (id == WeatherAuto) key = "auto";
    else if (id >= WeatherPlaceBase && id < WeatherPlaceBase + static_cast<int>(weather_data::places.size()))
        key = weather_data::places[static_cast<std::size_t>(id - WeatherPlaceBase)].key;
    else return;
    if (key == settings.weather_place) return;
    if (!save_weather_place(key)) return;
    // Doi noi: so cu la cua noi khac, bo di de khong hien sai cho; ve trang chu la tai ngay.
    weather_snapshot = {};
    if (card_available) store.save_cache(weather_data::cache_name, weather_data::encode(weather_snapshot));
    weather_last_attempt = 0;
    draw_weather_settings();
    overlay();
}

}  // namespace pico_page
