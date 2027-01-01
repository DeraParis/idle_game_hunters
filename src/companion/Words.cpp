#include "companion/Words.hpp"

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>

namespace {
struct Species {
    const char *name, *words, *several, *one;  // several: a "goat fight" is not a wish about goats
};
constexpr Species kSpecies[] = {{"gorillas", "gorill", "gorillas|gorilles", "gorilla"},
                                {"humans", "human|humain|homme|femme|man |woman |men |women |people ", "humans|humains|humaines|hommes|femmes|men|women|people", "human"},
                                {"goats", "goat|chevre|bouc", "goats|chevres|boucs", "goat"},
                                {"rabbits", "rabbit|lapin", "rabbits|lapins|lapines", "rabbit"}};

bool has(const std::string& text, const std::string& words) { return std::regex_search(text, std::regex(words)); }

// Of one part of a sentence that names one species.
int wishOf(std::string part, const std::string& species, const std::string& one) {
    if (has(part, " (why|pourquoi|are there|is there|y a t il|est ce qu il y a|combien|how many) ")) return 0;  // a question
    const std::string enough = std::regex_replace(part, std::regex(" (pas assez|(not|aren t|isn t) enough) "), " trop peu ");
    if (enough != part) part = std::regex_replace(enough, std::regex(" (n|ne) "), " ");
    if (has(part, " (no|not|don|dont|doesn|t|ne|n|pas|never|jamais|sans|without|stop|arrete[a-z]*) ")) return 0;

    const std::string small = "( (of|the|de|des|d|les|l|male|males|female|females|femelles?|mountain|young|baby|wild|petits?|jeunes?))* ", them = "(" + species + ") ";
    const std::string number = " (the |le |la )?(number|nombre|population|quantity|quantite)";
    const std::string more = " (more|plus|too few|trop peu|davantage)", fewer = " (fewer|less|moins|too many|too much|trop)";
    const std::string raise = " (increase|raise|augmente[a-z]*)", reduce = " (reduce|decrease|lower|reduis|reduire|diminue[a-z]*|baisse[a-z]*)";
    const std::string up = raise + number, down = reduce + number;
    // "Reduce the rabbits" or "the rabbit population", but not "reduce the rabbits speed".
    const std::string whole = small + "(" + them + "(please |stp |svp |a bit |a little |un peu )?$|(" + one + ") (population|numbers?) )";
    const std::string are = " " + them + "(are|sont) ";
    if (has(part, " (die|dies|died|dying|dead|deaths?|meur[a-z]*|mort[a-z]*|mour[a-z]*|disappear[a-z]*|disparai[a-z]*) ")) {
        const bool tooMuch = has(part, " (fewer|less|moins|too many|trop)( de| of| [a-z]+)? (deaths?|morts?) ") || has(part, fewer + small + them) ||
                             has(part, " " + them + ".*(too much|too many|too often|too fast|too soon|trop( vite| souvent| tot)?) ");
        return tooMuch ? 1 : 0;
    }
    if (has(part, more + small + them) || has(part, up + small + them) || has(part, raise + whole) || has(part, are + "trop peu nombreu")) return 1;
    if (has(part, fewer + small + them) || has(part, down + small + them) || has(part, reduce + whole) || has(part, are + "(too numerous|trop nombreu)")) return -1;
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
            const int wish = named[0] == s.name ? wishOf(part, s.several, s.one) : 0;
            if (wish != 0 && !wishes.emplace(s.name, wish).second && wishes[s.name] != wish) unclear.insert(s.name);
        }
    }
    for (const auto& name : unclear) wishes.erase(name);
    return wishes;
}

bool isOnlyWishes(const std::string& message) {
    if (wishesIn(message).empty()) return false;
    // Everything else, such as "more goats in the valleys" or "fewer rabbits, hunt them", goes to the model.
    static const std::set<std::string> simple = {
        "i", "we", "you", "want", "would", "like", "need", "can", "could", "please", "there", "are", "is", "the", "a", "an", "of", "to", "get", "have", "make", "give", "me", "us", "find", "way", "how",
        "on", "this", "island", "game", "now", "still", "really", "much", "many", "far", "bit", "little", "lot", "some", "too", "few", "fewer", "less", "more", "not", "enough", "aren", "isn", "t", "s",
        "reduce", "decrease", "lower", "increase", "raise", "number", "numbers", "population", "quantity", "numerous", "and", "but", "ok", "hello", "hi", "d", "ll", "should", "be",
        "je", "j", "on", "nous", "tu", "peux", "peut", "pouvez", "veux", "voudrais", "voudrait", "aimerais", "faut", "faudrait", "il", "y", "n", "ne", "en", "pas", "assez", "trop", "peu", "plus", "moins", "davantage",
        "de", "des", "du", "d", "le", "la", "les", "l", "un", "une", "sont", "est", "avoir", "mettre", "mets", "met", "faire", "fais", "trouve", "moyen", "comment", "pour", "sur", "ile", "jeu", "ici", "maintenant",
        "encore", "vraiment", "beaucoup", "stp", "svp", "s", "te", "plait", "vous", "merci", "bonjour", "salut", "et", "mais", "que", "ait", "nombre", "quantite", "nombreux", "nombreuses", "reduis", "reduire",
        "diminue", "diminuer", "baisse", "baisser", "augmente", "augmenter"};
    std::string rest = plainText(message);
    for (const Species& s : kSpecies) rest = std::regex_replace(rest, std::regex(std::string(" (") + s.several + "|" + s.one + ")(?= )"), " ");
    std::string word;
    for (const char c : rest) {
        if (c != ' ' && c != '.') word += c;
        else if (!word.empty() && !simple.count(word)) return false;
        else word.clear();
    }
    return true;
}
