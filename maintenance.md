# PQC Detector - Code Maintenance Guide

This document provides a comprehensive breakdown of every file, structure, variable, and function in the PQC detector source code. Use this guide to understand, modify, and maintain the codebase.

## Project Structure

```
src/
├── pqc_detector.h      # Header file with constants, structures, and function declarations
├── pqc_detector.c      # Core TLS implementation and PQC detection logic
└── main.c              # Command-line interface and argument parsing
```

---

## File: `src/pqc_detector.h`

### Purpose
Header file that defines all constants, data structures, and function prototypes used throughout the project.

### Constants

#### TLS Protocol Constants
```c
#define TLS_CONTENT_TYPE_HANDSHAKE     0x16
```
- **Purpose**: Identifies TLS record as containing handshake data
- **Usage**: Set in TLS record header when sending ClientHello
- **Value**: `0x16` is the official RFC value for handshake content

```c
#define TLS_VERSION_1_2                0x0303
#define TLS_VERSION_1_3                0x0304
```
- **Purpose**: TLS protocol version identifiers
- **Usage**: Negotiating TLS version with server
- **TLS_VERSION_1_2**: Used for backward compatibility in record header
- **TLS_VERSION_1_3**: Used in supported_versions extension for actual negotiation

#### TLS Handshake Message Types
```c
#define TLS_HANDSHAKE_CLIENT_HELLO     0x01
#define TLS_HANDSHAKE_SERVER_HELLO     0x02
```
- **Purpose**: Identify specific handshake message types
- **CLIENT_HELLO**: Message type we send to initiate handshake
- **SERVER_HELLO**: Message type we expect to receive back

#### TLS Extension Types
```c
#define TLS_EXT_SERVER_NAME            0x0000
#define TLS_EXT_SUPPORTED_GROUPS       0x000a
#define TLS_EXT_SIGNATURE_ALGORITHMS   0x000d
```
- **SERVER_NAME (0x0000)**: SNI extension for hostname identification
- **SUPPORTED_GROUPS (0x000a)**: Elliptic curve/key exchange groups we support
- **SIGNATURE_ALGORITHMS (0x000d)**: Digital signature algorithms we support

#### PQC Algorithm Identifier
```c
#define X25519MLKEM768_GROUP_ID        0x11EC
```
- **Purpose**: Official IANA identifier for X25519MLKEM768 hybrid algorithm
- **Value**: `0x11EC` = 4588 in decimal
- **Critical**: This is the exact ID Chrome uses for PQC detection

### Data Structures

#### `pqc_result_t` Structure
```c
typedef struct {
    bool pqc_supported;           // Main result: true if PQC was negotiated
    char algorithm[64];           // Name of negotiated algorithm (e.g., "X25519MLKEM768")
    char cipher_suite[128];       // Cipher suite identifier (e.g., "0x1301")
    uint32_t response_time_ms;    // Time taken for detection in milliseconds
    char error_message[256];      // Human-readable error description
    bool success;                 // Whether the detection attempt succeeded
} pqc_result_t;
```

**Field Details:**
- **`pqc_supported`**: The core result - whether server negotiated PQC
- **`algorithm`**: String description of detected algorithm for user display
- **`cipher_suite`**: Hex representation of negotiated TLS cipher suite
- **`response_time_ms`**: Performance metric for monitoring/debugging
- **`error_message`**: Detailed error for troubleshooting failed connections
- **`success`**: Whether we successfully completed the handshake (regardless of PQC result)

### Function Declarations

#### Core Functions
```c
pqc_result_t detect_pqc_support(const char* hostname, int port, int timeout_ms);
```
- **Purpose**: Main entry point for PQC detection
- **Parameters**: Target hostname, port, and connection timeout
- **Returns**: Complete result structure with PQC status and metadata

```c
void print_result(const pqc_result_t* result, const char* hostname, int port);
```
- **Purpose**: User-friendly output formatting
- **Parameters**: Result structure and connection details for context
- **Returns**: void (prints directly to stdout)

#### Utility Functions
```c
void hex_dump(const uint8_t* data, size_t length, const char* label);
```
- **Purpose**: Debug utility to display raw TLS data in hexadecimal
- **Parameters**: Data buffer, length, and descriptive label
- **Usage**: Enabled with DEBUG compile flag for troubleshooting

---

## File: `src/pqc_detector.c`

