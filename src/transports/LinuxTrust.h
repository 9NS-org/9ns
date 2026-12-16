#pragma once

#include <arpa/inet.h>
#include <openssl/ssl.h>
#include <string>

inline bool linuxRoots(SSL_CTX* context) {
    SSL_CTX_set_verify(context, SSL_VERIFY_PEER, nullptr);
    return SSL_CTX_set_default_verify_paths(context) == 1;
}


inline bool linuxPeer(SSL* ssl, const std::string& name) {
    if (name.empty() || name.find('\0') != std::string::npos) return false;
    unsigned char ip[16];
    auto* parameters = SSL_get0_param(ssl);
    if (inet_pton(AF_INET, name.c_str(), ip) == 1 || inet_pton(AF_INET6, name.c_str(), ip) == 1) {
        return X509_VERIFY_PARAM_set1_ip_asc(parameters, name.c_str()) == 1;
    }
    return SSL_set_tlsext_host_name(ssl, name.c_str()) == 1 &&
           X509_VERIFY_PARAM_set1_host(parameters, name.c_str(), name.size()) == 1;
}
