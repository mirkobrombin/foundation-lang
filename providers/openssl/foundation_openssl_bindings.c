// Keep the native C interface separate from the Foundation String bindings.
#define foundation_openssl_tls_connect foundation_openssl_raw_tls_connect
#define foundation_openssl_tls_http11 foundation_openssl_raw_tls_http11
#define foundation_openssl_tls_http11_ca foundation_openssl_raw_tls_http11_ca
#define foundation_openssl_server_open foundation_openssl_raw_server_open
#define foundation_openssl_server_add_certificate foundation_openssl_raw_server_add_certificate
#define foundation_openssl_server_write_text foundation_openssl_raw_server_write_text

#include "foundation_openssl.c"

#undef foundation_openssl_tls_connect
#undef foundation_openssl_tls_http11
#undef foundation_openssl_tls_http11_ca
#undef foundation_openssl_server_open
#undef foundation_openssl_server_add_certificate
#undef foundation_openssl_server_write_text

int32_t foundation_openssl_tls_connect(const fdn_string *server_name,
                                      uint64_t port, uint64_t *connection) {
    if (server_name == NULL || port == 0 || port > 65535) {
        return FOUNDATION_OPENSSL_INVALID_SERVER_NAME;
    }
    return foundation_openssl_raw_tls_connect(
        server_name->data, server_name->length, (uint16_t)port, connection);
}

int32_t foundation_openssl_tls_http11(
    const fdn_string *server_name, uint64_t port, const fdn_string *request_head,
    uint64_t body, uint64_t maximum_body, int64_t timeout_nanoseconds,
    uint64_t cancellation, fdn_string *response_head, uint64_t *response_body) {
    if (server_name == NULL || request_head == NULL || port == 0 || port > 65535) {
        return FOUNDATION_OPENSSL_INVALID_SERVER_NAME;
    }
    return foundation_openssl_raw_tls_http11(
        server_name->data, server_name->length, (uint16_t)port,
        request_head->data, request_head->length, body, maximum_body,
        timeout_nanoseconds, cancellation, response_head, response_body);
}

int32_t foundation_openssl_tls_http11_ca(
    const fdn_string *server_name, uint64_t port, uint64_t authority_bundle,
    const fdn_string *request_head, uint64_t body, uint64_t maximum_body,
    int64_t timeout_nanoseconds, uint64_t cancellation, fdn_string *response_head,
    uint64_t *response_body) {
    if (server_name == NULL || request_head == NULL || port == 0 || port > 65535) {
        return FOUNDATION_OPENSSL_INVALID_SERVER_NAME;
    }
    return foundation_openssl_raw_tls_http11_ca(
        server_name->data, server_name->length, (uint16_t)port, authority_bundle,
        request_head->data, request_head->length, body, maximum_body,
        timeout_nanoseconds, cancellation, response_head, response_body);
}

int32_t foundation_openssl_server_open(
    const fdn_string *address, uint64_t port, const fdn_string *server_name,
    uint64_t certificate, uint64_t private_key, uint64_t *server,
    uint64_t *bound_port) {
    if (address == NULL || server_name == NULL || port > 65535) {
        return FOUNDATION_OPENSSL_INVALID_SERVER_NAME;
    }
    return foundation_openssl_raw_server_open(
        address->data, address->length, (uint16_t)port,
        server_name->data, server_name->length, certificate, private_key,
        server, bound_port);
}

int32_t foundation_openssl_server_add_certificate(
    uint64_t server, const fdn_string *server_name, uint64_t certificate,
    uint64_t private_key) {
    if (server_name == NULL) {
        return FOUNDATION_OPENSSL_INVALID_SERVER_NAME;
    }
    return foundation_openssl_raw_server_add_certificate(
        server, server_name->data, server_name->length, certificate, private_key);
}

int32_t foundation_openssl_server_write_text(uint64_t stream,
                                             const fdn_string *value) {
    if (value == NULL) {
        return FOUNDATION_OPENSSL_FAILED;
    }
    return foundation_openssl_raw_server_write_text(stream, value->data, value->length);
}
