#include "core/net/SocketPlatform.h"

#include "core/wire/DnsMessage.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace dns {
namespace {

uint16_t readU16(const Bytes& p, size_t off) {
    return static_cast<uint16_t>((p[off] << 8) | p[off + 1]);
}

uint32_t readU32(const Bytes& p, size_t off) {
    return (static_cast<uint32_t>(p[off]) << 24) | (static_cast<uint32_t>(p[off + 1]) << 16) |
           (static_cast<uint32_t>(p[off + 2]) << 8) | static_cast<uint32_t>(p[off + 3]);
}

void writeU16(Bytes& p, size_t off, uint16_t value) {
    p[off] = static_cast<uint8_t>(value >> 8);
    p[off + 1] = static_cast<uint8_t>(value & 0xFF);
}

void writeU32(Bytes& p, size_t off, uint32_t value) {
    p[off] = static_cast<uint8_t>(value >> 24);
    p[off + 1] = static_cast<uint8_t>((value >> 16) & 0xFF);
    p[off + 2] = static_cast<uint8_t>((value >> 8) & 0xFF);
    p[off + 3] = static_cast<uint8_t>(value & 0xFF);
}

bool skipName(const Bytes& p, size_t& off) {
    for (;;) {
        if (off >= p.size()) {
            return false;
        }
        const uint8_t length = p[off];
        if ((length & 0xC0) == 0xC0) {
            if (off + 2 > p.size()) {
                return false;
            }
            off += 2;
            return true;
        }
        if ((length & 0xC0) != 0) {
            return false;
        }
        if (length == 0) {
            off += 1;
            return true;
        }
        off += 1 + static_cast<size_t>(length);
    }
}

bool readName(const Bytes& p, size_t& off, std::string& name, size_t encodedEnd) {
    if (encodedEnd > p.size()) {
        return false;
    }
    name.clear();
    size_t cursor = off;
    bool jumped = false;
    size_t jumps = 0;

    for (;;) {
        if (cursor >= p.size() || (!jumped && cursor >= encodedEnd)) {
            return false;
        }
        const uint8_t len = p[cursor];
        if ((len & 0xC0) == 0xC0) {
            if (cursor + 2 > p.size() || (!jumped && cursor + 2 > encodedEnd)) {
                return false;
            }
            if (!jumped) {
                off = cursor + 2;
                jumped = true;
            }
            cursor = ((static_cast<size_t>(len & 0x3F)) << 8) | p[cursor + 1];
            if (++jumps > 20) {
                return false; // loop detected
            }
            continue;
        }
        if ((len & 0xC0) != 0) {
            return false;
        }
        cursor++;
        if (len == 0) {
            break;
        }
        if (cursor + len > p.size() || (!jumped && cursor + len > encodedEnd)) {
            return false;
        }
        if (!name.empty()) {
            name.push_back('.');
        }
        for (size_t i = 0; i < len; ++i) {
            char c = static_cast<char>(p[cursor + i]);
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c - 'A' + 'a');
            }
            name.push_back(c);
        }
        cursor += len;
    }

    if (!jumped) {
        off = cursor;
    }
    return true;
}

bool readName(const Bytes& p, size_t& off, std::string& name) {
    return readName(p, off, name, p.size());
}

bool readRdataName(const Bytes& packet, size_t start, size_t end, std::string& name) {
    if (start >= end || end > packet.size()) {
        return false;
    }
    size_t nameOffset = start;
    return readName(packet, nameOffset, name, end) && nameOffset == end;
}

std::string displayDnsName(const std::string& name) {
    return name.empty() ? "." : name;
}

bool readQuestionName(const Bytes& p, size_t& off, std::string& name) {
    name.clear();
    for (;;) {
        if (off >= p.size()) {
            return false;
        }
        const uint8_t length = p[off++];
        if (length == 0) {
            return true;
        }
        if (length > 63 || off + length > p.size()) {
            return false;
        }
        if (!name.empty()) {
            name.push_back('.');
        }
        for (uint8_t i = 0; i < length; ++i) {
            char c = static_cast<char>(p[off + i]);
            if (c == '.') {
                return false;
            }
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c - 'A' + 'a');
            }
            name.push_back(c);
        }
        off += length;
        if (name.size() > 253) {
            return false;
        }
    }
}

uint64_t fnv1a64(const uint8_t* data, size_t length) {
    uint64_t hash = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < length; ++i) {
        hash ^= data[i];
        hash *= 0x100000001b3ull;
    }
    return hash;
}

