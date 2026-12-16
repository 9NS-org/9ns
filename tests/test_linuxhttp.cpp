// Offline checks
#include "transports/LinuxHttp.h"

#include <cstdio>
#include <string>

namespace {

int fail(const char* message) {
    std::fprintf(stderr, "test_linuxhttp: %s\n", message);
    return 1;
}

}  // namespace

int main() {
    lh::Buffer buffer{{'a', 'b'}, 3};
    char data[] = "cd";
    if (lh::write(data, 1, 1, &buffer) != 1) return fail("write should accept a fitting byte");
    if (buffer.bytes.size() != 3) return fail("write did not append the fitting byte");
    if (lh::write(data, 1, 1, &buffer) != 0) return fail("write should reject a byte past the limit");
    if (buffer.bytes.size() != 3) return fail("rejected write still modified the buffer");
    for (const char* invalid : {"", "http://example.com/", "file:///etc/passwd",
                                "https://user:pass@example.com/", "https://example.com/#x"}) {
        if (!lh::parseUrl(invalid).isEmpty()) return fail("accepted an invalid URL");
    }
    if (lh::parseUrl("https://example.com/dns-query").isEmpty()) return fail("rejected a valid URL");
    lh::Buffer out{{}, 64};
    std::string error;
    long status = 0;
    UpstreamProxyConfig proxy;
    proxy.enabled = true;
    proxy.type = "socks5";
    proxy.address = "127.0.0.1";
    proxy.port = 1080;
    if (lh::request("https://localhost/", "", nullptr, {}, proxy, out, status, error)) {
        return fail("accepted an unsupported proxy");
    }
    if (error.find("proxy") == std::string::npos) return fail("proxy rejection was not explained");

    std::puts("Linux HTTPS policy OK");
    return 0;
}
