#pragma once

// App Tieng Anh (KevinP 1.7.0): logic thuan, khong dung man hinh, kiem rieng duoc.
//
// 1. O gio: chia khung [start_hour:00, end_hour:00] theo nhip (30/60/120 phut,
//    hoac 1440 = moi ngay mot cau). Ngoai khung giu cau cua o cuoi cung trong
//    ngay (truoc gio bat dau thi lay o cuoi cua hom truoc). Tinh thang tu dong ho
//    nen may tat bao lau roi bat lai cung ra dung cau.
// 2. Chon cau: gop cac nhom dang bat thanh mot "kho", tron bang buoc nhay nguyen
//    to cung nhau voi kich thuoc kho de cac nhom xen ke nhau.
// 3. Cau da thuoc van hien nhung thua hon: chia thanh 4 vong; cau chua thuoc co
//    mat o ca 4 vong, moi cau da thuoc chi co mat o 1 trong 4 vong (theo thu tu
//    cua no trong danh sach da thuoc). Vay cau da thuoc hien it hon khoang 4 lan.
// 4. Danh dau da thuoc luu thanh chuoi hex: ky tu thu k giu bit cua muc 4k..4k+3.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pico_page::english_rotation {

inline constexpr std::int64_t seconds_per_day = 86400;
inline constexpr int learned_rounds = 4;

inline std::int64_t floor_div(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

/** So o trong mot ngay. Nhip 1440 (hoac lon hon ca khung) thi 1 o. */
inline int slots_per_day(int start_hour, int end_hour, int interval_minutes) {
    if (interval_minutes <= 0 || end_hour <= start_hour) return 1;
    if (interval_minutes >= 1440) return 1;
    return (end_hour - start_hour) * 60 / interval_minutes + 1;
}

/** O gio tuyet doi tu gio dia phuong (giay ke tu 1970 theo mui gio cua may). */
inline std::int64_t slot(std::int64_t local_seconds, int start_hour, int end_hour, int interval_minutes) {
    const int per_day = slots_per_day(start_hour, end_hour, interval_minutes);
    std::int64_t day = floor_div(local_seconds, seconds_per_day);
    const int minute = static_cast<int>((local_seconds - day * seconds_per_day) / 60);
    int index = per_day - 1;
    if (minute < start_hour * 60) --day;  // truoc gio bat dau: giu o cuoi cua hom truoc
    else if (per_day > 1) {
        const int offset = (minute - start_hour * 60) / interval_minutes;
        if (offset < per_day) index = offset;
    }
    return day * per_day + index;
}

inline bool learned(const std::string& hex, std::size_t index) {
    const std::size_t at = index / 4;
    if (at >= hex.size()) return false;
    const char c = hex[at];
    const int nibble = c >= 'a' ? c - 'a' + 10 : c - '0';
    return (nibble >> (index % 4)) & 1;
}

inline void set_learned(std::string& hex, std::size_t index, bool on) {
    const std::size_t at = index / 4;
    if (at >= hex.size()) {
        if (!on) return;
        hex.resize(at + 1, '0');
    }
    char& c = hex[at];
    int nibble = c >= 'a' ? c - 'a' + 10 : c - '0';
    if (on) nibble |= 1 << (index % 4);
    else nibble &= ~(1 << (index % 4));
    c = static_cast<char>(nibble < 10 ? '0' + nibble : 'a' + nibble - 10);
    while (!hex.empty() && hex.back() == '0') hex.pop_back();  // gon chuoi luu
}

inline std::size_t count_learned(const std::string& hex, std::size_t total) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < total; ++i) count += learned(hex, i) ? 1 : 0;
    return count;
}

struct Id {
    std::size_t category = 0;  // chi so nhom (0..4)
    std::size_t index = 0;     // chi so muc trong nhom
};

struct Pool {
    std::size_t category;
    std::size_t count;
    const std::string* learned_hex;  // co the null = chua thuoc cau nao
};

inline std::size_t gcd(std::size_t a, std::size_t b) {
    while (b) { const std::size_t t = a % b; a = b; b = t; }
    return a;
}

/** Buoc tron: so gan 0,618 x N va nguyen to cung nhau voi N. */
inline std::size_t mix_step(std::size_t total) {
    if (total <= 2) return 1;
    std::size_t step = total * 618 / 1000;
    if (step == 0) step = 1;
    while (gcd(step, total) != 1) ++step;
    return step % total ? step % total : 1;
}

/** Chon muc cho o gio `at`. pools rong thi tra ve {0, 0}. */
inline Id pick(std::int64_t at, const std::vector<Pool>& pools) {
    std::size_t total = 0;
    for (const auto& pool : pools) total += pool.count;
    if (!total) return {};
    const std::size_t step = mix_step(total);
    const auto id_at = [&](std::size_t position) {
        std::size_t k = static_cast<std::size_t>((static_cast<unsigned long long>(position) * step) % total);
        for (const auto& pool : pools) {
            if (k < pool.count) return Id{pool.category, k};
            k -= pool.count;
        }
        return Id{};
    };
    const auto is_learned = [&](const Id& id) {
        for (const auto& pool : pools)
            if (pool.category == id.category) return pool.learned_hex && learned(*pool.learned_hex, id.index);
        return false;
    };
    // Kich thuoc tung vong: tat ca cau chua thuoc + cau da thuoc co hang % 4 == vong.
    std::size_t sizes[learned_rounds] = {};
    std::size_t learned_rank = 0;
    for (std::size_t p = 0; p < total; ++p) {
        if (is_learned(id_at(p))) ++sizes[learned_rank++ % learned_rounds];
        else for (auto& size : sizes) ++size;
    }
    std::size_t period = 0;
    for (const auto size : sizes) period += size;
    std::int64_t remainder = at % static_cast<std::int64_t>(period);
    if (remainder < 0) remainder += static_cast<std::int64_t>(period);
    auto wanted = static_cast<std::size_t>(remainder);
    int round = 0;
    while (round < learned_rounds && wanted >= sizes[round]) wanted -= sizes[round++];
    learned_rank = 0;
    for (std::size_t p = 0; p < total; ++p) {
        const Id id = id_at(p);
        const bool eligible = is_learned(id) ? (learned_rank++ % learned_rounds) == static_cast<std::size_t>(round) : true;
        if (!eligible) continue;
        if (wanted == 0) return id;
        --wanted;
    }
    return id_at(0);
}

}  // namespace pico_page::english_rotation
