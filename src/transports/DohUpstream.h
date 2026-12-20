#pragma once
#include <memory>
#include <string>
#include <vector>
class Upstream;
std::unique_ptr<Upstream> makeDohUpstream(std::string name, const std::string& url,
                                          std::vector<std::string> bootstrapIps);
