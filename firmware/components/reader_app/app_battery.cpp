// Quan ly pin (KevinP 1.7.1): thong tin pin, bieu do 7 ngay, uoc tinh con lai,
// cai dat tiet kiem pin va loi tat sang Nguon & ngu. Logic o battery_history.h.
//
// Khong co tinh nang ngat sac o 85%: chip nguon cua Read Pico khong co lenh dung
// sac hay gioi han muc sac (da doc read_pico_pmu_protocol.h, 18/12/2026).

#include "app_impl.h"
#include "battery_history.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>

namespace pico_page {

namespace {

constexpr int kChartLeft = 124, kChartRight = 648, kChartTop = 488, kChartHeight = 150;

std::string volts(int millivolts) {
    // 3920 -> "3,92 V" (dau phay thap phan kieu Viet)
    const int hundredths = (millivolts + 5) / 10;
    std::string out = std::to_string(hundredths / 100) + ",";
    const int rest = hundredths % 100;
    if (rest < 10) out += "0";
    return out + std::to_string(rest) + " V";
}

}  // namespace

// ---------------------------------------------------------------------------
// Ghi lich su pin khi may thuc (goi trong poll_background).
// ---------------------------------------------------------------------------
void ReaderApp::Impl::poll_battery() {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (!clock_time::valid(now)) { usage_tracker.reset(); return; }
    poll_usage(now);
    if (!card_available || usb_prepared || !battery_percent) return;
    if (!battery_loaded) {
        battery_loaded = true;
        std::string cached;
        if (store.load_cache(battery_history::cache_name, battery_history::cache_limit, cached) == StoreStatus::Ok)
            battery_samples = battery_history::parse(cached);
    }
    if (!battery_history::should_record(battery_samples, now, *battery_percent, battery_charging)) return;
    battery_history::record(battery_samples, now, *battery_percent, battery_charging);
    store.save_cache(battery_history::cache_name, battery_history::encode(battery_samples));
}

bool ReaderApp::Impl::background_fetch_allowed() const {
    if (!settings.battery_auto_fetch) return false;
    return battery_charging || !battery_percent || *battery_percent >= settings.battery_low_percent;  // quy tac 19
}

// ---------------------------------------------------------------------------
// Bieu tuong vien pin dung (dung chung cho Menu va man nay).
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_standing_battery(int x, int y, int width, int height, int percent, std::uint8_t ink) {
    const int cap_w = width * 2 / 5, cap_h = std::max(6, height / 14), stroke = std::max(4, width / 12);
    canvas.fill_rect(x + (width - cap_w) / 2, y, cap_w, cap_h, ink);
    const int body_y = y + cap_h;
    const int body_h = height - cap_h;
    canvas.fill_rect(x, body_y, width, stroke, ink);
    canvas.fill_rect(x, body_y + body_h - stroke, width, stroke, ink);
    canvas.fill_rect(x, body_y, stroke, body_h, ink);
    canvas.fill_rect(x + width - stroke, body_y, stroke, body_h, ink);
    const int inner = body_h - 2 * stroke - 2 * 4;
    const int filled = inner * std::clamp(percent, 0, 100) / 100;
    if (filled > 0)
        canvas.fill_rect(x + stroke + 4, body_y + body_h - stroke - 4 - filled, width - 2 * stroke - 8, filled, ink);
}

// ---------------------------------------------------------------------------
// Man Quan ly pin.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::draw_battery() {
    view = View::BatterySettings;
    hits.clear();
    canvas.clear();
    english_header(tr("菜单"), tr("电池管理"));
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    const bool clock_ok = clock_time::valid(now);
    if (!battery_loaded && card_available) {
        battery_loaded = true;
        std::string cached;
        if (store.load_cache(battery_history::cache_name, battery_history::cache_limit, cached) == StoreStatus::Ok)
            battery_samples = battery_history::parse(cached);
    }

    // Khoi tren: vien pin to + so % 72 dam + trang thai sac va dien ap.
    const int percent = battery_percent.value_or(0);
    draw_standing_battery(40, 140, 64, 116, percent, battery_percent ? 1 : 8);
    text(battery_percent ? std::to_string(percent) + "%" : std::string("--%"), 136, 128, 72, 480, 1, true);
    std::string state = battery_charging ? tr("充电中") : battery_percent ? tr("未充电") : tr("电量未知");
    if (battery_millivolts > 0) state += " · " + volts(battery_millivolts);
    text(state, 136, 228, kRowSize, 512, 3);

