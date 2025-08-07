# Dockerfile for PQC Detector in C
# Minimal, efficient container for PQC detection

FROM alpine:latest

# Install build dependencies and runtime libraries
RUN apk add --no-cache \
    gcc \
    musl-dev \
    make \
    && rm -rf /var/cache/apk/*

# Create app directory
WORKDIR /app

# Copy source code
COPY src/ ./src/
COPY Makefile .
COPY README.md .

# Build the detector
RUN make clean && make

# Create non-root user for security
RUN adduser -D -s /bin/sh pqcuser
USER pqcuser

# Default entrypoint
ENTRYPOINT ["./pqc-detector"]

# Default command shows help
CMD ["-h"]

# Labels
LABEL maintainer="PQC Detector"
LABEL description="Lightweight Post-Quantum Cryptography Detection Tool"
LABEL version="1.0"

# Health check
HEALTHCHECK --interval=30s --timeout=10s --start-period=5s --retries=2 \
    CMD ./pqc-detector www.cloudflare.com -t 5000 || exit 1