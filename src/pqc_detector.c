#include "pqc_detector.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <sys/time.h>
#include <netdb.h>
#include <time.h>

// Get current time in milliseconds
uint64_t get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
}

// Create TCP connection to target host
int create_tcp_connection(const char* hostname, int port, int timeout_ms) {
    struct hostent* host_entry;
    struct sockaddr_in server_addr;
    int sockfd;
    
    // Create socket
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        return -1;
    }
    
    // Set socket timeout
    struct timeval timeout;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0 ||
        setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
        close(sockfd);
        return -1;
    }
    
    // Resolve hostname
    host_entry = gethostbyname(hostname);
    if (host_entry == NULL) {
        close(sockfd);
        return -1;
    }
    
    // Set up server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    memcpy(&server_addr.sin_addr.s_addr, host_entry->h_addr, host_entry->h_length);
    
    // Connect to server
    if (connect(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        close(sockfd);
        return -1;
    }
    
    return sockfd;
}

// Write 16-bit value in network byte order
void write_uint16(uint8_t* buffer, uint16_t value) {
    buffer[0] = (value >> 8) & 0xFF;
    buffer[1] = value & 0xFF;
}

// Write 24-bit value in network byte order
void write_uint24(uint8_t* buffer, uint32_t value) {
    buffer[0] = (value >> 16) & 0xFF;
    buffer[1] = (value >> 8) & 0xFF;
    buffer[2] = value & 0xFF;
}

// Read 16-bit value from network byte order
uint16_t read_uint16(const uint8_t* buffer) {
    return (buffer[0] << 8) | buffer[1];
}