std::string escapeDisplayBytes(const uint8_t* data, size_t length, bool escapeQuotes) {
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(length);
    for (size_t i = 0; i < length; ++i) {
        const uint8_t c = data[i];
        if (c == '\\') {
            out += "\\\\";
        } else if (escapeQuotes && c == '"') {
            out += "\\\"";
        } else if (c >= 0x20 && c <= 0x7e) {
            out.push_back(static_cast<char>(c));
        } else {
            out += "\\x";
            out.push_back(kHex[(c >> 4) & 0x0f]);
            out.push_back(kHex[c & 0x0f]);
        }
    }
    return out;
}

std::string encodeHex(const uint8_t* data, size_t length) {
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(length * 2);
    for (size_t i = 0; i < length; ++i) {
        out.push_back(kHex[(data[i] >> 4) & 0x0f]);
        out.push_back(kHex[data[i] & 0x0f]);
    }
    return out;
}

std::string encodeBase64(const uint8_t* data, size_t length) {
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((length + 2) / 3) * 4);
    for (size_t i = 0; i < length; i += 3) {
        const bool hasSecond = i + 1 < length;
        const bool hasThird = i + 2 < length;
        uint32_t value = static_cast<uint32_t>(data[i]) << 16;
        if (hasSecond) value |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (hasThird) value |= static_cast<uint32_t>(data[i + 2]);
        out.push_back(kAlphabet[(value >> 18) & 0x3f]);
        out.push_back(kAlphabet[(value >> 12) & 0x3f]);
        out.push_back(hasSecond ? kAlphabet[(value >> 6) & 0x3f] : '=');
        out.push_back(hasThird ? kAlphabet[value & 0x3f] : '=');
    }
    return out;
}

std::string svcParamKeyName(uint16_t key) {
    switch (key) {
        case 0: return "mandatory";
        case 1: return "alpn";
        case 2: return "no-default-alpn";
        case 3: return "port";
        case 4: return "ipv4hint";
        case 5: return "ech";
        case 6: return "ipv6hint";
        default: return "key" + std::to_string(key);
    }
}

bool formatHttpsRdata(const Bytes& packet, size_t off, size_t rdataEnd, std::string& formatted) {
    if (rdataEnd <= off + 2) {
        return false;
    }
    const uint16_t priority = readU16(packet, off);
    size_t pos = off + 2;
    std::string target;
    if (!readName(packet, pos, target, rdataEnd)) {
        return false;
    }

    std::vector<std::pair<uint16_t, std::string>> params;
    std::vector<uint16_t> seenKeys;
    std::vector<uint16_t> mandatoryKeys;
    bool hasLast = false;
    uint16_t lastKey = 0;
    while (pos < rdataEnd) {
        if (pos + 4 > rdataEnd) {
            return false;
        }
        const uint16_t key = readU16(packet, pos);
        const uint16_t length = readU16(packet, pos + 2);
        pos += 4;
        if (pos + length > rdataEnd) {
            return false;
        }
        if (hasLast && key <= lastKey) {
            return false;  // duplicate or unordered keys
        }
        hasLast = true;
        lastKey = key;
        seenKeys.push_back(key);

        const uint8_t* value = packet.data() + pos;
        std::string rendered;
        switch (key) {
            case 0: {  // mandatory
                if (length == 0 || (length % 2) != 0) {
                    return false;
                }
                for (size_t i = 0; i < length; i += 2) {
                    const uint16_t requiredKey =
                        static_cast<uint16_t>((value[i] << 8) | value[i + 1]);
                    if (std::find(mandatoryKeys.begin(), mandatoryKeys.end(), requiredKey) !=
                        mandatoryKeys.end()) {
                        return false;
                    }
                    mandatoryKeys.push_back(requiredKey);
                }
                break;
            }
            case 1: {  // alpn
                if (length == 0) {
                    return false;
                }
                size_t i = 0;
                while (i < length) {
                    const size_t idLength = value[i++];
                    if (idLength == 0 || i + idLength > length) {
                        return false;
                    }
                    if (i != 1) rendered.push_back(',');
                    rendered += escapeDisplayBytes(value + i, idLength, false);
                    i += idLength;
                }
                break;
            }
            case 2:  // no-default-alpn
                if (length != 0) {
                    return false;
                }
                break;
            case 3:  // port
                if (length != 2) {
                    return false;
                }
                rendered = std::to_string(static_cast<uint16_t>((value[0] << 8) | value[1]));
                break;
            case 4: {  // ipv4hint
                if (length == 0 || (length % 4) != 0) {
                    return false;
                }
                char text[INET_ADDRSTRLEN] = {};
                for (size_t i = 0; i < length; i += 4) {
                    if (!inet_ntop(AF_INET, value + i, text, sizeof(text))) {
                        return false;
                    }
                    if (!rendered.empty()) rendered.push_back(',');
                    rendered += text;
                }
                break;
            }
            case 5:  // ech
                rendered = encodeBase64(value, length);
                break;
            case 6: {  // ipv6hint
                if (length == 0 || (length % 16) != 0) {
                    return false;
                }
                char text[INET6_ADDRSTRLEN] = {};
                for (size_t i = 0; i < length; i += 16) {
                    if (!inet_ntop(AF_INET6, value + i, text, sizeof(text))) {
                        return false;
                    }
                    if (!rendered.empty()) rendered.push_back(',');
                    rendered += text;
                }
                break;
            }
            default:
                rendered = "\"" + escapeDisplayBytes(value, length, true) + "\"";
                break;
        }
        params.push_back({key, rendered});
        pos += length;
    }

    for (const uint16_t required : mandatoryKeys) {
        if (std::find(seenKeys.begin(), seenKeys.end(), required) == seenKeys.end()) {
            return false;
        }
    }

    formatted = "Priority: " + std::to_string(priority) + " | Target: " + displayDnsName(target);
    for (const auto& [key, value] : params) {
        if (key == 0) {
            std::string list;
            for (size_t i = 0; i < mandatoryKeys.size(); ++i) {
                if (i) list.push_back(',');
                list += svcParamKeyName(mandatoryKeys[i]);
            }
            formatted += " | mandatory=" + list;
        } else if (key == 2) {
            formatted += " | no-default-alpn";
        } else {
            formatted += " | " + svcParamKeyName(key) + "=" + value;
        }
    }
    return true;
}

}  // namespace

