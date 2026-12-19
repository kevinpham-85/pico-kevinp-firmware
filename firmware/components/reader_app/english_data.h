#pragma once

// App Tieng Anh (KevinP 1.7.0): nam nhom noi dung nhung san trong firmware.
// Thu tu nhom khop ReaderSettings::english_category_keys va chuoi english.learned.
// THEM CAU MOI THI CHI THEM O CUOI MANG: dau "da thuoc" luu theo vi tri.

#include "slang_phrases.h"

#include <cstddef>

namespace pico_page::english {

struct Category {
    const char* key;       // khoa luu trong english.categories
    const char* name;      // khoa dich (tr) cua ten nhom
    const SlangEntry* entries;
    std::size_t count;
};

extern const SlangEntry kIdioms[];
extern const std::size_t kIdiomCount;
extern const SlangEntry kFinanceWords[];
extern const std::size_t kFinanceCount;
extern const SlangEntry kAcademicWords[];
extern const std::size_t kAcademicCount;
extern const SlangEntry kPhrasalVerbs[];
extern const std::size_t kPhrasalCount;

inline constexpr std::size_t kCategoryCount = 5;
const Category& category(std::size_t index);
/** Chi so nhom theo khoa; kCategoryCount neu khong co. */
std::size_t category_index(const char* key);

}  // namespace pico_page::english
