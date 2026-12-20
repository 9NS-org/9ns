#pragma once
#include <string>
#include "core/wire/DnsMessage.h"
// DNSSEC status 
enum class DnsSecStatus {
    Secure,
    Insecure,
    Bogus,
    Indeterminate
};

std::string dnsSecStatusToString(DnsSecStatus status);
class DnsSec {
public:
    DnsSec();
    ~DnsSec();
    DnsSecStatus validate(const dns::Bytes& response, bool authenticatedUpstream) const;
};
