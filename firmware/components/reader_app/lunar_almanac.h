#pragma once

// Lich am duong Viet Nam (KevinP 1.7.3): am lich, can chi, tiet khi, ngay va gio
// hoang dao, truc, ngay ky, ngay le. Chay offline hoan toan, khong can bang tra.
//
// Am lich: thuat toan thien van cua Ho Ngoc Duc (mui gio +7), chuyen tu
// app_home.cpp sang day de dung chung voi man Lich.
//
// Hoang dao, truc, ngay ky la quy tac co dinh theo can chi. Viec nen lam/nen
// tranh theo truc lay theo lich van nien pho bien; cac cuon lich khac nhau o
// phan nay nen man hinh ghi ro la tham khao.

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace pico_page::lunar {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTimezone = 7.0;

inline long julian_day(int day, int month, int year) {
    const long a = (14 - month) / 12;
    const long y = year + 4800 - a;
    const long m = month + 12 * a - 3;
    long jd = day + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
    if (jd < 2299161) jd = day + (153 * m + 2) / 5 + 365 * y + y / 4 - 32083;
    return jd;
}

struct SolarDate {
    int day = 1, month = 1, year = 1970;
};

inline SolarDate from_julian_day(long jd) {
    // Lich Gregory (jd >= 2299161).
    const long a = jd + 32044;
    const long b = (4 * a + 3) / 146097;
    const long c = a - b * 146097 / 4;
    const long d = (4 * c + 3) / 1461;
    const long e = c - 1461 * d / 4;
    const long m = (5 * e + 2) / 153;
    SolarDate out;
    out.day = static_cast<int>(e - (153 * m + 2) / 5 + 1);
    out.month = static_cast<int>(m + 3 - 12 * (m / 10));
    out.year = static_cast<int>(b * 100 + d - 4800 + m / 10);
    return out;
}

inline double new_moon(long k) {
    const double T = static_cast<double>(k) / 1236.85;
    const double T2 = T * T, T3 = T2 * T, dr = kPi / 180.0;
    double jd1 = 2415020.75933 + 29.53058868 * static_cast<double>(k) + 0.0001178 * T2 - 0.000000155 * T3;
    jd1 += 0.00033 * std::sin((166.56 + 132.87 * T - 0.009173 * T2) * dr);
    const double M = 359.2242 + 29.10535608 * static_cast<double>(k) - 0.0000333 * T2 - 0.00000347 * T3;
    const double Mpr = 306.0253 + 385.81691806 * static_cast<double>(k) + 0.0107306 * T2 + 0.00001236 * T3;
    const double F = 21.2964 + 390.67050646 * static_cast<double>(k) - 0.0016528 * T2 - 0.00000239 * T3;
    double c1 = (0.1734 - 0.000393 * T) * std::sin(M * dr) + 0.0021 * std::sin(2 * dr * M);
    c1 -= 0.4068 * std::sin(Mpr * dr) + 0.0161 * std::sin(dr * 2 * Mpr);
    c1 -= 0.0004 * std::sin(dr * 3 * Mpr);
    c1 += 0.0104 * std::sin(dr * 2 * F) - 0.0051 * std::sin(dr * (M + Mpr));
    c1 -= 0.0074 * std::sin(dr * (M - Mpr)) + 0.0004 * std::sin(dr * (2 * F + M));
    c1 -= 0.0004 * std::sin(dr * (2 * F - M)) - 0.0006 * std::sin(dr * (2 * F + Mpr));
    c1 += 0.0010 * std::sin(dr * (2 * F - Mpr)) + 0.0005 * std::sin(dr * (2 * Mpr + M));
    const double deltat = T < -11
        ? 0.001 + 0.000839 * T + 0.0002261 * T2 - 0.00000845 * T3 - 0.000000081 * T * T3
        : -0.000278 + 0.000265 * T + 0.000262 * T2;
    return jd1 + c1 - deltat;
}

inline long new_moon_day(long k) {
    return static_cast<long>(std::floor(new_moon(k) + 0.5 + kTimezone / 24.0));
}

/** Kinh do mat troi (do, 0..360) luc 0h gio dia phuong cua ngay jdn. */
inline double sun_longitude_degrees(long jdn) {
    const double T = (static_cast<double>(jdn) - 2451545.5 - kTimezone / 24.0) / 36525.0;
    const double T2 = T * T, dr = kPi / 180.0;
    const double M = 357.52910 + 35999.05030 * T - 0.0001559 * T2 - 0.00000048 * T * T2;
    const double L0 = 280.46645 + 36000.76983 * T + 0.0003032 * T2;
    double dl = (1.914600 - 0.004817 * T - 0.000014 * T2) * std::sin(dr * M);
    dl += (0.019993 - 0.000101 * T) * std::sin(dr * 2 * M) + 0.000290 * std::sin(dr * 3 * M);
    double l = L0 + dl;
    l -= 360.0 * std::floor(l / 360.0);
    return l;
}

/** Trung khi (0..11), nhu ham SunLongitude cua Ho Ngoc Duc. */
inline int sun_longitude(long jdn) {
    return static_cast<int>(std::floor(sun_longitude_degrees(jdn) / 30.0));
}

inline long lunar_month_eleven(int year) {
    const long off = julian_day(31, 12, year) - 2415021;
    const long k = static_cast<long>(std::floor(static_cast<double>(off) / 29.530588853));
    long nm = new_moon_day(k);
    if (sun_longitude(nm) >= 9) nm = new_moon_day(k - 1);
    return nm;
}

inline int leap_month_offset(long a11) {
    const long k = static_cast<long>(std::floor((static_cast<double>(a11) - 2415021.076998695) / 29.530588853 + 0.5));
    int i = 1, last = 0;
    int arc = sun_longitude(new_moon_day(k + 1));
    do {
        last = arc;
        ++i;
        arc = sun_longitude(new_moon_day(k + i));
    } while (arc != last && i < 14);
    return i - 1;
}

struct LunarDate {
    int day = 1, month = 1, year = 1900;
    bool leap = false;
};

inline LunarDate to_lunar(int day, int month, int year) {
    LunarDate out;
    const long day_number = julian_day(day, month, year);
    const long k = static_cast<long>(std::floor((static_cast<double>(day_number) - 2415021.076998695) / 29.530588853));
    long month_start = new_moon_day(k + 1);
    if (month_start > day_number) month_start = new_moon_day(k);
    long a11 = lunar_month_eleven(year);
    long b11 = a11;
    int lunar_year;
    if (a11 >= month_start) {
        lunar_year = year;
        a11 = lunar_month_eleven(year - 1);
    } else {
        lunar_year = year + 1;
        b11 = lunar_month_eleven(year + 1);
    }
    out.day = static_cast<int>(day_number - month_start + 1);
    const int diff = static_cast<int>((month_start - a11) / 29);
    int lunar_month = diff + 11;
    if (b11 - a11 > 365) {
        const int leap = leap_month_offset(a11);
        if (diff >= leap) {
            lunar_month = diff + 10;
            if (diff == leap) out.leap = true;
        }
    }
    if (lunar_month > 12) lunar_month -= 12;
    if (lunar_month >= 11 && diff < 4) --lunar_year;
    out.month = lunar_month;
    out.year = lunar_year;
    return out;
}

// ---------------------------------------------------------------------------
// Can chi.
// ---------------------------------------------------------------------------
inline constexpr std::array<const char*, 10> kCan{"Giáp", "Ất", "Bính", "Đinh", "Mậu",
                                                  "Kỷ", "Canh", "Tân", "Nhâm", "Quý"};
inline constexpr std::array<const char*, 12> kChi{"Tý", "Sửu", "Dần", "Mão", "Thìn", "Tỵ",
                                                  "Ngọ", "Mùi", "Thân", "Dậu", "Tuất", "Hợi"};

inline int mod(long value, int base) { return static_cast<int>(((value % base) + base) % base); }

inline std::string pair_name(int can, int chi) {
    return std::string(kCan[static_cast<std::size_t>(can)]) + " " + kChi[static_cast<std::size_t>(chi)];
}
inline std::string year_name(int lunar_year) { return pair_name(mod(lunar_year + 6, 10), mod(lunar_year + 8, 12)); }
inline int day_can(long jd) { return mod(jd + 9, 10); }
inline int day_chi(long jd) { return mod(jd + 1, 12); }
inline std::string day_name(long jd) { return pair_name(day_can(jd), day_chi(jd)); }
inline std::string month_name(int lunar_month, int lunar_year) {
    return pair_name(mod(static_cast<long>(lunar_year) * 12 + lunar_month + 3, 10), mod(lunar_month + 1, 12));
}

// ---------------------------------------------------------------------------
// Tiet khi: 24 tiet, moi tiet 15 do kinh do mat troi, bat dau tu Xuan phan (0 do).
// Tiet cua mot ngay = tiet tai cuoi ngay do (0h hom sau); ngay ma tiet doi la
// ngay bat dau tiet.
// ---------------------------------------------------------------------------
inline constexpr std::array<const char*, 24> kTerms{
    "Xuân phân", "Thanh minh", "Cốc vũ",   "Lập hạ",    "Tiểu mãn",  "Mang chủng",
    "Hạ chí",    "Tiểu thử",   "Đại thử",  "Lập thu",   "Xử thử",    "Bạch lộ",
    "Thu phân",  "Hàn lộ",     "Sương giáng", "Lập đông", "Tiểu tuyết", "Đại tuyết",
    "Đông chí",  "Tiểu hàn",   "Đại hàn",  "Lập xuân",  "Vũ thủy",   "Kinh trập"};

inline int term_index(long jd) { return static_cast<int>(std::floor(sun_longitude_degrees(jd + 1) / 15.0)) % 24; }
inline bool term_starts(long jd) { return term_index(jd) != term_index(jd - 1); }

/** Chi cua thang theo tiet (Lap xuan mo thang Dan), dung de tinh truc. */
inline int solar_month_chi(long jd) {
    const double l = sun_longitude_degrees(jd + 1);
    double from_spring = l - 315.0;
    from_spring -= 360.0 * std::floor(from_spring / 360.0);
    return mod(2 + static_cast<int>(std::floor(from_spring / 30.0)), 12);
}

// ---------------------------------------------------------------------------
// 12 than (hoang dao / hac dao), dung cho ca ngay va gio.
// ---------------------------------------------------------------------------
inline constexpr std::array<const char*, 12> kSpirits{
    "Thanh Long", "Minh Đường", "Thiên Hình", "Chu Tước", "Kim Quỹ", "Kim Đường",
    "Bạch Hổ",    "Ngọc Đường", "Thiên Lao",  "Huyền Vũ", "Tư Mệnh", "Câu Trận"};
inline constexpr bool spirit_good(int index) {
    return index == 0 || index == 1 || index == 4 || index == 5 || index == 7 || index == 10;
}

/** Than cua ngay theo thang am (thang nhuan tinh nhu thang thuong). */
inline int day_spirit(long jd, int lunar_month) {
    const int start = ((lunar_month - 1) % 6) * 2;  // Thang 1,7 bat dau tu Ty; 2,8 tu Dan...
    return mod(day_chi(jd) - start, 12);
}

/** Cac gio hoang dao (chi 0..11) cua ngay, theo thu tu Ty -> Hoi. */
inline std::vector<int> good_hours(long jd) {
    const int start = (8 + (day_chi(jd) % 6) * 2) % 12;  // Ty/Ngo bat dau tu Than...
    std::vector<int> hours;
    for (int chi = 0; chi < 12; ++chi)
        if (spirit_good(mod(chi - start, 12))) hours.push_back(chi);
    return hours;
}

/** "Tý 23–1", "Sửu 1–3"... */
inline std::string hour_label(int chi) {
    const int from = mod(2 * chi - 1, 24), to = (2 * chi + 1) % 24;
    return std::string(kChi[static_cast<std::size_t>(chi)]) + " " + std::to_string(from) + "–" + std::to_string(to);
}

// ---------------------------------------------------------------------------
// 12 truc va viec nen lam / nen tranh (ban gon).
// ---------------------------------------------------------------------------
inline constexpr std::array<const char*, 12> kOfficers{
    "Kiến", "Trừ", "Mãn", "Bình", "Định", "Chấp", "Phá", "Nguy", "Thành", "Thu", "Khai", "Bế"};

struct Advice {
    const char* good;
    const char* avoid;
};
inline constexpr std::array<Advice, 12> kOfficerAdvice{{
    {"xuất hành, cầu tài, nhậm chức", "động thổ, đào giếng"},
    {"chữa bệnh, cúng giải hạn, dọn dẹp", "cưới hỏi, đi xa"},
    {"cầu tài, cúng tế, mở kho", "kiện tụng, nhậm chức"},
    {"sửa nhà, làm đường, giao dịch nhỏ", "đào móng, khai mương"},
    {"cưới hỏi, ký kết, mua bán", "kiện tụng, đi xa"},
    {"xây dựng, trồng cây, tuyển người", "chuyển nhà, xuất hành, mở kho"},
    {"phá dỡ nhà cũ, chữa bệnh", "cưới hỏi, khai trương, ký kết"},
    {"cúng bái, việc nhỏ trong nhà", "việc lớn, đi xa, leo cao"},
    {"khai trương, cưới hỏi, nhập trạch, ký kết", "kiện tụng"},
    {"thu nợ, nhập hàng, mua sắm", "khai trương, an táng, đi xa"},
    {"khai trương, động thổ, nhập học, nhậm chức", "an táng"},
    {"đắp đê, lấp hố, an táng", "khai trương, đi xa, chữa mắt"},
}};

inline int officer(long jd) { return mod(day_chi(jd) - solar_month_chi(jd), 12); }

/** Ngay ky theo ngay am: Tam nuong (3, 7, 13, 18, 22, 27), Nguyet ky (5, 14, 23). */
inline const char* taboo(int lunar_day) {
    switch (lunar_day) {
    case 3: case 7: case 13: case 18: case 22: case 27: return "Tam nương";
    case 5: case 14: case 23: return "Nguyệt kỵ";
    default: return nullptr;
    }
}

// ---------------------------------------------------------------------------
// Ngay le va ngay rieng cua nguoi dung.
// ---------------------------------------------------------------------------
struct Event {
    bool lunar = false;
    int day = 0, month = 0;
    std::string name;
};

inline const std::vector<Event>& holidays() {
    static const std::vector<Event> list{
        {false, 1, 1, "Tết Dương lịch"},       {false, 14, 2, "Lễ Tình nhân"},
        {false, 8, 3, "Quốc tế Phụ nữ"},       {false, 30, 4, "Giải phóng miền Nam"},
        {false, 1, 5, "Quốc tế Lao động"},     {false, 1, 6, "Quốc tế Thiếu nhi"},
        {false, 2, 9, "Quốc khánh"},           {false, 20, 10, "Phụ nữ Việt Nam"},
        {false, 20, 11, "Nhà giáo Việt Nam"},  {false, 22, 12, "Quân đội Nhân dân"},
        {false, 24, 12, "Đêm Giáng sinh"},     {false, 25, 12, "Giáng sinh"},
        {true, 1, 1, "Tết Nguyên đán"},        {true, 2, 1, "Mùng 2 Tết"},
        {true, 3, 1, "Mùng 3 Tết"},            {true, 15, 1, "Rằm tháng Giêng"},
        {true, 3, 3, "Tết Hàn thực"},          {true, 10, 3, "Giỗ Tổ Hùng Vương"},
        {true, 15, 4, "Phật đản"},             {true, 5, 5, "Tết Đoan ngọ"},
        {true, 15, 7, "Vu Lan"},               {true, 15, 8, "Tết Trung thu"},
        {true, 23, 12, "Ông Công Ông Táo"},
    };
    return list;
}

/** Ngay cuoi cung cua thang 12 am (giao thua) hay khong. */
inline bool lunar_new_year_eve(long jd) {
    const auto today = from_julian_day(jd), tomorrow = from_julian_day(jd + 1);
    const auto a = to_lunar(today.day, today.month, today.year);
    const auto b = to_lunar(tomorrow.day, tomorrow.month, tomorrow.year);
    return a.month == 12 && !a.leap && b.month == 1 && b.day == 1;
}

/** Bo dau tieng Viet thuong gap de nhan "âm"/"am", "dương"/"duong". */
inline std::string fold_word(const std::string& word) {
    std::string out;
    for (std::size_t i = 0; i < word.size();) {
        const unsigned char c = static_cast<unsigned char>(word[i]);
        if (c < 0x80) { out += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); ++i; continue; }
        const std::string rest = word.substr(i);
        static const std::array<std::pair<const char*, char>, 8> map{{
            {"â", 'a'}, {"Â", 'a'}, {"ư", 'u'}, {"Ư", 'u'}, {"ơ", 'o'}, {"Ơ", 'o'}, {"đ", 'd'}, {"Đ", 'd'}}};
        bool matched = false;
        for (const auto& [from, to] : map) {
            const std::string f(from);
            if (rest.compare(0, f.size(), f) == 0) { out += to; i += f.size(); matched = true; break; }
        }
        if (!matched) { out += '?'; ++i; }
    }
    return out;
}

