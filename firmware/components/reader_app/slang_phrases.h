#pragma once

#include <cstddef>

namespace pico_page {

/**
 * Mot cau tieng long My cho vung 2 cua man hinh chinh.
 * phrase  : cau tieng Anh, ve dam o dong tren cung
 * meaning : nghia tieng Viet
 * example : mot cau vi du tieng Anh, chu xam o duoi
 */
struct SlangEntry {
    const char* phrase;
    const char* meaning;
    const char* example;
};

extern const SlangEntry kSlangPhrases[];
extern const std::size_t kSlangCount;

}  // namespace pico_page