    // Uoc tinh con lai.
    int y = 296;
    if (battery_charging) {
        y += title_lines(tr("正在充电，暂不估算"), 28, y, 628, kRowSize, false, 2, 1);
    } else if (battery_percent && clock_ok) {
        const auto estimate = battery_history::estimate(battery_samples, now, percent);
        if (estimate.ready) {
            const auto hours = estimate.remaining_seconds / 3600, days = hours / 24;
            y += title_lines(days ? trf("预计还能用约 {days} 天 {hours} 小时", {{"days", std::to_string(days)}, {"hours", std::to_string(hours % 24)}})
                                  : trf("预计还能用约 {hours} 小时", {{"hours", std::to_string(std::max<std::int64_t>(1, hours))}}),
                             28, y, 628, kRowSize, true, 1, 1);
            y += title_lines(trf("自上次充电：{hours} 小时内下降 {percent}%",
                                 {{"hours", std::to_string(estimate.since_seconds / 3600)}, {"percent", std::to_string(estimate.dropped)}}),
                             28, y, 628, kRowSize, false, 1, 3);
        } else y += title_lines(tr("数据还不够，暂无法估算"), 28, y, 628, kRowSize, false, 2, 3);
    } else y += title_lines(tr("数据还不够，暂无法估算"), 28, y, 628, kRowSize, false, 2, 3);

    // Bieu do 7 ngay: cot doc la ngay, duong ngang 50%; dot sac ve xam.
    text(tr("近 7 天电量"), 28, 424, kRowSize, 628, 3);
    const int bottom = kChartTop + kChartHeight, width = kChartRight - kChartLeft;
    text("100%", 24, kChartTop - 20, kRowSize, 96, 3);
    text("0%", 24, bottom - 36, kRowSize, 96, 3);
    canvas.line(kChartLeft, kChartTop, kChartRight, kChartTop, 12, 1);
    for (int x = kChartLeft; x < kChartRight; x += 12) canvas.line(x, kChartTop + kChartHeight / 2, x + 5, kChartTop + kChartHeight / 2, 8, 1);
    canvas.line(kChartLeft, bottom, kChartRight, bottom, 1, 2);
    if (clock_ok) {
        const std::int64_t offset = static_cast<std::int64_t>(settings.timezone_offset_minutes) * 60;
        const std::int64_t local_now = now + offset;
        const std::int64_t today = local_now / 86400 * 86400;     // 0h hom nay (gio dia phuong)
        const std::int64_t start = today - 6 * 86400;             // 0h cua 6 ngay truoc
        const std::int64_t span = 7 * 86400;
        for (int day = 0; day < 7; ++day) {
            const int x0 = kChartLeft + width * day / 7, x1 = kChartLeft + width * (day + 1) / 7;
            if (day) canvas.line(x0, kChartTop, x0, bottom, 12, 1);
            std::time_t t = static_cast<std::time_t>(start + day * 86400);
            std::tm parts{};
            gmtime_r(&t, &parts);
            center(std::to_string(parts.tm_mday), x0, bottom + 6, x1 - x0, kRowSize, day == 6 ? 1 : 3, day == 6);
        }
        const auto point = [&](const battery_history::Sample& sample, int& px, int& py) {
            px = kChartLeft + static_cast<int>(static_cast<double>(sample.time + offset - start) / span * width);
            py = bottom - sample.percent * kChartHeight / 100;
            return px >= kChartLeft && px <= kChartRight;
        };
        for (std::size_t i = 0; i < battery_samples.size(); ++i) {
            int x, py;
            if (!point(battery_samples[i], x, py)) continue;
            const std::uint8_t ink = battery_samples[i].charging ? 6 : 1;
            canvas.fill_rect(x - 3, py - 3, 7, 7, ink);
            if (i && battery_samples[i].time - battery_samples[i - 1].time <= 3 * battery_history::hour) {
                int px, ppy;
                if (point(battery_samples[i - 1], px, ppy)) canvas.line(px, ppy, x, py, ink, 3);
            }
        }
        if (battery_samples.empty()) {
            const int empty_height = title_lines(tr("还没有记录，设备醒着时每小时记录一次"), kChartLeft + 8, 0, width - 16, kRowSize, false, 2, 3, false);
            canvas.fill_rect(kChartLeft + 4, kChartTop + (kChartHeight - empty_height) / 2 - 4, width - 8, empty_height + 8, 15);
            title_lines(tr("还没有记录，设备醒着时每小时记录一次"), kChartLeft + 8, kChartTop + (kChartHeight - empty_height) / 2, width - 16,
                        kRowSize, false, 2, 3, true, true);
        }
    }

