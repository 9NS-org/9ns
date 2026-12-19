// Differential oracle for Rules::matchPattern.
//
// The wildcard branch of the matcher used to build two std::string temporaries per call
// (pattern.substr(1) and pattern.substr(2)); it now compares string_views. This harness proves the
// two implementations return the same verdict for every input it can generate, which is the only
// claim the change makes.
//
// It is a standalone program on purpose: it keeps a verbatim copy of the previous implementation so
// the comparison survives future edits to src/core/Rules.cpp.
//
// Build and run:  scripts/perf/run-matchpattern-oracle.sh

#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace old_impl {

// Verbatim from src/core/Rules.cpp before the change.
bool ends_with(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool match(const std::string& text, const std::string& pattern) {
    if (pattern == "*" || pattern.empty()) {
        return true;
    }
    if (pattern.size() > 2 && pattern[0] == '*' && pattern[1] == '.') {
        const std::string root = pattern.substr(2);
        if (text == root) {
            return true;
        }
        const std::string suffix = pattern.substr(1);
        return text.size() > suffix.size() && ends_with(text, suffix);
    }
    const char* str = text.c_str();
    const char* pat = pattern.c_str();
    const char* strStar = nullptr;
    const char* patStar = nullptr;
    while (*str) {
        if (*pat == '?' || *pat == *str) {
            ++pat;
            ++str;
        } else if (*pat == '*') {
            patStar = pat++;
            strStar = str;
        } else if (patStar) {
            pat = patStar + 1;
            str = ++strStar;
        } else {
            return false;
        }
    }
    while (*pat == '*') {
        ++pat;
    }
    return *pat == '\0';
}

}  // namespace old_impl

namespace new_impl {

// The current implementation, copied from src/core/Rules.cpp.
bool match(const std::string& text, const std::string& pattern) {
    if (pattern == "*" || pattern.empty()) {
        return true;
    }
    if (pattern.size() > 2 && pattern[0] == '*' && pattern[1] == '.') {
        const std::string_view name(text);
        const std::string_view pat(pattern);
        const std::string_view root = pat.substr(2);
        if (name == root) {
            return true;
        }
        const std::string_view suffix = pat.substr(1);
        return name.size() > suffix.size() &&
               name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
    }
    const char* str = text.c_str();
    const char* pat = pattern.c_str();
    const char* strStar = nullptr;
    const char* patStar = nullptr;
    while (*str) {
        if (*pat == '?' || *pat == *str) {
            ++pat;
            ++str;
        } else if (*pat == '*') {
            patStar = pat++;
            strStar = str;
        } else if (patStar) {
            pat = patStar + 1;
            str = ++strStar;
        } else {
            return false;
        }
    }
    while (*pat == '*') {
        ++pat;
    }
    return *pat == '\0';
}

}  // namespace new_impl

namespace {

std::uint64_t checks = 0;
std::uint64_t mismatches = 0;

void compare(const std::string& text, const std::string& pattern) {
    ++checks;
    const bool a = old_impl::match(text, pattern);
    const bool b = new_impl::match(text, pattern);
    if (a != b) {
        ++mismatches;
        if (mismatches <= 10) {
            std::printf("MISMATCH text=\"%s\" pattern=\"%s\" old=%d new=%d\n", text.c_str(),
                        pattern.c_str(), static_cast<int>(a), static_cast<int>(b));
        }
    }
}

std::string random_label(std::mt19937& rng, int max_len) {
    static const char alphabet[] = "abcXYZ019-_.";
    std::uniform_int_distribution<int> length(0, max_len);
    std::uniform_int_distribution<int> pick(0, static_cast<int>(sizeof alphabet) - 2);
    std::string out;
    const int n = length(rng);
    for (int i = 0; i < n; ++i) out.push_back(alphabet[pick(rng)]);
    return out;
}

}  // namespace

int main() {
    // 1. Fixed edge cases that the wildcard branch distinguishes.
    const std::vector<std::string> texts = {
        "",           "example.com", "sub.example.com", "deep.sub.example.com",
        ".example.com", "*",          "EXAMPLE.com",     "example.com.",
        "example.co",  "x",           "*.example.com",   "a.b.c.d.e.f",
    };
    const std::vector<std::string> patterns = {
        "",            "*",           "*.",            "*.example.com", "*example.com",
        "*.com",       "**",          "**.*",         "*.a.b",         "*.*",
        "?",           "*.?",         "example.com",  "*.EXAMPLE.COM", "*.example.com.",
        "*x",          "sub.*",       "*.sub.example.com", "a*",        "*.*.com",
    };
    for (const auto& text : texts) {
        for (const auto& pattern : patterns) compare(text, pattern);
    }

    // 2. Structured domain-shaped cases: every suffix of every generated name as a "*.suffix" rule.
    std::mt19937 rng(20261219u);
    for (int i = 0; i < 20000; ++i) {
        std::string name = random_label(rng, 8) + "." + random_label(rng, 6) + "." +
                           random_label(rng, 4);
        for (std::size_t cut = 0; cut < name.size(); ++cut) {
            if (name[cut] != '.') continue;
            compare(name, "*" + name.substr(cut));
            compare(name, name.substr(cut + 1));
            compare(name, "*." + name.substr(cut + 1));
            compare(name, name.substr(0, cut) + "*");
        }
    }

    // 3. Random pairs, so the non-wildcard glob branch is exercised against the same corpus too.
    for (int i = 0; i < 400000; ++i) {
        compare(random_label(rng, 12), random_label(rng, 12));
    }

    // 4. Adversarial shapes around the two-character guard.
    for (const char* a : {"*.", "*.a", "*.ab", "*", "*..", "*a*", "*.a.b", "**.."}) {
        for (const char* b : {"", "a", "ab", "a.b", ".a", "aa", "a..b", "..ab"}) {
            compare(b, a);
            compare(a, b);
        }
    }

    std::printf("checks: %llu, mismatches: %llu\n", static_cast<unsigned long long>(checks),
                static_cast<unsigned long long>(mismatches));
    return mismatches == 0 ? 0 : 1;
}