### Purpose
Contains all TLS protocol implementation, network communication, and PQC detection logic.

### Header Includes
```c
#include "pqc_detector.h"      // Our definitions
#include <stdio.h>             // Standard I/O (printf, etc.)
#include <stdlib.h>            // Memory allocation, exit codes
#include <string.h>            // String manipulation (memcpy, strlen)
#include <unistd.h>            // Unix standard (close, read, write)
#include <sys/socket.h>        // Socket operations
#include <netinet/in.h>        // Internet address structures
#include <arpa/inet.h>         // IP address conversion
#include <errno.h>             // Error number definitions
#include <sys/time.h>          // Time structures for timestamps
#include <netdb.h>             // Network database operations (gethostbyname)
#include <time.h>              // Time functions for random generation
```

### Utility Functions

#### `get_time_ms()`
```c
uint64_t get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
}
```
- **Purpose**: Get current time in milliseconds for performance measurement
- **Implementation**: Uses `gettimeofday()` for microsecond precision
- **Returns**: 64-bit timestamp in milliseconds since Unix epoch
- **Usage**: Calculate response time for user feedback

#### `create_tcp_connection()`
```c
int create_tcp_connection(const char* hostname, int port, int timeout_ms);
```
**Parameters:**
- `hostname`: Target server hostname or IP address
- `port`: TCP port number (usually 443 for HTTPS)
- `timeout_ms`: Connection and read/write timeout in milliseconds

**Implementation Details:**
```c
struct hostent* host_entry;        // DNS lookup result structure
struct sockaddr_in server_addr;   // IPv4 address structure
int sockfd;                        // Socket file descriptor
```

**Step-by-step process:**
1. **Socket Creation**: `sockfd = socket(AF_INET, SOCK_STREAM, 0)`
   - `AF_INET`: IPv4 internet protocol
   - `SOCK_STREAM`: TCP connection (reliable, ordered)
   - Returns file descriptor for network operations

2. **Timeout Configuration**:
   ```c
   struct timeval timeout;
   timeout.tv_sec = timeout_ms / 1000;        // Seconds portion
   timeout.tv_usec = (timeout_ms % 1000) * 1000;  // Microseconds portion
   ```
   - Sets both receive and send timeouts to prevent hanging

3. **DNS Resolution**: `host_entry = gethostbyname(hostname)`
   - Converts hostname to IP address
   - Returns NULL on failure (invalid hostname or DNS error)

4. **Address Setup**:
   ```c
   server_addr.sin_family = AF_INET;                           // IPv4
   server_addr.sin_port = htons(port);                         // Network byte order
   memcpy(&server_addr.sin_addr.s_addr, host_entry->h_addr,   // Copy IP address
          host_entry->h_length);
   ```

5. **Connection**: `connect(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr))`
   - Establishes TCP connection to server
   - Blocks until connection succeeds or times out

#### Binary Data Manipulation Functions

#### `write_uint16()`
```c
void write_uint16(uint8_t* buffer, uint16_t value) {
    buffer[0] = (value >> 8) & 0xFF;    // High byte first (network byte order)
    buffer[1] = value & 0xFF;           // Low byte second
}
```
- **Purpose**: Write 16-bit integer in network (big-endian) byte order
- **Usage**: TLS protocol requires all multi-byte integers in network byte order
- **Example**: `write_uint16(ptr, 0x1234)` writes `0x12, 0x34`

#### `write_uint24()`
```c
void write_uint24(uint8_t* buffer, uint32_t value) {
    buffer[0] = (value >> 16) & 0xFF;   // Highest byte
    buffer[1] = (value >> 8) & 0xFF;    // Middle byte  
    buffer[2] = value & 0xFF;           // Lowest byte
}
```
- **Purpose**: Write 24-bit integer (TLS uses 24-bit length fields)
- **Note**: Uses 32-bit input but only writes 3 bytes

#### `read_uint16()`
```c
uint16_t read_uint16(const uint8_t* buffer) {
    return (buffer[0] << 8) | buffer[1];
}
```
- **Purpose**: Read 16-bit integer from network byte order
- **Usage**: Parse TLS messages received from server

### Core TLS Implementation

#### `create_tls_client_hello()`
This is the most critical function - it creates an RFC-compliant TLS 1.3 ClientHello message.

```c
bool create_tls_client_hello(uint8_t* buffer, size_t* length, const char* hostname);
```

