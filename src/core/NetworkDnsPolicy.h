#pragma once

#include <cctype>
#include <sstream>
#include <string>
#include <vector>

namespace networkdns {
enum class Route { Normal, Adapter, Reject };

inline std::string canonical(std::string s) {
    if (!s.empty() && s.back() == '.') s.pop_back();
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline bool within(const std::string& n, const std::string& zone) {
    return !zone.empty() && (n == zone || (n.size() > zone.size() &&
        n.compare(n.size() - zone.size() - 1, zone.size() + 1, "." + zone) == 0));
}

inline Route reverse(const std::string& n) {
    std::istringstream input(n);
    std::vector<std::string> v;
    for (std::string part; std::getline(input, part, '.');) v.push_back(part);
    if (v.size() == 6 && within(n, "in-addr.arpa")) {
        for (int i = 0; i < 4; ++i) {
            const auto& s = v[i];
            if (s.empty() || s.size() > 3 || s.find_first_not_of("0123456789") != std::string::npos ||
                std::stoi(s) > 255) return Route::Reject;
        }
        const int a = std::stoi(v[3]), b = std::stoi(v[2]);
        if (a == 127) return Route::Reject;
        if (a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) ||
            (a == 169 && b == 254)) return Route::Adapter;
    }
    if (v.size() == 34 && within(n, "ip6.arpa")) {
        std::string hex;
        for (int i = 31; i >= 0; --i) {
            if (v[i].size() != 1 || v[i].find_first_not_of("0123456789abcdef") != std::string::npos)
                return Route::Reject;
            hex += v[i];
        }
        if (hex == std::string(31, '0') + "1") return Route::Reject;
        if (hex.substr(0, 2) == "fc" || hex.substr(0, 2) == "fd" ||
            (hex.substr(0, 2) == "fe" && std::string("89ab").find(hex[2]) != std::string::npos))
            return Route::Adapter;
    }
    return Route::Normal;
}

struct Policy {
    bool enabled = false;
    bool captive = false;
    std::string suffix;
    Route route(std::string n, unsigned type, bool explicitRule) const {
        if (!enabled || explicitRule) return Route::Normal;
        n = canonical(n);
        if (n.empty()) return Route::Normal;
        if (within(n, "localhost") || within(n, "local")) return Route::Reject;
        if (type == 12) {
            const auto r = reverse(n);
            if (r != Route::Normal) return r;
        }
        if (captive || n.find('.') == std::string::npos || within(n, "lan") ||
            within(n, "home.arpa") || within(n, canonical(suffix))) return Route::Adapter;
        return Route::Normal;
    }
};

}
