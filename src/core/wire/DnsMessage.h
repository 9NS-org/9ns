#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dns {

using Bytes = std::vector<uint8_t>;

constexpr size_t kHeaderSize = 12;

constexpr uint8_t kRcodeNoError = 0;
constexpr uint8_t kRcodeFormErr = 1;
constexpr uint8_t kRcodeServFail = 2;
constexpr uint8_t kRcodeNxDomain = 3;
constexpr uint8_t kRcodeNotImp = 4;
constexpr uint8_t kRcodeRefused = 5;

constexpr uint16_t kTypeA = 1;
constexpr uint16_t kTypeNs = 2;
constexpr uint16_t kTypeCname = 5;
constexpr uint16_t kTypeSoa = 6;
constexpr uint16_t kTypePtr = 12;
constexpr uint16_t kTypeMx = 15;
constexpr uint16_t kTypeTxt = 16;
constexpr uint16_t kTypeAaaa = 28;
constexpr uint16_t kTypeSrv = 33;
constexpr uint16_t kTypeOpt = 41;
constexpr uint16_t kTypeDs = 43;
constexpr uint16_t kTypeRrsig = 46;
constexpr uint16_t kTypeNsec = 47;
constexpr uint16_t kTypeDnskey = 48;
constexpr uint16_t kTypeNsec3 = 50;
constexpr uint16_t kTypeHttps = 65;
constexpr uint16_t kTypeAny = 255;
constexpr uint16_t kTypeCaa = 257;

struct Query {
    uint16_t id = 0;
    std::string name;        // lower case, no trailing dot; empty for the root
    uint16_t type = 0;
    uint16_t qclass = 0;
    size_t questionEnd = 0;  // offset just past the question section
};

struct TtlField {
    size_t offset = 0;       // offset of the 4-byte TTL field
    uint16_t type = 0;
    uint32_t ttl = 0;
};

struct QueryContext {
    bool cd = false;
    bool doBit = false;
    bool hasOpt = false;
    uint16_t ednsPayloadSize = 0;
    uint64_t ednsOptionsHash = 0;  // FNV-1a 
};

struct Record {
    std::string name;
    uint16_t type = 0;
    uint16_t rclass = 0;
    uint32_t ttl = 0;
    std::string dataFormatted;
    Bytes rdata;
};

struct ParsedMessage {
    uint16_t id = 0;
    bool isResponse = false;
    bool aa = false;
    bool tc = false;
    bool rd = false;
    bool ra = false;
    bool ad = false;
    bool cd = false;
    uint8_t rcode = 0;
    std::vector<Query> questions;
    std::vector<Record> answers;
    std::vector<Record> authorities;
    std::vector<Record> additionals;
};
Bytes makeQuery(uint16_t id, const std::string& name, uint16_t type);
bool parseQuery(const Bytes& packet, Query& out);
bool queryContext(const Bytes& packet, const Query& parsed, QueryContext& out);
bool parseMessage(const Bytes& packet, ParsedMessage& out);
Bytes makeErrorResponse(const Bytes& query, const Query& parsed, uint8_t rcode);
Bytes makeNullIpResponse(const Bytes& query, const Query& parsed);
Bytes makeLocalIpResponse(const Bytes& query, const Query& parsed, const std::string& ip);
bool isResponseFor(const Bytes& packet, uint16_t id);
bool isResponseFor(const Bytes& packet, const Bytes& query);
bool responseCode(const Bytes& packet, uint8_t& rcode);
bool collectTtls(const Bytes& packet, std::vector<TtlField>& out);
bool hasAdBit(const Bytes& packet);
void setId(Bytes& packet, uint16_t id);
void setTtl(Bytes& packet, size_t offset, uint32_t ttl);
std::string typeName(uint16_t type);
std::string rcodeName(uint8_t rcode);
}
