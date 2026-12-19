#pragma once

#include <cstdint>

namespace pico_page::market_schedule {

// Khung cap nhat gia chung khoan, tac gia chot 17/12/2026: tu 9:16 den 14:46,
// thu Hai den thu Sau, theo gio dia phuong. Moi lan cap nhat nam tren luoi
// 9:16 + k x nhip; lan 14:46 luon co mat du nhip co chia het hay khong, de
// khong bao gio bo lo gia dong cua. Ngay le chua tinh.
constexpr int kOpenMinute = 9 * 60 + 16;
constexpr int kCloseMinute = 14 * 60 + 46;
constexpr std::int64_t kSecondsPerDay = 86400;

/** Thu trong tuan theo gio dia phuong: 0 Chu nhat ... 6 thu Bay. 1/1/1970 la thu Nam. */
constexpr int weekday(std::int64_t local_seconds) {
    const std::int64_t day = local_seconds >= 0 ? local_seconds / kSecondsPerDay
                                                : (local_seconds - kSecondsPerDay + 1) / kSecondsPerDay;
    return static_cast<int>(((day + 4) % 7 + 7) % 7);
}

constexpr bool trading_day(std::int64_t local_seconds) {
    const int w = weekday(local_seconds);
    return w >= 1 && w <= 5;
}

/**
 * Lan cap nhat ke tiep, tinh bang giay dia phuong, nghiem ngat sau local_seconds.
 * interval_minutes <= 0 duoc coi nhu 15.
 */
constexpr std::int64_t next_refresh(std::int64_t local_seconds, int interval_minutes) {
    const int step = interval_minutes > 0 ? interval_minutes : 15;
    std::int64_t day_start = (local_seconds >= 0 ? local_seconds / kSecondsPerDay
                                                 : (local_seconds - kSecondsPerDay + 1) / kSecondsPerDay) * kSecondsPerDay;
    for (int guard = 0; guard < 8; ++guard, day_start += kSecondsPerDay) {
        if (!trading_day(day_start)) continue;
        for (int minute = kOpenMinute; minute <= kCloseMinute; minute += step) {
            const std::int64_t at = day_start + static_cast<std::int64_t>(minute) * 60;
            if (at > local_seconds) return at;
        }
        const std::int64_t close = day_start + static_cast<std::int64_t>(kCloseMinute) * 60;
        if (close > local_seconds) return close;
    }
    return local_seconds + kSecondsPerDay;  // khong bao gio toi day
}

/**
 * Lan cap nhat gan nhat da toi (<= local_seconds), tinh bang giay dia phuong;
 * 0 khi trong 8 ngay qua khong co lan nao. Dung de biet so dang giu da cu chua.
 */
constexpr std::int64_t last_refresh(std::int64_t local_seconds, int interval_minutes) {
    const int step = interval_minutes > 0 ? interval_minutes : 15;
    std::int64_t day_start = (local_seconds >= 0 ? local_seconds / kSecondsPerDay
                                                 : (local_seconds - kSecondsPerDay + 1) / kSecondsPerDay) * kSecondsPerDay;
    for (int guard = 0; guard < 9; ++guard, day_start -= kSecondsPerDay) {
        if (!trading_day(day_start)) continue;
        std::int64_t best = 0;
        for (int minute = kOpenMinute; minute <= kCloseMinute; minute += step) {
            const std::int64_t at = day_start + static_cast<std::int64_t>(minute) * 60;
            if (at <= local_seconds) best = at;
        }
        const std::int64_t close = day_start + static_cast<std::int64_t>(kCloseMinute) * 60;
        if (close <= local_seconds) best = close;
        if (best) return best;
    }
    return 0;
}

/** So lan cap nhat trong mot ngay giao dich voi nhip da cho. */
constexpr int refreshes_per_day(int interval_minutes) {
    const int step = interval_minutes > 0 ? interval_minutes : 15;
    int count = 0, last = 0;
    for (int minute = kOpenMinute; minute <= kCloseMinute; minute += step) { ++count; last = minute; }
    return last == kCloseMinute ? count : count + 1;
}

}  // namespace pico_page::market_schedule
