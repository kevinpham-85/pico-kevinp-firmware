#include "english_data.h"

#include <cstring>

namespace pico_page::english {

const Category& category(std::size_t index) {
    // Ten nhom la khoa dich tieng Trung (quy uoc cua Pico Page), dich o locales/*.json.
    static const Category categories[kCategoryCount] = {
        {"slang", "俚语", kSlangPhrases, kSlangCount},
        {"idiom", "习语", kIdioms, kIdiomCount},
        {"finance", "金融词汇", kFinanceWords, kFinanceCount},
        {"academic", "学术词汇", kAcademicWords, kAcademicCount},
        {"phrasal", "短语动词", kPhrasalVerbs, kPhrasalCount},
    };
    return categories[index < kCategoryCount ? index : 0];
}

std::size_t category_index(const char* key) {
    for (std::size_t i = 0; i < kCategoryCount; ++i)
        if (std::strcmp(category(i).key, key) == 0) return i;
    return kCategoryCount;
}

}  // namespace pico_page::english
