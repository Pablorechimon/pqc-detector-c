# Makefile for PQC Detector in C

CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c99 -D_DEFAULT_SOURCE -D_BSD_SOURCE
LDFLAGS = 

# Directories
SRCDIR = src
BUILDDIR = build
TARGET = pqc-detector

# Source files
SOURCES = $(SRCDIR)/main.c $(SRCDIR)/pqc_detector.c
OBJECTS = $(SOURCES:$(SRCDIR)/%.c=$(BUILDDIR)/%.o)

# Default target
all: $(TARGET)

# Create build directory
$(BUILDDIR):
	mkdir -p $(BUILDDIR)

# Compile source files
$(BUILDDIR)/%.o: $(SRCDIR)/%.c | $(BUILDDIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Link the executable
$(TARGET): $(OBJECTS)
	$(CC) $(OBJECTS) $(LDFLAGS) -o $@

# Clean build artifacts
clean:
	rm -rf $(BUILDDIR) $(TARGET)

# Install (optional)
install: $(TARGET)
	cp $(TARGET) /usr/local/bin/

# Uninstall
uninstall:
	rm -f /usr/local/bin/$(TARGET)

# Test with some common sites
test: $(TARGET)
	@echo "Testing PQC detection on various sites..."
	@echo ""
	@echo "=== Testing www.cloudflare.com (known PQC site) ==="
	./$(TARGET) www.cloudflare.com 443 -v
	@echo ""
	@echo "=== Testing www.google.com ==="
	./$(TARGET) www.google.com 443 -v
	@echo ""
	@echo "=== Testing github.com ==="
	./$(TARGET) github.com 443 -v

# Debug build
debug: CFLAGS += -g -DDEBUG
debug: $(TARGET)

# Static analysis (if available)
analyze:
	@if command -v cppcheck >/dev/null 2>&1; then \
		cppcheck --enable=all --std=c99 $(SRCDIR)/; \
	else \
		echo "cppcheck not found, skipping static analysis"; \
	fi

# Format code (if clang-format is available)
format:
	@if command -v clang-format >/dev/null 2>&1; then \
		clang-format -i $(SRCDIR)/*.c $(SRCDIR)/*.h; \
		echo "Code formatted"; \
	else \
		echo "clang-format not found, skipping formatting"; \
	fi

# Show help
help:
	@echo "PQC Detector Build System"
	@echo ""
	@echo "Available targets:"
	@echo "  all        Build the PQC detector (default)"
	@echo "  clean      Remove build artifacts"
	@echo "  debug      Build with debug symbols"
	@echo "  test       Run tests against common websites"
	@echo "  install    Install to /usr/local/bin"
	@echo "  uninstall  Remove from /usr/local/bin"
	@echo "  analyze    Run static analysis (requires cppcheck)"
	@echo "  format     Format source code (requires clang-format)"
	@echo "  help       Show this help message"
	@echo ""
	@echo "Usage examples:"
	@echo "  make                    # Build the detector"
	@echo "  make test               # Test on common sites"
	@echo "  make debug              # Build with debug info"
	@echo "  ./pqc-detector -h       # Show program help"

.PHONY: all clean install uninstall test debug analyze format help