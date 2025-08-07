#ifndef PQC_DETECTOR_H
#define PQC_DETECTOR_H

#include <stdint.h>
#include <stdbool.h>
#include <time.h>

// PQC Detection Result
typedef struct {
    bool pqc_supported;
    char algorithm[64];
    char cipher_suite[128];
    uint32_t response_time_ms;
    char error_message[256];
    bool success;
} pqc_result_t;

// TLS Constants for PQC
#define TLS_VERSION_1_3             0x0304
#define TLS_CONTENT_TYPE_HANDSHAKE  0x16
#define TLS_HANDSHAKE_CLIENT_HELLO  0x01
#define TLS_HANDSHAKE_SERVER_HELLO  0x02

// PQC Group identifiers (RFC values)
#define X25519MLKEM768_GROUP_ID     0x11EC  // NIST-approved hybrid

// Extensions
#define TLS_EXT_SUPPORTED_GROUPS    0x000A
#define TLS_EXT_SIGNATURE_ALGORITHMS 0x000D
#define TLS_EXT_SERVER_NAME         0x0000

// Function prototypes
pqc_result_t detect_pqc_support(const char* hostname, int port, int timeout_ms);
bool create_tls_client_hello(uint8_t* buffer, size_t* length, const char* hostname);
bool parse_server_hello(const uint8_t* data, size_t length, pqc_result_t* result);
int create_tcp_connection(const char* hostname, int port, int timeout_ms);
void print_result(const pqc_result_t* result, const char* hostname, int port);

// Utility functions
uint64_t get_time_ms(void);
void hex_dump(const uint8_t* data, size_t length, const char* label);

#endif // PQC_DETECTOR_H