/**
 * Doc tep ngay rieng (PicoPage/calendar.txt), moi dong:
 *   am 12/3 Giỗ ông nội
 *   duong 5/9 Sinh nhật vợ
 * Dong bat dau bang # va dong sai thi bo qua.
 */
inline std::vector<Event> parse_events(const std::string& text, std::size_t limit = 200) {
    std::vector<Event> events;
    std::size_t start = 0;
    while (start <= text.size() && events.size() < limit) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF && static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) line.erase(0, 3);
        std::size_t p = line.find_first_not_of(" \t");
        if (p == std::string::npos || line[p] == '#') { if (end == text.size()) break; continue; }
        const std::size_t kind_end = line.find_first_of(" \t", p);
        if (kind_end == std::string::npos) { if (end == text.size()) break; continue; }
        const std::string kind = fold_word(line.substr(p, kind_end - p));
        Event event;
        if (kind == "am" || kind == "lunar") event.lunar = true;
        else if (kind == "duong" || kind == "solar") event.lunar = false;
        else { if (end == text.size()) break; continue; }
        p = line.find_first_not_of(" \t", kind_end);
        if (p == std::string::npos) { if (end == text.size()) break; continue; }
        const std::size_t date_end = line.find_first_of(" \t", p);
        const std::string date = line.substr(p, date_end == std::string::npos ? std::string::npos : date_end - p);
        const std::size_t slash = date.find('/');
        bool ok = slash != std::string::npos && slash > 0 && slash + 1 < date.size() && date.size() <= 5;
        int day = 0, month = 0;
        for (std::size_t i = 0; ok && i < date.size(); ++i) {
            if (i == slash) continue;
            if (date[i] < '0' || date[i] > '9') ok = false;
        }
        if (ok) {
            day = std::stoi(date.substr(0, slash));
            month = std::stoi(date.substr(slash + 1));
            ok = day >= 1 && day <= (event.lunar ? 30 : 31) && month >= 1 && month <= 12;
        }
        std::string name = date_end == std::string::npos ? std::string() : line.substr(date_end);
        const std::size_t ns = name.find_first_not_of(" \t");
        name = ns == std::string::npos ? std::string() : name.substr(ns);
        while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
        if (ok && !name.empty()) {
            event.day = day;
            event.month = month;
            event.name = name.substr(0, 120);
            events.push_back(event);
        }
        if (end == text.size()) break;
    }
    return events;
}

/** Ten cac su kien roi vao ngay jd (le truoc, ngay rieng sau). */
inline std::vector<std::string> events_on(long jd, const std::vector<Event>& personal) {
    const auto solar = from_julian_day(jd);
    const auto lunar = to_lunar(solar.day, solar.month, solar.year);
    std::vector<std::string> names;
    // Thang am thieu (29 ngay) thi ngay rieng ghi "30" duoc tinh vao ngay 29.
    const auto next = from_julian_day(jd + 1);
    const bool short_month_end = lunar.day == 29 && to_lunar(next.day, next.month, next.year).day == 1;
    const auto match = [&](const Event& e) {
        if (e.lunar)
            return !lunar.leap && e.month == lunar.month && (e.day == lunar.day || (e.day == 30 && short_month_end));
        return e.day == solar.day && e.month == solar.month;
    };
    for (const auto& e : holidays())
        if (match(e)) names.push_back(e.name);
    if (lunar_new_year_eve(jd)) names.push_back("Giao thừa");
    for (const auto& e : personal)
        if (match(e)) names.push_back(e.name);
    return names;
}

}  // namespace pico_page::lunar