std::string typeName(uint16_t type) {
    switch (type) {
        case kTypeA: return "A";
        case kTypeNs: return "NS";
        case kTypeCname: return "CNAME";
        case kTypeSoa: return "SOA";
        case kTypePtr: return "PTR";
        case kTypeMx: return "MX";
        case kTypeTxt: return "TXT";
        case kTypeAaaa: return "AAAA";
        case kTypeSrv: return "SRV";
        case kTypeOpt: return "OPT";
        case kTypeDs: return "DS";
        case kTypeRrsig: return "RRSIG";
        case kTypeNsec: return "NSEC";
        case kTypeDnskey: return "DNSKEY";
        case kTypeNsec3: return "NSEC3";
        case kTypeHttps: return "HTTPS";
        case kTypeAny: return "ANY";
        case kTypeCaa: return "CAA";
        default: return std::to_string(type);
    }
}

std::string rcodeName(uint8_t rcode) {
    switch (rcode) {
        case kRcodeNoError: return "NOERROR";
        case kRcodeFormErr: return "FORMERR";
        case kRcodeServFail: return "SERVFAIL";
        case kRcodeNxDomain: return "NXDOMAIN";
        case kRcodeNotImp: return "NOTIMP";
        case kRcodeRefused: return "REFUSED";
        default: return "RCODE(" + std::to_string(rcode) + ")";
    }
}

Bytes makeQuery(uint16_t id, const std::string& name, uint16_t type) {
    Bytes query(kHeaderSize, 0);
    writeU16(query, 0, id);
    writeU16(query, 2, 0x0100);
    writeU16(query, 4, 1);
    size_t start = 0;
    while (start < name.size()) {
        size_t dot = name.find('.', start);
        if (dot == std::string::npos) dot = name.size();
        const auto length = dot - start;
        if (length == 0 || length > 63) return {};
        query.push_back(static_cast<uint8_t>(length));
        query.insert(query.end(), name.begin() + static_cast<std::ptrdiff_t>(start),
                     name.begin() + static_cast<std::ptrdiff_t>(dot));
        start = dot + 1;
    }
    query.push_back(0);
    query.push_back(static_cast<uint8_t>(type >> 8));
    query.push_back(static_cast<uint8_t>(type & 0xFF));
    query.push_back(0);
    query.push_back(1);
    return query;
}

