#include "creatures/Names.hpp"

#include <string_view>

namespace {
constexpr std::string_view kConsonants = "bdjklmnrstvz", kVowels = "aeiou";
constexpr std::string_view kMale[] = {"ren", "dan", "mir", "ko", "tor", "vin", "los", "rik"};
constexpr std::string_view kFemale[] = {"na", "lia", "ra", "mi", "sa", "ya", "ne", "tia"};
constexpr std::string_view kFamily[] = {"nar", "vel", "dor", "mont", "ric", "san", "len", "berg", "win", "tal"};

template <size_t N>
std::string_view oneOf(const std::string_view (&list)[N], Random& random) {
    return list[size_t(random.integer(0, int(N) - 1))];
}
}  // namespace

// Two syllables in a row never start with the same letter: no "Kaka".
std::string Names::syllables(int count) {
    std::string name;
    char last = 0;
    for (int i = 0; i < count; ++i) {
        char consonant;
        do consonant = kConsonants[size_t(random_.integer(0, int(kConsonants.size()) - 1))];
        while (consonant == last);
        last = consonant;
        name += consonant;
        name += kVowels[size_t(random_.integer(0, int(kVowels.size()) - 1))];
    }
    name[0] = char(name[0] - 'a' + 'A');
    return name;
}

std::string Names::first(bool male) {
    const std::string start = syllables(random_.integer(1, 2));
    return start + std::string(male ? oneOf(kMale, random_) : oneOf(kFemale, random_));
}

std::string Names::family() { return syllables(2) + std::string(oneOf(kFamily, random_)); }
