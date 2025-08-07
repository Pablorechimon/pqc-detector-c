#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pqc_detector.h"

void print_usage(const char* program_name) {
    printf("PQC Detector - Post-Quantum Cryptography Detection Tool\n\n");
    printf("Usage: %s <hostname> [port] [options]\n\n", program_name);
    printf("Arguments:\n");
    printf("  hostname    Target hostname to test (required)\n");
    printf("  port        Target port (default: 443)\n\n");
    printf("Options:\n");
    printf("  -t <ms>     Timeout in milliseconds (default: 10000)\n");
    printf("  -v          Verbose output\n");
    printf("  -h          Show this help\n\n");
    printf("Examples:\n");
    printf("  %s www.cloudflare.com\n", program_name);
    printf("  %s www.google.com 443 -t 5000\n", program_name);
    printf("  %s github.com -v\n\n", program_name);
    printf("Exit codes:\n");
    printf("  0    PQC supported\n");
    printf("  1    PQC not supported or error\n");
}

int main(int argc, char* argv[]) {
    const char* hostname = NULL;
    int port = 443;
    int timeout_ms = 10000;
    bool verbose = false;
    
    // Parse command line arguments
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }
    
    hostname = argv[1];
    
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
            } else {
                fprintf(stderr, "Error: -t requires a timeout value\n");
                return 1;
            }
        } else if (argv[i][0] != '-') {
            // Assume it's the port number if it's numeric
            int parsed_port = atoi(argv[i]);
            if (parsed_port > 0 && parsed_port <= 65535) {
                port = parsed_port;
            } else {
                fprintf(stderr, "Error: Invalid port number: %s\n", argv[i]);
                return 1;
            }
        } else {
            fprintf(stderr, "Error: Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }
    
    // Validate hostname
    if (strlen(hostname) == 0 || strlen(hostname) > 253) {
        fprintf(stderr, "Error: Invalid hostname\n");
        return 1;
    }
    
    if (verbose) {
        printf("PQC Detector v1.0\n");
        printf("Testing %s:%d for PQC support...\n", hostname, port);
        printf("Timeout: %dms\n", timeout_ms);
        printf("Algorithm to test: X25519MLKEM768\n\n");
    } else {
        printf("Testing %s:%d for PQC support...\n", hostname, port);
    }
    
    // Perform PQC detection
    pqc_result_t result = detect_pqc_support(hostname, port, timeout_ms);
    
    // Print results
    print_result(&result, hostname, port);
    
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
    if (!result.success) {
        if (verbose) {
            printf("Error: %s\n", result.error_message);
        }
        return 1;
    }
    
    return result.pqc_supported ? 0 : 1;
}