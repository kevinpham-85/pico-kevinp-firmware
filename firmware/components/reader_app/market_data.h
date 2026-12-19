#pragma once

#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace pico_page::market_data {

// Goi gia tu tram Cloudflare (GET /picopage/gia, relay/market.js). Dang chu:
//   kp-gia 1
//   t 1797493560
//   VNINDEX 164863 -123 1797493500
//   HAG 13650 74 1797493500
//   XYZ !
// Gia: co phieu bang dong, chi so bang phan tram diem. Bien dong: phan tram x 100.
// Cung dinh dang nay duoc ghi ra the lam ban luu (quy tac 21): mat mang thi van
// con so cu va gio cap nhat cuoi.

inline constexpr char cache_name[] = "market-v1.txt";
inline constexpr std::size_t cache_limit = 4 * 1024;

struct Quote {
    std::string symbol;
    std::int64_t price = 0, change = 0, bar_time = 0;
};

struct Snapshot {
    std::int64_t fetched = 0;  // lan cuoi co it nhat mot ma lay duoc (giay unix)
    std::vector<Quote> quotes;
    const Quote* find(const std::string& symbol) const {
        for (const auto& quote : quotes) if (quote.symbol == symbol) return &quote;
        return nullptr;
    }
};

/** Ma DNSE cua tung o: chi so dung ten DNSE, co phieu dung chinh ma. */
inline bool is_index(const std::string& symbol) {
    return symbol == "VNINDEX" || symbol == "UPCOM" || symbol == "VN30" || symbol == "HNX" || symbol == "HNX30";
}

inline bool parse_int(const std::string& text, std::int64_t& out) {
    if (text.empty() || text.size() > 18) return false;
    std::size_t i = text[0] == '-' ? 1 : 0;
    if (i == text.size()) return false;
    for (std::size_t k = i; k < text.size(); ++k) if (text[k] < '0' || text[k] > '9') return false;
    out = std::strtoll(text.c_str(), nullptr, 10);
    return true;
}

/**
 * Doc goi gia. Tra ve false khi goi sai dang (khong phai cua tram). Ma bao
 * loi ("XYZ !") bi bo qua, de merge() giu nguyen so cu cua ma do.
 */
inline bool parse(const std::string& body, Snapshot& out) {
    out = {};
    std::istringstream lines(body);
    std::string line;
    if (!std::getline(lines, line) || line != "kp-gia 1") return false;
    if (!std::getline(lines, line) || line.size() < 3 || line.compare(0, 2, "t ") != 0 ||
        !parse_int(line.substr(2), out.fetched) || out.fetched <= 0) return false;
    while (std::getline(lines, line)) {
        if (line.empty()) continue;
        std::istringstream fields(line);
        std::string symbol, price, change, bar;
        fields >> symbol >> price;
        if (symbol.empty() || symbol.size() > 8 || price == "!") continue;
        Quote quote;
        quote.symbol = symbol;
        if (!(fields >> change >> bar) || !parse_int(price, quote.price) || !parse_int(change, quote.change) ||
            !parse_int(bar, quote.bar_time) || quote.price <= 0) continue;
        out.quotes.push_back(quote);
        if (out.quotes.size() >= 16) break;
    }
    return true;
}

/**
 * Gop goi moi vao ban dang giu. Ma nao lay duoc thi thay so moi; ma nao loi thi
 * giu so cu (quy tac 21). Gio cap nhat chi doi khi it nhat mot ma lay duoc.
 * Tra ve so ma vua lay duoc.
 */
inline int merge(Snapshot& kept, const Snapshot& fresh) {
    int updated = 0;
    for (const auto& quote : fresh.quotes) {
        bool replaced = false;
        for (auto& old : kept.quotes)
            if (old.symbol == quote.symbol) { old = quote; replaced = true; }
        if (!replaced) kept.quotes.push_back(quote);
        ++updated;
    }
    if (updated) kept.fetched = fresh.fetched;
    return updated;
}

inline std::string encode(const Snapshot& snapshot) {
    std::string out = "kp-gia 1\nt " + std::to_string(snapshot.fetched) + "\n";
    for (const auto& q : snapshot.quotes)
        out += q.symbol + " " + std::to_string(q.price) + " " + std::to_string(q.change) + " " +
               std::to_string(q.bar_time) + "\n";
    return out;
}

/** Cac ma can hoi tram, theo thu tu hien tren man hinh; khong trung lap. */
inline std::vector<std::string> wanted(bool vnindex, bool upcom, bool vn30, const std::vector<std::string>& codes) {
    std::vector<std::string> out;
    const auto add = [&](const std::string& s) {
        for (const auto& have : out) if (have == s) return;
        out.push_back(s);
    };
    if (vnindex) add("VNINDEX");
    if (upcom) add("UPCOM");
    if (vn30) add("VN30");
    for (const auto& code : codes) if (!code.empty()) add(code);
    return out;
}

}  // namespace pico_page::market_data