// Create RFC-compliant TLS ClientHello with PQC support
bool create_tls_client_hello(uint8_t* buffer, size_t* length, const char* hostname) {
    uint8_t* ptr = buffer;
    size_t hostname_len = strlen(hostname);
    
    // TLS Record Header (5 bytes)
    *ptr++ = 0x16;                          // Content Type: Handshake
    *ptr++ = 0x03; *ptr++ = 0x03;           // Version: TLS 1.2 for compatibility
    
    // Record length (filled later)
    uint8_t* record_len_ptr = ptr;
    ptr += 2;
    
    // Handshake Header (4 bytes)
    *ptr++ = 0x01;                          // Handshake Type: ClientHello
    
    // Handshake length (filled later - 3 bytes)
    uint8_t* handshake_len_ptr = ptr;
    ptr += 3;
    
    // ClientHello Message
    *ptr++ = 0x03; *ptr++ = 0x03;           // Client Version: TLS 1.2
    
    // Random (32 bytes) - use timestamp + random pattern
    uint32_t timestamp = (uint32_t)time(NULL);
    *ptr++ = (timestamp >> 24) & 0xFF;
    *ptr++ = (timestamp >> 16) & 0xFF;  
    *ptr++ = (timestamp >> 8) & 0xFF;
    *ptr++ = timestamp & 0xFF;
    for (int i = 4; i < 32; i++) {
        *ptr++ = (uint8_t)(i * 7 + 13); // Better pattern
    }
    
    // Session ID Length
    *ptr++ = 0x00;                          // No session ID
    
    // Cipher Suites Length and Values
    *ptr++ = 0x00; *ptr++ = 0x1a;           // 26 bytes of cipher suites
    
    // TLS 1.3 cipher suites
    *ptr++ = 0x13; *ptr++ = 0x01;           // TLS_AES_128_GCM_SHA256
    *ptr++ = 0x13; *ptr++ = 0x02;           // TLS_AES_256_GCM_SHA384
    *ptr++ = 0x13; *ptr++ = 0x03;           // TLS_CHACHA20_POLY1305_SHA256
    
    // TLS 1.2 cipher suites for fallback
    *ptr++ = 0xc0; *ptr++ = 0x2b;           // ECDHE-ECDSA-AES128-GCM-SHA256
    *ptr++ = 0xc0; *ptr++ = 0x2f;           // ECDHE-RSA-AES128-GCM-SHA256
    *ptr++ = 0xc0; *ptr++ = 0x2c;           // ECDHE-ECDSA-AES256-GCM-SHA384
    *ptr++ = 0xc0; *ptr++ = 0x30;           // ECDHE-RSA-AES256-GCM-SHA384
    *ptr++ = 0xcc; *ptr++ = 0xa9;           // ECDHE-ECDSA-CHACHA20-POLY1305
    *ptr++ = 0xcc; *ptr++ = 0xa8;           // ECDHE-RSA-CHACHA20-POLY1305
    *ptr++ = 0x00; *ptr++ = 0x9e;           // DHE-RSA-AES128-GCM-SHA256
    *ptr++ = 0x00; *ptr++ = 0x9f;           // DHE-RSA-AES256-GCM-SHA384
    *ptr++ = 0x00; *ptr++ = 0x3c;           // RSA-AES128-SHA256
    *ptr++ = 0x00; *ptr++ = 0x3d;           // RSA-AES256-SHA256
    
    // Compression Methods
    *ptr++ = 0x01;                          // 1 method
    *ptr++ = 0x00;                          // No compression
    
    // Extensions Length (filled later)
    uint8_t* ext_len_ptr = ptr;
    ptr += 2;
    
    // Server Name Indication (SNI) Extension
    *ptr++ = 0x00; *ptr++ = 0x00;           // Extension Type: server_name
    uint16_t sni_ext_len = 5 + hostname_len;
    *ptr++ = (sni_ext_len >> 8) & 0xFF;
    *ptr++ = sni_ext_len & 0xFF;
    uint16_t sni_list_len = 3 + hostname_len;
    *ptr++ = (sni_list_len >> 8) & 0xFF;
    *ptr++ = sni_list_len & 0xFF;
    *ptr++ = 0x00;                          // Name Type: host_name
    *ptr++ = (hostname_len >> 8) & 0xFF;
    *ptr++ = hostname_len & 0xFF;
    memcpy(ptr, hostname, hostname_len);
    ptr += hostname_len;
    
    // Supported Groups Extension - WITH PQC!
    *ptr++ = 0x00; *ptr++ = 0x0a;           // Extension Type: supported_groups
    *ptr++ = 0x00; *ptr++ = 0x0a;           // Extension Length: 10 bytes
    *ptr++ = 0x00; *ptr++ = 0x08;           // Named Group List Length: 8 bytes
    
    // Include X25519MLKEM768 first (PQC hybrid)
    *ptr++ = 0x11; *ptr++ = 0xec;           // X25519MLKEM768 (0x11EC)
    *ptr++ = 0x00; *ptr++ = 0x1d;           // x25519
    *ptr++ = 0x00; *ptr++ = 0x17;           // secp256r1
    *ptr++ = 0x00; *ptr++ = 0x18;           // secp384r1
    
    // Supported Versions Extension (TLS 1.3)
    *ptr++ = 0x00; *ptr++ = 0x2b;           // Extension Type: supported_versions
    *ptr++ = 0x00; *ptr++ = 0x05;           // Extension Length: 5 bytes
    *ptr++ = 0x04;                          // Supported Versions List Length: 4 bytes
    *ptr++ = 0x03; *ptr++ = 0x04;           // TLS 1.3
    *ptr++ = 0x03; *ptr++ = 0x03;           // TLS 1.2
    
    // Key Share Extension (required for TLS 1.3)
    *ptr++ = 0x00; *ptr++ = 0x33;           // Extension Type: key_share
    *ptr++ = 0x00; *ptr++ = 0x26;           // Extension Length: 38 bytes
    *ptr++ = 0x00; *ptr++ = 0x24;           // Key Share Entries Length: 36 bytes
    
    // X25519 Key Share Entry
    *ptr++ = 0x00; *ptr++ = 0x1d;           // Named Group: x25519 (for compatibility)
    *ptr++ = 0x00; *ptr++ = 0x20;           // Key Exchange Length: 32 bytes
    
    // Generate a dummy X25519 public key (32 bytes)
    for (int i = 0; i < 32; i++) {
        *ptr++ = (uint8_t)(i * 3 + 42);     // Simple pattern for demo
    }
    
    // Signature Algorithms Extension
    *ptr++ = 0x00; *ptr++ = 0x0d;           // Extension Type: signature_algorithms
    *ptr++ = 0x00; *ptr++ = 0x14;           // Extension Length: 20 bytes
    *ptr++ = 0x00; *ptr++ = 0x12;           // Signature Algorithms List Length: 18 bytes
    
    // Signature algorithms
    *ptr++ = 0x04; *ptr++ = 0x03;           // ecdsa_secp256r1_sha256
    *ptr++ = 0x08; *ptr++ = 0x04;           // rsa_pss_rsae_sha256
    *ptr++ = 0x04; *ptr++ = 0x01;           // rsa_pkcs1_sha256
    *ptr++ = 0x05; *ptr++ = 0x03;           // ecdsa_secp384r1_sha384
    *ptr++ = 0x08; *ptr++ = 0x05;           // rsa_pss_rsae_sha384
    *ptr++ = 0x05; *ptr++ = 0x01;           // rsa_pkcs1_sha384
    *ptr++ = 0x08; *ptr++ = 0x06;           // rsa_pss_rsae_sha512
    *ptr++ = 0x06; *ptr++ = 0x01;           // rsa_pkcs1_sha512
    *ptr++ = 0x02; *ptr++ = 0x01;           // rsa_pkcs1_sha1
    
    // Calculate and write lengths
    uint16_t ext_total_len = ptr - ext_len_ptr - 2;
    ext_len_ptr[0] = (ext_total_len >> 8) & 0xFF;
    ext_len_ptr[1] = ext_total_len & 0xFF;
    
    uint32_t handshake_len = ptr - handshake_len_ptr - 3;
    handshake_len_ptr[0] = (handshake_len >> 16) & 0xFF;
    handshake_len_ptr[1] = (handshake_len >> 8) & 0xFF;
    handshake_len_ptr[2] = handshake_len & 0xFF;
    
    uint16_t record_len = ptr - record_len_ptr - 2;
    record_len_ptr[0] = (record_len >> 8) & 0xFF;
    record_len_ptr[1] = record_len & 0xFF;
    
    *length = ptr - buffer;
    return true;
}