bool parseQuery(const Bytes& packet, Query& out) {
    if (packet.size() < kHeaderSize) {
        return false;
    }
    const uint16_t flags = readU16(packet, 2);
    const bool isResponse = (flags & 0x8000) != 0;
    const unsigned opcode = (flags >> 11) & 0x0F;
    if (isResponse || opcode != 0 || readU16(packet, 4) != 1) {
        return false;
    }

    size_t off = kHeaderSize;
    if (!readQuestionName(packet, off, out.name) || off + 4 > packet.size()) {
        return false;
    }
    out.id = readU16(packet, 0);
    out.type = readU16(packet, off);
    out.qclass = readU16(packet, off + 2);
    out.questionEnd = off + 4;
    return true;
}

bool queryContext(const Bytes& packet, const Query& parsed, QueryContext& out) {
    out = QueryContext{};
    if (packet.size() < kHeaderSize) {
        return false;
    }
    out.cd = (readU16(packet, 2) & 0x0010) != 0;

    // Walk every record after the question to locate the OPT RR (EDNS0).
    const size_t records = static_cast<size_t>(readU16(packet, 6)) + readU16(packet, 8) +
                           readU16(packet, 10);
    size_t off = parsed.questionEnd;
    for (size_t i = 0; i < records; ++i) {
        if (!skipName(packet, off) || off + 10 > packet.size()) {
            return false;
        }
        const size_t rr = off;
        const uint16_t type = readU16(packet, rr);
        const uint32_t ttl = readU32(packet, rr + 4);
        const size_t rdlength = readU16(packet, rr + 8);
        off = rr + 10;
        if (off + rdlength > packet.size()) {
            return false;
        }
        if (type == kTypeOpt && !out.hasOpt) {
            out.hasOpt = true;
            out.ednsPayloadSize = readU16(packet, rr + 2);
            out.doBit = (ttl & 0x00008000) != 0;
            out.ednsOptionsHash = fnv1a64(packet.data() + off, rdlength);
        }
        off += rdlength;
    }
    return true;
}

