#include "companion/Words.hpp"

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>

namespace {
struct Species {
    const char *name, *words, *several;  // several: a "goat fight" is not a wish about goats
};
constexpr Species kSpecies[] = {{"gorillas", "gorill", "gorillas|gorilles"},
                                {"humans", "human|humain|homme|femme|men |women |people ", "humans|humains|humaines|hommes|femmes|men|women|people"},
                                {"goats", "goat|chevre|bouc", "goats|chevres|boucs"},
                                {"rabbits", "rabbit|lapin", "rabbits|lapins|lapines"}};

bool has(const std::string& text, const std::string& words) { return std::regex_search(text, std::regex(words)); }

// Of one part of a sentence that names one species.
int wishOf(std::string part, const std::string& species) {
    if (has(part, " (why|pourquoi|are there|is there|y a t il|est ce qu il y a|combien|how many) ")) return 0;  // a question
    const std::string enough = std::regex_replace(part, std::regex(" (pas assez|(not|aren t|isn t) enough) "), " trop peu ");
    if (enough != part) part = std::regex_replace(enough, std::regex(" (n|ne) "), " ");
    if (has(part, " (no|not|don|dont|doesn|t|ne|n|pas|never|jamais|sans|without|stop|arrete[a-z]*) ")) return 0;

    const std::string small = "( (of|the|de|des|d|les|l|male|males|female|females|femelles?|mountain|young|baby|wild|petits?|jeunes?))* ", them = "(" + species + ") ";
    const std::string number = " (the |le |la )?(number|nombre|population|quantity|quantite)";
    const std::string more = " (more|plus|too few|trop peu|davantage)", fewer = " (fewer|less|moins|too many|too much|trop)";
    const std::string up = " (increase|raise|augmente[a-z]*)" + number, down = " (reduce|decrease|lower|reduis|reduire|diminue[a-z]*|baisse[a-z]*)" + number;
    const std::string are = " " + them + "(are|sont) ";
    if (has(part, " (die|dies|died|dying|dead|deaths?|meur[a-z]*|mort[a-z]*|mour[a-z]*|disappear[a-z]*|disparai[a-z]*) ")) {
        const bool tooMuch = has(part, " (fewer|less|moins|too many|trop)( de| of| [a-z]+)? (deaths?|morts?) ") || has(part, fewer + small + them) ||
                             has(part, " " + them + ".*(too much|too many|too often|too fast|too soon|trop( vite| souvent| tot)?) ");
        return tooMuch ? 1 : 0;
    }
    if (has(part, more + small + them) || has(part, up + small + them) || has(part, are + "trop peu nombreu")) return 1;
    if (has(part, fewer + small + them) || has(part, down + small + them) || has(part, are + "(too numerous|trop nombreu)")) return -1;
    return 0;
}
}  // namespace

bool isFrench(const std::string& message) {
    static const std::set<std::string> known = {"le", "la", "les", "un", "une", "des", "du", "je", "tu", "il", "elle", "que", "qui", "quoi", "pourquoi", "combien", "est", "sont",
                                                "et", "pas", "plus", "de", "bonjour", "salut", "comment", "trop", "moins", "faut", "veux", "peux", "mets", "dans", "sur", "y"};
    std::string word;
    int french = 0, words = 0;
    for (const char c : message + " ") {
        if (std::isalpha(static_cast<unsigned char>(c)) || (c & 0x80)) {
            word += char(std::tolower(static_cast<unsigned char>(c)));
        } else if (!word.empty()) {
            ++words, french += int(known.count(word));
            word.clear();
        }
    }
    return french * 4 >= words && french > 0;
}

std::string plainText(const std::string& message) {
    std::string text = " ";
    const auto space = [&] { if (text.back() != ' ') text += ' '; };
    for (size_t i = 0; i < message.size(); ++i) {
        const unsigned char c = message[i];
        if (c < 0x80 && std::isalnum(c)) {
            text += char(std::tolower(c));
        } else if (c == 0xC3 && i + 1 < message.size()) {
            // Letters with an accent, from a grave to y; the capitals are 0x20 before.
            static const std::string plain = "aaaaaaaceeeeiiii nooooo  uuuuy y";
            const char letter = plain[static_cast<unsigned char>(message[++i]) & 0x1F];
            if (letter == ' ') space();
            else text += letter;
        } else if (c < 0x80 && std::string(".,;:!?\n").find(char(c)) != std::string::npos) {
            space();
            if (!text.ends_with(". ")) text += ". ";
        } else {
            space();
        }
    }
    space();
    return text;
}

std::vector<std::string> speciesIn(const std::string& message) {
    const std::string text = plainText(message);
    std::vector<std::string> found;
    for (const Species& s : kSpecies)
        if (has(text, std::string(" (") + s.words + ")")) found.push_back(s.name);
    return found;
}

std::map<std::string, int> wishesIn(const std::string& message) {
    std::map<std::string, int> wishes;
    std::set<std::string> unclear;
    const std::string text = std::regex_replace(plainText(message), std::regex(" (and|et|but|mais) "), " . ");
    for (size_t start = 0; start < text.size();) {
        const size_t end = std::min(text.find('.', start), text.size());
        const std::string part = text.substr(start, end - start);
        start = end + 1;
        const auto named = speciesIn(part);
        if (named.size() != 1) continue;  // "more goats than rabbits" is not clear enough
        for (const Species& s : kSpecies) {
            const int wish = named[0] == s.name ? wishOf(part, s.several) : 0;
            if (wish != 0 && !wishes.emplace(s.name, wish).second && wishes[s.name] != wish) unclear.insert(s.name);
        }
    }
    for (const auto& name : unclear) wishes.erase(name);
    return wishes;
}