**Parameters:**
- `buffer`: Output buffer for TLS message (must be at least 4KB)
- `length`: Pointer to store final message length
- `hostname`: Server hostname for SNI extension

**TLS Record Structure:**
```
TLS Record Header (5 bytes):
┌─────────────┬─────────────┬───────────────┐
│ Content Type│   Version   │    Length     │
│   (1 byte)  │  (2 bytes)  │   (2 bytes)   │
└─────────────┴─────────────┴───────────────┘
```

**Implementation Breakdown:**

1. **TLS Record Header**:
   ```c
   *ptr++ = 0x16;                    // Content Type: Handshake
   *ptr++ = 0x03; *ptr++ = 0x03;     // Version: TLS 1.2 (compatibility)
   uint8_t* record_len_ptr = ptr;    // Save position for length
   ptr += 2;                         // Skip length (filled later)
   ```

2. **Handshake Header**:
   ```c
   *ptr++ = 0x01;                    // Handshake Type: ClientHello
   uint8_t* handshake_len_ptr = ptr; // Save position for 24-bit length
   ptr += 3;                         // Skip length (filled later)
   ```

3. **ClientHello Content**:
   ```c
   *ptr++ = 0x03; *ptr++ = 0x03;     // Client Version: TLS 1.2
   ```

4. **Random Field (32 bytes)**:
   ```c
   uint32_t timestamp = (uint32_t)time(NULL);
   *ptr++ = (timestamp >> 24) & 0xFF; // First 4 bytes: timestamp
   *ptr++ = (timestamp >> 16) & 0xFF;
   *ptr++ = (timestamp >> 8) & 0xFF;
   *ptr++ = timestamp & 0xFF;
   
   for (int i = 4; i < 32; i++) {      // Remaining 28 bytes: pattern
       *ptr++ = (uint8_t)(i * 7 + 13);
   }
   ```
   - **Purpose**: Prevents replay attacks and provides entropy
   - **Format**: 4-byte timestamp + 28 bytes pseudo-random data

5. **Session ID**:
   ```c
   *ptr++ = 0x00;  // Session ID Length: 0 (no session resumption)
   ```

6. **Cipher Suites** (Critical for TLS 1.3):
   ```c
   *ptr++ = 0x00; *ptr++ = 0x1a;  // Cipher Suites Length: 26 bytes
   
   // TLS 1.3 cipher suites
   *ptr++ = 0x13; *ptr++ = 0x01;  // TLS_AES_128_GCM_SHA256
   *ptr++ = 0x13; *ptr++ = 0x02;  // TLS_AES_256_GCM_SHA384
   *ptr++ = 0x13; *ptr++ = 0x03;  // TLS_CHACHA20_POLY1305_SHA256
   
   // TLS 1.2 cipher suites (fallback compatibility)
   *ptr++ = 0xc0; *ptr++ = 0x2b;  // ECDHE-ECDSA-AES128-GCM-SHA256
   // ... additional cipher suites
   ```

7. **Compression Methods**:
   ```c
   *ptr++ = 0x01;  // Compression Methods Length: 1
   *ptr++ = 0x00;  // No Compression
   ```