bool parseMessage(const Bytes& packet, ParsedMessage& out) {
    if (packet.size() < kHeaderSize) {
        return false;
    }
    out.id = readU16(packet, 0);
    const uint16_t flags = readU16(packet, 2);
    out.isResponse = (flags & 0x8000) != 0;
    out.aa = (flags & 0x0400) != 0;
    out.tc = (flags & 0x0200) != 0;
    out.rd = (flags & 0x0100) != 0;
    out.ra = (flags & 0x0080) != 0;
    out.ad = (flags & 0x0020) != 0;
    out.cd = (flags & 0x0010) != 0;
    out.rcode = static_cast<uint8_t>(flags & 0x0F);

    const size_t qdCount = readU16(packet, 4);
    const size_t anCount = readU16(packet, 6);
    const size_t nsCount = readU16(packet, 8);
    const size_t arCount = readU16(packet, 10);

    size_t off = kHeaderSize;
    out.questions.clear();
    for (size_t i = 0; i < qdCount; ++i) {
        Query q;
        if (!readName(packet, off, q.name) || off + 4 > packet.size()) {
            return false;
        }
        q.id = out.id;
        q.type = readU16(packet, off);
        q.qclass = readU16(packet, off + 2);
        off += 4;
        q.questionEnd = off;
        out.questions.push_back(q);
    }

    auto parseRecords = [&](size_t count, std::vector<Record>& list) -> bool {
        list.clear();
        for (size_t i = 0; i < count; ++i) {
            Record r;
            if (!readName(packet, off, r.name) || off + 10 > packet.size()) {
                return false;
            }
            r.type = readU16(packet, off);
            r.rclass = readU16(packet, off + 2);
            r.ttl = readU32(packet, off + 4);
            const size_t rdlen = readU16(packet, off + 8);
            off += 10;
            if (off + rdlen > packet.size()) {
                return false;
            }
            r.rdata.assign(packet.begin() + off, packet.begin() + off + rdlen);

            bool formatted = false;
            const size_t rdataEnd = off + rdlen;
            if (r.type == kTypeA && rdlen == 4) {
                char ipStr[INET_ADDRSTRLEN] = {};
                inet_ntop(AF_INET, packet.data() + off, ipStr, sizeof(ipStr));
                r.dataFormatted = ipStr;
                formatted = true;
            } else if (r.type == kTypeAaaa && rdlen == 16) {
                char ipStr[INET6_ADDRSTRLEN] = {};
                inet_ntop(AF_INET6, packet.data() + off, ipStr, sizeof(ipStr));
                r.dataFormatted = ipStr;
                formatted = true;
            } else if (r.type == kTypeCname || r.type == kTypePtr || r.type == kTypeNs) {
                std::string target;
                if (readRdataName(packet, off, rdataEnd, target)) {
                    r.dataFormatted = "Target: " + displayDnsName(target);
                    formatted = true;
                }
            } else if (r.type == kTypeMx && rdlen >= 3) {
                const uint16_t preference = readU16(packet, off);
                std::string exchange;
                if (readRdataName(packet, off + 2, rdataEnd, exchange)) {
                    r.dataFormatted = "Preference: " + std::to_string(preference) +
                                      " | Exchange: " + displayDnsName(exchange);
                    formatted = true;
                }
            } else if (r.type == kTypeSrv && rdlen >= 7) {
                const uint16_t priority = readU16(packet, off);
                const uint16_t weight = readU16(packet, off + 2);
                const uint16_t port = readU16(packet, off + 4);
                std::string target;
                if (readRdataName(packet, off + 6, rdataEnd, target)) {
                    r.dataFormatted = "Priority: " + std::to_string(priority) +
                                      " | Weight: " + std::to_string(weight) +
                                      " | Port: " + std::to_string(port) +
                                      " | Target: " + displayDnsName(target);
                    formatted = true;
                }
            } else if (r.type == kTypeTxt && rdlen > 0) {
                size_t pos = off;
                std::string text;
                bool ok = true;
                bool first = true;
                while (pos < rdataEnd) {
                    const size_t length = packet[pos++];
                    if (pos + length > rdataEnd) {
                        ok = false;
                        break;
                    }
                    if (!first) {
                        text.push_back(' ');
                    }
                    first = false;
                    text.push_back('"');
                    text += escapeDisplayBytes(packet.data() + pos, length, true);
                    text.push_back('"');
                    pos += length;
                }
                if (ok) {
                    r.dataFormatted = "Text: " + text;
                    formatted = true;
                }
            } else if (r.type == kTypeSoa) {
                size_t pos = off;
                std::string primary;
                std::string mailbox;
                if (readName(packet, pos, primary, rdataEnd) &&
                    readName(packet, pos, mailbox, rdataEnd) &&
                    pos <= rdataEnd && rdataEnd - pos == 20) {
                    const uint32_t serial = readU32(packet, pos);
                    const uint32_t refresh = readU32(packet, pos + 4);
                    const uint32_t retry = readU32(packet, pos + 8);
                    const uint32_t expire = readU32(packet, pos + 12);
                    const uint32_t minimum = readU32(packet, pos + 16);
                    r.dataFormatted = "Primary: " + displayDnsName(primary) +
                                      " | Mailbox: " + displayDnsName(mailbox) +
                                      " | Serial: " + std::to_string(serial) +
                                      " | Refresh: " + std::to_string(refresh) +
                                      " | Retry: " + std::to_string(retry) +
                                      " | Expire: " + std::to_string(expire) +
                                      " | Minimum: " + std::to_string(minimum);
                    formatted = true;
                }
            } else if (r.type == kTypeCaa && rdlen >= 2) {
                const uint8_t flags = packet[off];
                const size_t tagLength = packet[off + 1];
                if (tagLength > 0 && 2 + tagLength <= rdlen) {
                    const std::string tag = escapeDisplayBytes(packet.data() + off + 2, tagLength, false);
                    const std::string value = escapeDisplayBytes(
                        packet.data() + off + 2 + tagLength, rdlen - 2 - tagLength, false);
                    r.dataFormatted = "Flags: " + std::to_string(flags) +
                                      " | Tag: " + tag + " | Value: " + value;
                    formatted = true;
                }
            } else if (r.type == kTypeDs && rdlen > 4) {
                const uint16_t keyTag = readU16(packet, off);
                const uint8_t algorithm = packet[off + 2];
                const uint8_t digestType = packet[off + 3];
                r.dataFormatted = "Key Tag: " + std::to_string(keyTag) +
                                  " | Algorithm: " + std::to_string(algorithm) +
                                  " | Digest Type: " + std::to_string(digestType) +
                                  " | Digest: " + encodeHex(packet.data() + off + 4, rdlen - 4);
                formatted = true;
            } else if (r.type == kTypeDnskey && rdlen >= 4) {
                const uint16_t flags = readU16(packet, off);
                const uint8_t protocol = packet[off + 2];
                const uint8_t algorithm = packet[off + 3];
                r.dataFormatted = "Flags: " + std::to_string(flags) +
                                  " | Protocol: " + std::to_string(protocol) +
                                  " | Algorithm: " + std::to_string(algorithm) +
                                  " | Public Key: " + encodeBase64(packet.data() + off + 4, rdlen - 4);
                formatted = true;
            } else if (r.type == kTypeHttps) {
                std::string httpsText;
                if (formatHttpsRdata(packet, off, rdataEnd, httpsText)) {
                    r.dataFormatted = httpsText;
                    formatted = true;
                }
            }
            if (!formatted) {
                std::ostringstream ss;
                ss << rdlen << " bytes";
                r.dataFormatted = ss.str();
            }

            off += rdlen;
            list.push_back(r);
        }
        return true;
    };

    if (!parseRecords(anCount, out.answers) ||
        !parseRecords(nsCount, out.authorities) ||
        !parseRecords(arCount, out.additionals)) {
        return false;
    }

    return true;
}