// Parse ServerHello to check if PQC was negotiated
bool parse_server_hello(const uint8_t* data, size_t length, pqc_result_t* result) {
    if (length < 6) {
        strcpy(result->error_message, "Response too short for TLS record");
        return false;
    }
    
    const uint8_t* ptr = data;
    
    // Check TLS Record header
    if (*ptr == 0x15) {
        // This is a TLS Alert - decode it
        ptr++;
        uint16_t version = read_uint16(ptr);
        ptr += 2;
        uint16_t alert_length = read_uint16(ptr);
        ptr += 2;
        
        if (alert_length >= 2 && length >= 7) {
            uint8_t alert_level = *ptr++;
            uint8_t alert_description = *ptr;
            
            const char* alert_level_str = (alert_level == 1) ? "warning" : 
                                         (alert_level == 2) ? "fatal" : "unknown";
            
            const char* alert_desc_str = "";
            switch (alert_description) {
                case 40: alert_desc_str = "handshake_failure"; break;
                case 47: alert_desc_str = "illegal_parameter"; break;
                case 50: alert_desc_str = "decode_error"; break;
                case 70: alert_desc_str = "protocol_version"; break;
                case 71: alert_desc_str = "insufficient_security"; break;
                case 86: alert_desc_str = "inappropriate_fallback"; break;
                case 109: alert_desc_str = "missing_extension"; break;
                case 110: alert_desc_str = "unsupported_extension"; break;
                default: alert_desc_str = "unknown"; break;
            }
            
            snprintf(result->error_message, sizeof(result->error_message), 
                    "Server sent TLS Alert: %s level %d (%s), version 0x%04x", 
                    alert_level_str, alert_description, alert_desc_str, version);
        } else {
            snprintf(result->error_message, sizeof(result->error_message), 
                    "Server sent TLS Alert (0x15) but alert data is malformed");
        }
        return false;
    } else if (*ptr != TLS_CONTENT_TYPE_HANDSHAKE) {
        snprintf(result->error_message, sizeof(result->error_message), 
                "Unexpected content type: 0x%02x", *ptr);
        return false;
    }
    ptr++;
    
    uint16_t version = read_uint16(ptr);
    ptr += 2;
    (void)version; // Mark as intentionally unused
    
    uint16_t record_length = read_uint16(ptr);
    ptr += 2;
    
    if (length < (size_t)(5 + record_length)) {
        strcpy(result->error_message, "Incomplete TLS record");
        return false;
    }
    
    // Check Handshake header
    if (*ptr != TLS_HANDSHAKE_SERVER_HELLO) {
        if (*ptr == 0x02) {
            // This is a ServerHello, continue parsing
        } else {
            snprintf(result->error_message, sizeof(result->error_message),
                    "Expected ServerHello, got handshake type: 0x%02x", *ptr);
            return false;
        }
    }
    ptr++;
    
    // Skip handshake length (3 bytes)
    ptr += 3;
    
    // Server version
    ptr += 2;
    
    // Server random (32 bytes)
    ptr += 32;
    
    // Session ID length
    uint8_t session_id_length = *ptr++;
    ptr += session_id_length;
    
    // Cipher Suite (2 bytes)
    uint16_t cipher_suite = read_uint16(ptr);
    ptr += 2;
    
    // Store cipher suite information
    snprintf(result->cipher_suite, sizeof(result->cipher_suite), "0x%04x", cipher_suite);
    
    // Compression method (1 byte)
    ptr++;
    
    // Check if we have extensions
    if ((size_t)(ptr - data) >= length - 2) {
        // No extensions, assume classical crypto
        result->pqc_supported = false;
        strcpy(result->algorithm, "Classical (no extensions)");
        return true;
    }
    
    // Extensions length
    uint16_t extensions_length = read_uint16(ptr);
    ptr += 2;
    
    const uint8_t* extensions_end = ptr + extensions_length;
    
    // Parse extensions looking for key_share or supported_groups
    while (ptr < extensions_end - 4) {
        uint16_t ext_type = read_uint16(ptr);
        ptr += 2;
        uint16_t ext_length = read_uint16(ptr);
        ptr += 2;
        
        if (ptr + ext_length > extensions_end) {
            break;
        }
        
        // Look for key_share extension (0x0033) which would contain the negotiated group
        if (ext_type == 0x0033) { // key_share extension
            if (ext_length >= 2) {
                uint16_t key_exchange_group = read_uint16(ptr);
                if (key_exchange_group == X25519MLKEM768_GROUP_ID) {
                    result->pqc_supported = true;
                    strcpy(result->algorithm, "X25519MLKEM768");
                    return true;
                }
            }
        }
        
        ptr += ext_length;
    }
    
    // If we get here, no PQC algorithm was found
    result->pqc_supported = false;
    strcpy(result->algorithm, "Classical");
    return true;
}

