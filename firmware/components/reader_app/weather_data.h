#pragma once

#include <array>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

namespace pico_page::weather_data {

// Goi thoi tiet tu tram (GET /picopage/thoitiet, relay/weather.js), tac gia chot
// 17/12/2026: mac dinh vi tri tu dong theo mang; khong dung thi chon trong danh
// sach. Cap nhat 1 gio mot lan tu 6h den 22h. Dang chu:
//   kp-tt 1
//   t 1797520000
//   noi Ho Chi Minh City        (chi khi tu dong)
//   nhiet 284                   (phan muoi do C) hoac "nhiet !"
//   troi 3 Nhiều mây             hoac "troi !"
//   aqi 152 Xấu                  hoac "aqi !"
// Cung dinh dang duoc ghi ra the lam ban luu (quy tac 21).

inline constexpr char cache_name[] = "weather-v1.txt";
inline constexpr std::size_t cache_limit = 2 * 1024;

struct Place {
    const char* key;
    const char* name;
    const char* latitude;
    const char* longitude;
};
/** Danh sach co san, chon khi vi tri tu dong sai. Khoa luu trong settings.toml (weather.place). */
inline constexpr std::array<Place, 12> places{{
    {"hcm", "TP. Hồ Chí Minh", "10.78", "106.70"},
    {"hanoi", "Hà Nội", "21.03", "105.85"},
    {"danang", "Đà Nẵng", "16.05", "108.22"},
    {"haiphong", "Hải Phòng", "20.86", "106.68"},
    {"cantho", "Cần Thơ", "10.03", "105.78"},
    {"hue", "Huế", "16.46", "107.59"},
    {"nhatrang", "Nha Trang", "12.24", "109.19"},
    {"dalat", "Đà Lạt", "11.94", "108.44"},
    {"vungtau", "Vũng Tàu", "10.35", "107.08"},
    {"quynhon", "Quy Nhơn", "13.78", "109.22"},
    {"bienhoa", "Biên Hòa", "10.95", "106.82"},
    {"thudaumot", "Thủ Dầu Một", "10.98", "106.65"},
}};
inline const Place* find_place(const std::string& key) {
    for (const auto& place : places) if (key == place.key) return &place;
    return nullptr;  // "auto" hoac khoa la: dung vi tri tu dong
}
/** Phan truy van gui tram: "vt=auto" hoac "vd=..&kd=..". */
inline std::string query(const std::string& key) {
    const auto* place = find_place(key);
    return place ? std::string("vd=") + place->latitude + "&kd=" + place->longitude : std::string("vt=auto");
}

struct Snapshot {
    std::int64_t fetched = 0;
    std::string place;                 // ten noi tram doan (chi khi tu dong)
    bool has_temp = false;
    std::int64_t temp_tenths = 0;
    bool has_sky = false;
    int code = 0;
    std::string sky;
    bool has_aqi = false;
    int aqi = 0;
    std::string level;
};

inline bool parse_int(const std::string& text, std::int64_t& out) {
    if (text.empty() || text.size() > 12) return false;
    std::size_t i = text[0] == '-' ? 1 : 0;
    if (i == text.size()) return false;
    for (std::size_t k = i; k < text.size(); ++k) if (text[k] < '0' || text[k] > '9') return false;
    out = std::strtoll(text.c_str(), nullptr, 10);
    return true;
}

/** Doc goi; false neu khong phai goi cua tram. Phan "!" de trong de merge() giu so cu. */
inline bool parse(const std::string& body, Snapshot& out) {
    out = {};
    std::istringstream lines(body);
    std::string line;
    if (!std::getline(lines, line) || line != "kp-tt 1") return false;
    if (!std::getline(lines, line) || line.compare(0, 2, "t ") != 0 || !parse_int(line.substr(2), out.fetched) ||
        out.fetched <= 0) return false;
    while (std::getline(lines, line)) {
        const auto space = line.find(' ');
        if (space == std::string::npos) continue;
        const std::string name = line.substr(0, space), rest = line.substr(space + 1);
        if (rest == "!" || rest.empty()) continue;
        if (name == "noi") out.place = rest.substr(0, 60);
        else if (name == "nhiet") out.has_temp = parse_int(rest, out.temp_tenths) && out.temp_tenths > -600 && out.temp_tenths < 700;
        else if (name == "troi" || name == "aqi") {
            const auto gap = rest.find(' ');
            std::int64_t number = 0;
            if (gap == std::string::npos || !parse_int(rest.substr(0, gap), number)) continue;
            const std::string words = rest.substr(gap + 1, 40);
            if (name == "troi") { out.has_sky = true; out.code = static_cast<int>(number); out.sky = words; }
            else if (number >= 0 && number < 1000) { out.has_aqi = true; out.aqi = static_cast<int>(number); out.level = words; }
        }
    }
    return true;
}

/**
 * Gop goi moi: phan nao lay duoc thi thay, phan nao loi thi giu so cu (quy tac 21).
 * Gio cap nhat chi doi khi it nhat nhiet do hoac troi lay duoc. Tra ve true neu co gi moi.
 */
inline bool merge(Snapshot& kept, const Snapshot& fresh) {
    const bool any = fresh.has_temp || fresh.has_sky;
    if (fresh.has_temp) { kept.has_temp = true; kept.temp_tenths = fresh.temp_tenths; }
    if (fresh.has_sky) { kept.has_sky = true; kept.code = fresh.code; kept.sky = fresh.sky; }
    if (fresh.has_aqi) { kept.has_aqi = true; kept.aqi = fresh.aqi; kept.level = fresh.level; }
    if (!fresh.place.empty()) kept.place = fresh.place;
    if (any) kept.fetched = fresh.fetched;
    return any || fresh.has_aqi;
}

inline std::string encode(const Snapshot& s) {
    std::string out = "kp-tt 1\nt " + std::to_string(s.fetched) + "\n";
    if (!s.place.empty()) out += "noi " + s.place + "\n";
    out += s.has_temp ? "nhiet " + std::to_string(s.temp_tenths) + "\n" : "nhiet !\n";
    out += s.has_sky ? "troi " + std::to_string(s.code) + " " + s.sky + "\n" : "troi !\n";
    out += s.has_aqi ? "aqi " + std::to_string(s.aqi) + " " + s.level + "\n" : "aqi !\n";
    return out;
}

/** "28°C": lam tron toi do nguyen, lam tron nua ra xa 0. */
inline std::string temperature(std::int64_t tenths) {
    const std::int64_t whole = tenths >= 0 ? (tenths + 5) / 10 : -((-tenths + 5) / 10);
    return std::to_string(whole) + "°C";
}

// Lich: moi gio dung (hh:00) tu 6:00 den 22:00 gio dia phuong, moi ngay.
inline constexpr int kFirstHour = 6, kLastHour = 22;
/** Lan cap nhat gan nhat da toi (<= local_seconds), giay dia phuong. */
inline std::int64_t last_slot(std::int64_t local_seconds) {
    constexpr std::int64_t day = 86400;
    const std::int64_t start = (local_seconds >= 0 ? local_seconds / day : (local_seconds - day + 1) / day) * day;
    const int hour = static_cast<int>((local_seconds - start) / 3600);
    if (hour < kFirstHour) return start - day + kLastHour * 3600;
    return start + (hour > kLastHour ? kLastHour : hour) * 3600;
}

}  // namespace pico_page::weather_data