Bytes makeErrorResponse(const Bytes& query, const Query& parsed, uint8_t rcode) {
    const uint16_t queryFlags = readU16(query, 2);
    const uint16_t flags =
        static_cast<uint16_t>(0x8000 | (queryFlags & 0x0100) | 0x0080 | (rcode & 0x0F));

    Bytes reply(kHeaderSize, 0);
    writeU16(reply, 0, parsed.id);
    writeU16(reply, 2, flags);
    writeU16(reply, 4, 1);
    reply.insert(reply.end(),
                 query.begin() + static_cast<std::ptrdiff_t>(kHeaderSize),
                 query.begin() + static_cast<std::ptrdiff_t>(parsed.questionEnd));
    return reply;
}

Bytes makeNullIpResponse(const Bytes& query, const Query& parsed) {
    if (parsed.type != kTypeA && parsed.type != kTypeAaaa) {
        return makeErrorResponse(query, parsed, kRcodeNoError);
    }

    const uint16_t queryFlags = readU16(query, 2);
    const uint16_t flags = static_cast<uint16_t>(0x8000 | (queryFlags & 0x0100) | 0x0080 | kRcodeNoError);

    Bytes reply(kHeaderSize, 0);
    writeU16(reply, 0, parsed.id);
    writeU16(reply, 2, flags);
    writeU16(reply, 4, 1); // 1 Question
    writeU16(reply, 6, 1); // 1 Answer

    // Copy Question
    reply.insert(reply.end(),
                 query.begin() + static_cast<std::ptrdiff_t>(kHeaderSize),
                 query.begin() + static_cast<std::ptrdiff_t>(parsed.questionEnd));

    // Answer record pointing to Question name at offset 0x0C (12)
    reply.push_back(0xC0);
    reply.push_back(0x0C);

    // RR fixed fields are 10 bytes (type, class, ttl, rdlength) before the RDATA.
    const size_t rdLen = (parsed.type == kTypeA) ? 4 : 16;
    const size_t anStart = reply.size();
    reply.resize(anStart + 10 + rdLen, 0);

    writeU16(reply, anStart, parsed.type);
    writeU16(reply, anStart + 2, 1);      // class IN
    writeU32(reply, anStart + 4, 300);    // TTL 300s
    writeU16(reply, anStart + 8, static_cast<uint16_t>(rdLen));
    // Bytes remain 0 (0.0.0.0 or ::)
    return reply;
}