// Main PQC detection function
pqc_result_t detect_pqc_support(const char* hostname, int port, int timeout_ms) {
    pqc_result_t result = {0};
    uint64_t start_time = get_time_ms();
    
    // Create TCP connection
    int sockfd = create_tcp_connection(hostname, port, timeout_ms);
    if (sockfd < 0) {
        snprintf(result.error_message, sizeof(result.error_message),
                "Failed to connect to %s:%d (%s)", hostname, port, strerror(errno));
        result.success = false;
        return result;
    }
    
    // Create ClientHello with PQC support
    uint8_t client_hello[4096];
    size_t client_hello_length;
    
    if (!create_tls_client_hello(client_hello, &client_hello_length, hostname)) {
        strcpy(result.error_message, "Failed to create ClientHello");
        result.success = false;
        close(sockfd);
        return result;
    }
    
    // Debug: Show ClientHello being sent
    #ifdef DEBUG
    hex_dump(client_hello, client_hello_length, "ClientHello being sent");
    #endif
    
    // Send ClientHello
    ssize_t sent = send(sockfd, client_hello, client_hello_length, 0);
    if (sent != (ssize_t)client_hello_length) {
        snprintf(result.error_message, sizeof(result.error_message),
                "Failed to send ClientHello: %s", strerror(errno));
        result.success = false;
        close(sockfd);
        return result;
    }
    
    // Receive ServerHello
    uint8_t response[8192];
    ssize_t received = recv(sockfd, response, sizeof(response), 0);
    if (received <= 0) {
        snprintf(result.error_message, sizeof(result.error_message),
                "Failed to receive ServerHello: %s", strerror(errno));
        result.success = false;
        close(sockfd);
        return result;
    }
    
    // Debug: Show response received
    #ifdef DEBUG
    hex_dump(response, received, "Server response received");
    #endif
    
    close(sockfd);
    
    // Parse the response
    if (!parse_server_hello(response, received, &result)) {
        result.success = false;
        return result;
    }
    
    result.response_time_ms = (uint32_t)(get_time_ms() - start_time);
    result.success = true;
    
    return result;
}

// Print detection results
void print_result(const pqc_result_t* result, const char* hostname, int port) {
    (void)port; // Mark as intentionally unused
    if (!result->success) {
        printf("❌ Connection failed: %s\n", result->error_message);
        return;
    }
    
    if (result->pqc_supported) {
        printf("✅ PQC SUPPORTED - %s negotiated %s\n", hostname, result->algorithm);
    } else {
        printf("❌ PQC NOT SUPPORTED - %s uses classical cryptography only\n", hostname);
        if (strlen(result->algorithm) > 0) {
            printf("   Detected: %s\n", result->algorithm);
        }
    }
    
    printf("   Response time: %ums\n", result->response_time_ms);
}

// Debug utility - hex dump
void hex_dump(const uint8_t* data, size_t length, const char* label) {
    printf("%s (%zu bytes):\n", label, length);
    for (size_t i = 0; i < length; i++) {
        if (i % 16 == 0) {
            printf("%04zx: ", i);
        }
        printf("%02x ", data[i]);
        if (i % 16 == 15 || i == length - 1) {
            printf("\n");
        }
    }
    printf("\n");
}