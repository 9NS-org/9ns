#include "transports/LinuxTrust.h"

int main() {
    SSL_CTX* context = SSL_CTX_new(TLS_client_method());
    if (!context || !linuxRoots(context)) return 1;
    SSL* session = SSL_new(context);
    bool ok = session && !linuxPeer(session, "") && !linuxPeer(session, std::string("a\0b", 3)) &&
              linuxPeer(session, "resolver.test") && SSL_get_verify_mode(session) == SSL_VERIFY_PEER;
    SSL_free(session);
    SSL_CTX_free(context);
    return ok ? 0 : 2;
}