8. **Extensions** (Most Complex Part):

   **SNI (Server Name Indication) Extension**:
   ```c
   *ptr++ = 0x00; *ptr++ = 0x00;           // Extension Type: server_name
   uint16_t sni_ext_len = 5 + hostname_len;
   *ptr++ = (sni_ext_len >> 8) & 0xFF;     // Extension Length
   *ptr++ = sni_ext_len & 0xFF;
   
   uint16_t sni_list_len = 3 + hostname_len;
   *ptr++ = (sni_list_len >> 8) & 0xFF;    // Server Name List Length
   *ptr++ = sni_list_len & 0xFF;
   
   *ptr++ = 0x00;                          // Name Type: host_name
   *ptr++ = (hostname_len >> 8) & 0xFF;    // Hostname Length
   *ptr++ = hostname_len & 0xFF;
   memcpy(ptr, hostname, hostname_len);    // Hostname
   ptr += hostname_len;
   ```

   **Supported Groups Extension** (THE CRITICAL PQC PART):
   ```c
   *ptr++ = 0x00; *ptr++ = 0x0a;           // Extension Type: supported_groups
   *ptr++ = 0x00; *ptr++ = 0x0a;           // Extension Length: 10 bytes
   *ptr++ = 0x00; *ptr++ = 0x08;           // Named Group List Length: 8 bytes
   
   // THIS IS WHERE PQC MAGIC HAPPENS:
   *ptr++ = 0x11; *ptr++ = 0xec;           // X25519MLKEM768 (0x11EC) - PQC!
   *ptr++ = 0x00; *ptr++ = 0x1d;           // x25519 (fallback)
   *ptr++ = 0x00; *ptr++ = 0x17;           // secp256r1 (compatibility)
   *ptr++ = 0x00; *ptr++ = 0x18;           // secp384r1 (compatibility)
   ```
   - **X25519MLKEM768 (0x11EC)**: The post-quantum hybrid algorithm
   - **x25519 (0x001d)**: Classical elliptic curve for fallback
   - **secp256r1/secp384r1**: Additional compatibility curves

   **Supported Versions Extension**:
   ```c
   *ptr++ = 0x00; *ptr++ = 0x2b;           // Extension Type: supported_versions
   *ptr++ = 0x00; *ptr++ = 0x05;           // Extension Length: 5 bytes
   *ptr++ = 0x04;                          // Supported Versions List Length
   *ptr++ = 0x03; *ptr++ = 0x04;           // TLS 1.3
   *ptr++ = 0x03; *ptr++ = 0x03;           // TLS 1.2
   ```

   **Key Share Extension** (Required for TLS 1.3):
   ```c
   *ptr++ = 0x00; *ptr++ = 0x33;           // Extension Type: key_share
   *ptr++ = 0x00; *ptr++ = 0x26;           // Extension Length: 38 bytes
   *ptr++ = 0x00; *ptr++ = 0x24;           // Key Share Entries Length: 36 bytes
   
   // X25519 Key Share Entry (for compatibility)
   *ptr++ = 0x00; *ptr++ = 0x1d;           // Named Group: x25519
   *ptr++ = 0x00; *ptr++ = 0x20;           // Key Exchange Length: 32 bytes
   
   // Generate dummy X25519 public key (32 bytes)
   for (int i = 0; i < 32; i++) {
       *ptr++ = (uint8_t)(i * 3 + 42);
   }
   ```

   **Signature Algorithms Extension**:
   ```c
   *ptr++ = 0x00; *ptr++ = 0x0d;           // Extension Type: signature_algorithms
   *ptr++ = 0x00; *ptr++ = 0x14;           // Extension Length: 20 bytes
   *ptr++ = 0x00; *ptr++ = 0x12;           // Signature Algorithms List Length: 18 bytes
   
   // Modern signature algorithms
   *ptr++ = 0x04; *ptr++ = 0x03;           // ecdsa_secp256r1_sha256
   *ptr++ = 0x08; *ptr++ = 0x04;           // rsa_pss_rsae_sha256
   // ... additional signature algorithms
   ```

9. **Length Calculation and Backfill**:
   ```c
   // Calculate total extension length
   uint16_t ext_total_len = ptr - ext_len_ptr - 2;
   ext_len_ptr[0] = (ext_total_len >> 8) & 0xFF;
   ext_len_ptr[1] = ext_total_len & 0xFF;
   
   // Calculate handshake message length (24-bit)
   uint32_t handshake_len = ptr - handshake_len_ptr - 3;
   handshake_len_ptr[0] = (handshake_len >> 16) & 0xFF;
   handshake_len_ptr[1] = (handshake_len >> 8) & 0xFF;
   handshake_len_ptr[2] = handshake_len & 0xFF;
   
   // Calculate TLS record length
   uint16_t record_len = ptr - record_len_ptr - 2;
   record_len_ptr[0] = (record_len >> 8) & 0xFF;
   record_len_ptr[1] = record_len & 0xFF;
   
   *length = ptr - buffer;  // Total message length
   ```

#### `parse_server_hello()`
This function analyzes the server's response to determine if PQC was negotiated.

```c
bool parse_server_hello(const uint8_t* data, size_t length, pqc_result_t* result);
```

**TLS Alert Handling**:
```c
if (*ptr == 0x15) {  // TLS Alert content type
    // Decode alert details
    ptr++;
    uint16_t version = read_uint16(ptr);     // TLS version
    ptr += 2;
    uint16_t alert_length = read_uint16(ptr); // Alert message length
    ptr += 2;
    
    uint8_t alert_level = *ptr++;            // Warning(1) or Fatal(2)
    uint8_t alert_description = *ptr;        // Specific error code
    
    // Map alert codes to human-readable descriptions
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
        // ... additional alert codes
    }
}
```

