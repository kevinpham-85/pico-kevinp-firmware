#pragma once

#include <cstdint>
#include <string>

namespace pico_page::market_format {

// Cach viet so cho vung 3, tac gia chot 17/12/2026: gia co phieu tinh bang
// NGHIN DONG, dau phay thap phan kieu Viet Nam, LUON mot chu so thap phan.
// Chi so giu hai chu so thap phan (index_points).
// Bien dong luon lam tron 1 chu so thap phan: -14,85% -> "-14,9%".

inline std::string group_thousands(std::int64_t whole) {
    std::string digits = std::to_string(whole), out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i && (digits.size() - i) % 3 == 0) out += '.';
        out += digits[i];
    }
    return out;
}

/**
 * dong: gia bang dong (so nguyen duong). Tra ve gia bang nghin dong, LUON mot chu
 * so thap phan (tac gia chot 17/12/2026), lam tron nua len:
 *   62.400 -> "62,4"   13.650 -> "13,7"   28.950 -> "29,0"   230.000 -> "230,0"
 * Doi lai cot gia thang hang, nhung gia duoi 50.000 dong co the hien so khong
 * phai muc gia khop that (buoc gia 10/50 dong).
 */
inline std::string price_thousands(std::int64_t dong) {
    if (dong < 0) dong = 0;
    const std::int64_t tenths = (dong + 50) / 100;  // so phan muoi nghin dong
    return group_thousands(tenths / 10) + "," + std::to_string(tenths % 10);
}

/** hundredths: chi so tinh bang phan tram diem (164863 -> "1.648,63"). */
inline std::string index_points(std::int64_t hundredths) {
    if (hundredths < 0) hundredths = 0;
    const std::int64_t frac = hundredths % 100;
    return group_thousands(hundredths / 100) + "," + (frac < 10 ? "0" : "") + std::to_string(frac);
}

/** hundredths: bien dong tinh bang phan tram nhan 100 (vd -1485 = -14,85%). */
inline std::string change_percent(std::int64_t hundredths) {
    const bool negative = hundredths < 0;
    const std::int64_t magnitude = negative ? -hundredths : hundredths;
    const std::int64_t tenths = (magnitude + 5) / 10;              // lam tron ra xa 0
    const char* sign = tenths == 0 ? "" : negative ? "-" : "+";
    return std::string(sign) + std::to_string(tenths / 10) + "," + std::to_string(tenths % 10) + "%";
}

/**
 * Chieu bien dong sau khi lam tron 1 chu so thap phan: 1 tang, -1 giam, 0 dung gia.
 * Lam tron truoc roi moi xet chieu, de "-0,04%" (hien 0,0%) khong bi ve mui ten.
 */
inline int change_direction(std::int64_t hundredths) {
    const std::int64_t magnitude = hundredths < 0 ? -hundredths : hundredths;
    if ((magnitude + 5) / 10 == 0) return 0;
    return hundredths > 0 ? 1 : -1;
}

/** Bien dong khong dau, de ve kem mui ten tam giac (17/12): -1485 -> "14,9%". */
inline std::string change_magnitude(std::int64_t hundredths) {
    const std::int64_t magnitude = hundredths < 0 ? -hundredths : hundredths;
    const std::int64_t tenths = (magnitude + 5) / 10;
    return std::to_string(tenths / 10) + "," + std::to_string(tenths % 10) + "%";
}

}  // namespace pico_page::market_format