    // Cai dat tiet kiem pin.
    canvas.line(28, 706, 656, 706, 1, 2);
    text(tr("自动下载行情与天气"), 28, top_for_middle(ui, kRowSize, 758), kRowSize, 500, 1);
    draw_switch(BatteryAutoFetch, 556, 758, settings.battery_auto_fetch);
    canvas.line(28, 810, 656, 810, 8, 1);
    {
        constexpr int middle = 862, step = 80, value_width = 120;
        const int plus_x = 656 - step, minus_x = plus_x - value_width - step;
        const auto& choices = ReaderSettings::battery_low_choices;
        const int low = settings.battery_low_percent;
        text(tr("低电量阈值"), 28, top_for_middle(ui, kRowSize, middle), kRowSize, minus_x - 40, 1);
        if (low > choices[0]) button(BatteryLowDown, "−", minus_x, middle - step / 2, step, step, false, 44);
        else disabled_button("−", minus_x, middle - step / 2, step, step, 44);
        if (low < choices[std::size(choices) - 1]) button(BatteryLowUp, "+", plus_x, middle - step / 2, step, step, false, 44);
        else disabled_button("+", plus_x, middle - step / 2, step, step, 44);
        center(std::to_string(low) + "%", minus_x + step, top_for_middle(ui, kRowSize, middle, true), value_width, kRowSize, 1, true);
    }
    title_lines(tr("低于阈值且未充电时，不自动下载。"), 28, 910, 628, kRowSize, false, 2, 3);
    value_row(BatteryHourlyOpen, tr("按小时用机"), "", "", 1022, 92);
    value_row(BatteryPowerOpen, tr("电源与休眠"), "", "", 1114, 92);
}

bool ReaderApp::Impl::save_battery_settings(bool auto_fetch, int low_percent) {
    if (!begin_settings_edit(true)) return false;
    auto values = edit_snapshot.global_settings;
    values.battery_auto_fetch = auto_fetch;
    values.battery_low_percent = low_percent;
    std::string detail;
    if (store.apply_settings(edit_snapshot, values, false, detail) != StoreStatus::Ok) {
        error(trf("电池设置未保存。{reason}。", {{"reason", reason(detail)}}));
        return false;
    }
    settings.battery_auto_fetch = auto_fetch;
    settings.battery_low_percent = low_percent;
    return true;
}

void ReaderApp::Impl::battery_control(int id) {
    if (id == BatteryHourlyOpen) {
        usage_day_back = 0;
        usage_hour = -1;
        draw_battery_hourly();
        overlay();
        return;
    }
    if (id == BatteryPowerOpen) {
        power_from_battery = true;
        control(PowerSettings);  // control() tu lam moi man hinh
        return;
    }
    bool auto_fetch = settings.battery_auto_fetch;
    int low = settings.battery_low_percent;
    const auto& choices = ReaderSettings::battery_low_choices;
    const int count = static_cast<int>(std::size(choices));
    if (id == BatteryAutoFetch) auto_fetch = !auto_fetch;
    else if (id == BatteryLowDown || id == BatteryLowUp) {
        int index = 0;
        while (index + 1 < count && choices[index] < low) ++index;
        low = choices[std::clamp(index + (id == BatteryLowUp ? 1 : -1), 0, count - 1)];
    } else return;
    if (!save_battery_settings(auto_fetch, low)) return;
    draw_battery();
    overlay();
}

// ---------------------------------------------------------------------------
// Dung may theo gio (1.7.2). Logic o usage_history.h.
// ---------------------------------------------------------------------------
void ReaderApp::Impl::poll_usage(std::int64_t now) {
    if (!card_available || usb_prepared) { usage_tracker.reset(); return; }
    if (!usage_loaded) {
        usage_loaded = true;
        std::string cached;
        if (store.load_cache(usage_history::cache_name, usage_history::cache_limit, cached) == StoreStatus::Ok)
            usage_days = usage_history::parse(cached);
    }
    const std::int64_t offset = static_cast<std::int64_t>(settings.timezone_offset_minutes) * 60;
    if (usage_tracker.tick(usage_days, now, offset)) usage_dirty = true;
    // Ghi xuong the moi 10 phut hoac khi sang gio moi, va truoc khi ngu (flush_usage).
    if (usage_dirty && (now - usage_saved_at >= 600 || now / 3600 != usage_saved_at / 3600)) {
        store.save_cache(usage_history::cache_name, usage_history::encode(usage_days));
        usage_dirty = false;
        usage_saved_at = now;
    }
}

void ReaderApp::Impl::flush_usage() {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (clock_time::valid(now)) poll_usage(now);
    if (usage_dirty && card_available && !usb_prepared) {
        store.save_cache(usage_history::cache_name, usage_history::encode(usage_days));
        usage_dirty = false;
        usage_saved_at = now;
    }
    usage_tracker.reset();
}