**ServerHello Parsing**:
```c
// Skip to extensions section
ptr += 2;  // Server version
ptr += 32; // Server random
uint8_t session_id_length = *ptr++;
ptr += session_id_length;  // Skip session ID

uint16_t cipher_suite = read_uint16(ptr);  // Negotiated cipher suite
ptr += 2;

// Store cipher suite for user info
snprintf(result->cipher_suite, sizeof(result->cipher_suite), "0x%04x", cipher_suite);

ptr++; // Compression method

// Parse extensions
uint16_t extensions_length = read_uint16(ptr);
ptr += 2;
const uint8_t* extensions_end = ptr + extensions_length;

while (ptr < extensions_end - 4) {
    uint16_t ext_type = read_uint16(ptr);
    ptr += 2;
    uint16_t ext_length = read_uint16(ptr);
    ptr += 2;
    
    if (ext_type == 0x0033) {  // key_share extension
        if (ext_length >= 2) {
            uint16_t key_exchange_group = read_uint16(ptr);
            if (key_exchange_group == X25519MLKEM768_GROUP_ID) {
                // SUCCESS! Server negotiated PQC
                result->pqc_supported = true;
                strcpy(result->algorithm, "X25519MLKEM768");
                return true;
            }
        }
    }
    
    ptr += ext_length;  // Move to next extension
}
```

#### `detect_pqc_support()` - Main Function
```c
pqc_result_t detect_pqc_support(const char* hostname, int port, int timeout_ms);
```

**Complete Process:**
1. **Initialize result structure**:
   ```c
   pqc_result_t result = {0};  // Zero-initialize all fields
   uint64_t start_time = get_time_ms();
   ```

2. **Establish TCP connection**:
   ```c
   int sockfd = create_tcp_connection(hostname, port, timeout_ms);
   if (sockfd < 0) {
       snprintf(result.error_message, sizeof(result.error_message),
               "Failed to connect to %s:%d (%s)", hostname, port, strerror(errno));
       result.success = false;
       return result;
   }
   ```

3. **Create and send ClientHello**:
   ```c
   uint8_t client_hello[4096];  // Buffer for TLS message
   size_t client_hello_length;
   
   if (!create_tls_client_hello(client_hello, &client_hello_length, hostname)) {
       strcpy(result.error_message, "Failed to create ClientHello");
       result.success = false;
       close(sockfd);
       return result;
   }
   
   ssize_t sent = send(sockfd, client_hello, client_hello_length, 0);
   if (sent != (ssize_t)client_hello_length) {
       snprintf(result.error_message, sizeof(result.error_message),
               "Failed to send ClientHello: %s", strerror(errno));
       result.success = false;
       close(sockfd);
       return result;
   }
   ```

4. **Receive server response**:
   ```c
   uint8_t response[8192];  // Buffer for server response
   ssize_t received = recv(sockfd, response, sizeof(response), 0);
   if (received <= 0) {
       snprintf(result.error_message, sizeof(result.error_message),
               "Failed to receive ServerHello: %s", strerror(errno));
       result.success = false;
       close(sockfd);
       return result;
   }
   
   close(sockfd);  // Clean up connection
   ```

5. **Parse response and calculate timing**:
   ```c
   if (!parse_server_hello(response, received, &result)) {
       result.success = false;
       return result;
   }
   
   result.response_time_ms = (uint32_t)(get_time_ms() - start_time);
   result.success = true;
   return result;
   ```

#### `print_result()` - User Output
```c
void print_result(const pqc_result_t* result, const char* hostname, int port) {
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
```

#### `hex_dump()` - Debug Utility
```c
void hex_dump(const uint8_t* data, size_t length, const char* label) {
    printf("%s (%zu bytes):\n", label, length);
    for (size_t i = 0; i < length; i++) {
        if (i % 16 == 0) {
            printf("%04zx: ", i);  // Address offset
        }
        printf("%02x ", data[i]);   // Hex byte
        if (i % 16 == 15 || i == length - 1) {
            printf("\n");           // New line every 16 bytes
        }
    }
    printf("\n");
}
```

---

## File: `src/main.c`

