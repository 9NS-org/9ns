#pragma once
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>
#include "core/config/Config.h"

class Rules {
public:
    explicit Rules(const std::vector<RuleConfig>& rules);
    const RuleConfig* find(const std::string& name, uint16_t qtype = 0, const std::string& interfaceGuid = "") const;
private:
    struct CompiledRule {
        RuleConfig config;
        std::vector<std::string> patterns;
        std::unordered_set<std::string> hostsSet;
    };

    void loadHostsFile(const std::string& path, std::unordered_set<std::string>& out);
    static bool matchPattern(const std::string& text, const std::string& pattern);

    std::vector<CompiledRule> rules_;
};