namespace {

constexpr int kHourLeft = 84, kHourRight = 652;
constexpr int kAwakeTop = 420, kAwakeHeight = 190;
constexpr int kDrainTop = 744, kDrainHeight = 140;

int hour_x(int hour) { return kHourLeft + (kHourRight - kHourLeft) * hour / 24; }

std::string one_decimal(double value) {
    // 0.35 -> "0,4"
    const int tenths = static_cast<int>(value * 10.0 + 0.5);
    return std::to_string(tenths / 10) + "," + std::to_string(tenths % 10);
}

}  // namespace

void ReaderApp::Impl::draw_battery_hourly() {
    view = View::BatteryHourly;
    hits.clear();
    canvas.clear();
    english_header(tr("电池管理"), tr("按小时用机"));
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (!clock_time::valid(now)) {
        title_lines(tr("时钟未设置，暂无数据"), 28, 200, 628, kRowSize, false, 2, 3);
        return;
    }
    if (card_available && !usb_prepared) poll_usage(now);
    if (!battery_loaded && card_available) {
        battery_loaded = true;
        std::string cached;
        if (store.load_cache(battery_history::cache_name, battery_history::cache_limit, cached) == StoreStatus::Ok)
            battery_samples = battery_history::parse(cached);
    }
    const std::int64_t offset = static_cast<std::int64_t>(settings.timezone_offset_minutes) * 60;
    const std::int64_t local_now = now + offset;
    const std::int64_t today = usage_history::floor_div(local_now, usage_history::day_seconds);
    usage_day_back = std::clamp(usage_day_back, 0, usage_history::keep_days - 1);
    const std::int64_t day = today - usage_day_back;
    const int now_hour = usage_day_back == 0 ? static_cast<int>((local_now - today * usage_history::day_seconds) / 3600) : 24;

    // Hang chon ngay: ‹  Hom nay · 18/12  ›
    {
        constexpr int middle = 172, size = 80;
        if (usage_day_back < usage_history::keep_days - 1) button(UsageDayPrev, "‹", 28, middle - size / 2, size, size, false, 44);
        else disabled_button("‹", 28, middle - size / 2, size, size, 44);
        if (usage_day_back > 0) button(UsageDayNext, "›", 656 - size, middle - size / 2, size, size, false, 44);
        else disabled_button("›", 656 - size, middle - size / 2, size, size, 44);
        std::time_t t = static_cast<std::time_t>(day * usage_history::day_seconds);
        std::tm parts{};
        gmtime_r(&t, &parts);
        std::string label = std::to_string(parts.tm_mday) + "/" + std::to_string(parts.tm_mon + 1);
        if (usage_day_back == 0) label = std::string(tr("今天")) + " · " + label;
        else if (usage_day_back == 1) label = std::string(tr("昨天")) + " · " + label;
        center(label, 28 + size, top_for_middle(ui, kRowSize, middle, true), 628 - 2 * size, kRowSize, 1, true);
    }

    const auto* used = usage_history::find(usage_days, day);
    const auto drained = usage_history::drain(battery_samples, day, offset);
    int awake_total = 0;
    double drain_total = 0;
    bool drain_known = false;
    for (int h = 0; h < 24; ++h) {
        if (used) awake_total += used->seconds[static_cast<std::size_t>(h)];
        drain_total += drained.percent[static_cast<std::size_t>(h)];
        drain_known = drain_known || drained.known[static_cast<std::size_t>(h)];
    }
    const auto duration = [&](int seconds) {
        const int minutes = (seconds + 30) / 60;
        // "1 gio" thay vi "1 gio 0 phut" (1.7.6).
        if (minutes >= 60 && minutes % 60 == 0) return trf("{hours} 小时", {{"hours", std::to_string(minutes / 60)}});
        if (minutes >= 60)
            return trf("{hours} 小时 {minutes} 分钟", {{"hours", std::to_string(minutes / 60)}, {"minutes", std::to_string(minutes % 60)}});
        return trf("{minutes} 分钟", {{"minutes", std::to_string(minutes)}});
    };
    text(trf("醒着：{time}", {{"time", duration(awake_total)}}), 28, 234, kRowSize, 628, 1, true);
    text(drain_known ? trf("耗电约 {percent}%", {{"percent", std::to_string(static_cast<int>(drain_total + 0.5))}})
                     : tr("耗电：暂无数据"),
         28, 290, kRowSize, 628, 3);

    // Vung chon gio: to nen xam nhat cot dang chon tren ca hai bieu do.
    if (usage_hour >= 0 && usage_hour < 24) {
        const int x0 = hour_x(usage_hour), x1 = hour_x(usage_hour + 1);
        canvas.fill_rect(x0, kAwakeTop - 4, x1 - x0, kAwakeHeight + 4, 13);
        canvas.fill_rect(x0, kDrainTop - 4, x1 - x0, kDrainHeight + 4, 13);
    }
    const auto axis = [&](int top, int height, const std::string& top_label) {
        const int bottom = top + height;
        text(top_label, 20, top - 18, kRowSize, 60, 3);
        text("0", 20, bottom - 36, kRowSize, 60, 3);
        for (int x = kHourLeft; x < kHourRight; x += 12) canvas.line(x, top, x + 5, top, 10, 1);
        canvas.line(kHourLeft, bottom, kHourRight, bottom, 1, 2);
        for (int h : {0, 6, 12, 18}) {
            const int x = hour_x(h);
            canvas.line(x, bottom, x, bottom + 8, 1, 2);
            text(std::to_string(h), x - (h ? text_width(std::to_string(h), kRowSize) / 2 : 0), bottom + 8, kRowSize, 80, 3);
        }
    };

    // Bieu do 1: phut may thuc moi gio (thang 0..60).
    text(tr("每小时醒着的分钟"), 28, kAwakeTop - 64, kRowSize, 628, 3);
    axis(kAwakeTop, kAwakeHeight, "60");
    for (int h = 0; h < 24 && used; ++h) {
        const int seconds = used->seconds[static_cast<std::size_t>(h)];
        const int height = (seconds * kAwakeHeight + 1800) / 3600;
        if (height <= 0) continue;
        const int x0 = hour_x(h) + 3, x1 = hour_x(h + 1) - 3;
        canvas.fill_rect(x0, kAwakeTop + kAwakeHeight - height, x1 - x0, height, 1);
    }

    // Bieu do 2: % pin giam moi gio; thang tu dong, toi thieu 2%.
    double top_value = 2;
    for (double v : drained.percent) top_value = std::max(top_value, v);
    const int scale = static_cast<int>(std::ceil(top_value));
    text(tr("每小时耗电 (%)"), 28, kDrainTop - 64, kRowSize, 628, 3);
    axis(kDrainTop, kDrainHeight, std::to_string(scale));
    for (int h = 0; h < 24; ++h) {
        const double value = drained.percent[static_cast<std::size_t>(h)];
        const int height = static_cast<int>(value * kDrainHeight / scale + 0.5);
        if (height <= 0) continue;
        const int x0 = hour_x(h) + 3, x1 = hour_x(h + 1) - 3;
        canvas.fill_rect(x0, kDrainTop + kDrainHeight - height, x1 - x0, height, 4);
    }

    // Cham vao cot (ca hai bieu do) de xem chi tiet gio do.
    for (int h = 0; h < 24 && h <= now_hour; ++h)
        hits.push_back({hour_x(h), kAwakeTop - 20, hour_x(h + 1) - hour_x(h), kDrainTop + kDrainHeight + 50 - (kAwakeTop - 20),
                        UsageHourBase + h});

    int y = 966;
    if (usage_hour >= 0 && usage_hour < 24) {
        const auto index = static_cast<std::size_t>(usage_hour);
        const std::string range = std::to_string(usage_hour) + "h–" + std::to_string(usage_hour + 1) + "h";
        std::string detail = range + ": " + duration(used ? used->seconds[index] : 0);
        detail += " · " + (drained.known[index] ? one_decimal(drained.percent[index]) + "%" : std::string("--%"));
        y += title_lines(detail, 28, y, 628, kRowSize, true, 2, 1);
    } else {
        y += title_lines(tr("点一根柱子看那一小时"), 28, y, 628, kRowSize, false, 2, 3);
    }
    title_lines(tr("睡眠时的耗电平均分到睡眠的各小时。"), 28, y + 14, 628, kRowSize, false, 2, 3);
}

void ReaderApp::Impl::battery_hourly_control(int id) {
    if (id == UsageDayPrev) { usage_day_back = std::min(usage_day_back + 1, usage_history::keep_days - 1); usage_hour = -1; }
    else if (id == UsageDayNext) { usage_day_back = std::max(usage_day_back - 1, 0); usage_hour = -1; }
    else if (id >= UsageHourBase && id < UsageHourBase + 24) {
        const int hour = id - UsageHourBase;
        usage_hour = usage_hour == hour ? -1 : hour;
    } else return;
    draw_battery_hourly();
    overlay();
}

}  // namespace pico_page