### Purpose
Command-line interface, argument parsing, and user interaction.

### Function: `print_usage()`
```c
void print_usage(const char* program_name) {
    printf("PQC Detector - Post-Quantum Cryptography Detection Tool\n\n");
    printf("Usage: %s <hostname> [port] [options]\n\n", program_name);
    // ... detailed usage instructions
}
```

### Function: `main()`
**Variable Declarations:**
```c
const char* hostname = NULL;    // Target hostname from command line
int port = 443;                 // Default HTTPS port
int timeout_ms = 10000;         // Default 10-second timeout
bool verbose = false;           // Verbose output flag
```

**Command Line Parsing:**
```c
for (int i = 2; i < argc; i++) {
    if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
        print_usage(argv[0]);
        return 0;
    } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
        verbose = true;
    } else if (strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "--timeout") == 0) {
        if (i + 1 < argc) {
            timeout_ms = atoi(argv[++i]);
            if (timeout_ms <= 0) {
                fprintf(stderr, "Error: Invalid timeout value\n");
                return 1;
            }
        }
    }
    // ... additional argument parsing
}
```

**Main Execution:**
```c
// Perform PQC detection
pqc_result_t result = detect_pqc_support(hostname, port, timeout_ms);

// Print results
print_result(&result, hostname, port);

// Verbose output
if (verbose && result.success) {
    printf("\nTechnical details:\n");
    if (strlen(result.algorithm) > 0) {
        printf("  Algorithm: %s\n", result.algorithm);
    }
    if (strlen(result.cipher_suite) > 0) {
        printf("  Cipher Suite: %s\n", result.cipher_suite);
    }
    printf("  Response Time: %ums\n", result.response_time_ms);
}

// Return appropriate exit code
return result.pqc_supported ? 0 : 1;  // 0 = PQC supported, 1 = not supported
```

---

## Key Modification Points

### Adding New PQC Algorithms
To support additional PQC algorithms:

1. **Add constant to `pqc_detector.h`**:
   ```c
   #define KYBER512_GROUP_ID    0x023A  // Example new algorithm
   ```

2. **Update `create_tls_client_hello()`** to include new group:
   ```c
   // In supported_groups extension
   write_uint16(ptr, KYBER512_GROUP_ID);  // Add new algorithm
   ptr += 2;
   ```

3. **Update `parse_server_hello()`** to detect new algorithm:
   ```c
   if (key_exchange_group == KYBER512_GROUP_ID) {
       result->pqc_supported = true;
       strcpy(result->algorithm, "Kyber512");
       return true;
   }
   ```

### Modifying Timeout Behavior
To change timeout handling:

1. **Adjust default in `main.c`**:
   ```c
   int timeout_ms = 15000;  // Change from 10000 to 15000
   ```

2. **Modify connection timeout in `create_tcp_connection()`**:
   ```c
   timeout.tv_sec = timeout_ms / 1000;        // Seconds
   timeout.tv_usec = (timeout_ms % 1000) * 1000;  // Microseconds
   ```

### Adding New TLS Extensions
To add support for additional TLS extensions:

1. **Define extension constant**:
   ```c
   #define TLS_EXT_NEW_EXTENSION  0x1234
   ```

2. **Add to `create_tls_client_hello()`**:
   ```c
   // New Extension
   write_uint16(ptr, TLS_EXT_NEW_EXTENSION);
   ptr += 2;
   write_uint16(ptr, extension_length);
   ptr += 2;
   // ... extension data
   ```

### Error Message Customization
All error messages are stored in the `error_message` field of `pqc_result_t`. To customize:

```c
snprintf(result.error_message, sizeof(result.error_message),
         "Custom error: %s failed with code %d", operation, error_code);
```

---

## Debug and Testing

### Enabling Debug Output
Compile with `-DDEBUG` to enable hex dump functionality:
```bash
make debug
```

This enables the `hex_dump()` calls in `detect_pqc_support()`:
```c
#ifdef DEBUG
hex_dump(client_hello, client_hello_length, "ClientHello being sent");
hex_dump(response, received, "Server response received");
#endif
```

### Testing Different Algorithms
The current implementation prioritizes X25519MLKEM768, but you can modify the supported_groups order to test fallback behavior.

---

This comprehensive guide covers every aspect of the PQC detector implementation. Use it to understand, modify, and maintain the codebase effectively.