Bytes makeLocalIpResponse(const Bytes& query, const Query& parsed, const std::string& ip) {
    in_addr v4{};
    in6_addr v6{};
    if (inet_pton(AF_INET, ip.c_str(), &v4) == 1 && parsed.type == kTypeA) {
        const uint16_t queryFlags = readU16(query, 2);
        const uint16_t flags = static_cast<uint16_t>(0x8000 | (queryFlags & 0x0100) | 0x0080 | kRcodeNoError);

        Bytes reply(kHeaderSize, 0);
        writeU16(reply, 0, parsed.id);
        writeU16(reply, 2, flags);
        writeU16(reply, 4, 1);
        writeU16(reply, 6, 1);

        reply.insert(reply.end(),
                     query.begin() + static_cast<std::ptrdiff_t>(kHeaderSize),
                     query.begin() + static_cast<std::ptrdiff_t>(parsed.questionEnd));

        reply.push_back(0xC0);
        reply.push_back(0x0C);
        const size_t anStart = reply.size();
        reply.resize(anStart + 10 + 4);
        writeU16(reply, anStart, kTypeA);
        writeU16(reply, anStart + 2, 1);
        writeU32(reply, anStart + 4, 300);
        writeU16(reply, anStart + 8, 4);
        std::memcpy(reply.data() + anStart + 10, &v4, 4);
        return reply;
    }
    if (inet_pton(AF_INET6, ip.c_str(), &v6) == 1 && parsed.type == kTypeAaaa) {
        const uint16_t queryFlags = readU16(query, 2);
        const uint16_t flags = static_cast<uint16_t>(0x8000 | (queryFlags & 0x0100) | 0x0080 | kRcodeNoError);

        Bytes reply(kHeaderSize, 0);
        writeU16(reply, 0, parsed.id);
        writeU16(reply, 2, flags);
        writeU16(reply, 4, 1);
        writeU16(reply, 6, 1);

        reply.insert(reply.end(),
                     query.begin() + static_cast<std::ptrdiff_t>(kHeaderSize),
                     query.begin() + static_cast<std::ptrdiff_t>(parsed.questionEnd));

        reply.push_back(0xC0);
        reply.push_back(0x0C);
        const size_t anStart = reply.size();
        reply.resize(anStart + 10 + 16);
        writeU16(reply, anStart, kTypeAaaa);
        writeU16(reply, anStart + 2, 1);
        writeU32(reply, anStart + 4, 300);
        writeU16(reply, anStart + 8, 16);
        std::memcpy(reply.data() + anStart + 10, &v6, 16);
        return reply;
    }
    return makeErrorResponse(query, parsed, kRcodeNoError);
}

bool isResponseFor(const Bytes& packet, uint16_t id) {
    return packet.size() >= kHeaderSize && readU16(packet, 0) == id &&
           (readU16(packet, 2) & 0x8000) != 0;
}

bool isResponseFor(const Bytes& packet, const Bytes& query) {
    Query request;
    if (!parseQuery(query, request) || !isResponseFor(packet, request.id)) {
        return false;
    }
    ParsedMessage msg;
    if (!parseMessage(packet, msg) || msg.questions.size() != 1) {
        return false;
    }
    const Query& echo = msg.questions[0];
    return echo.name == request.name && echo.type == request.type &&
           echo.qclass == request.qclass;
}

bool responseCode(const Bytes& packet, uint8_t& rcode) {
    if (packet.size() < kHeaderSize) {
        return false;
    }
    rcode = static_cast<uint8_t>(readU16(packet, 2) & 0x0F);
    return true;
}

bool hasAdBit(const Bytes& packet) {
    return packet.size() >= kHeaderSize && (packet[3] & 0x20) != 0;
}

bool collectTtls(const Bytes& packet, std::vector<TtlField>& out) {
    out.clear();
    if (packet.size() < kHeaderSize) {
        return false;
    }
    const size_t questions = readU16(packet, 4);
    const size_t records = static_cast<size_t>(readU16(packet, 6)) + readU16(packet, 8) +
                           readU16(packet, 10);

    size_t off = kHeaderSize;
    for (size_t i = 0; i < questions; ++i) {
        if (!skipName(packet, off) || off + 4 > packet.size()) {
            return false;
        }
        off += 4;
    }
    for (size_t i = 0; i < records; ++i) {
        if (!skipName(packet, off) || off + 10 > packet.size()) {
            return false;
        }
        TtlField field;
        field.type = readU16(packet, off);
        field.offset = off + 4;
        field.ttl = readU32(packet, off + 4);
        const size_t rdlength = readU16(packet, off + 8);
        off += 10;
        if (off + rdlength > packet.size()) {
            return false;
        }
        off += rdlength;
        out.push_back(field);
    }
    return true;
}

void setId(Bytes& packet, uint16_t id) {
    if (packet.size() >= 2) {
        writeU16(packet, 0, id);
    }
}

void setTtl(Bytes& packet, size_t offset, uint32_t ttl) {
    if (offset + 4 > packet.size()) {
        return;
    }
    writeU32(packet, offset, ttl);
}

}
