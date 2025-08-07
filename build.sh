#!/bin/bash

# Build script for PQC Detector
# Supports multiple platforms and build configurations

set -e  # Exit on any error

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Default values
BUILD_TYPE="release"
VERBOSE=false
RUN_TESTS=false
DOCKER_BUILD=false

# Function to print colored output
print_status() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

print_success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# Function to show usage
show_usage() {
    echo "PQC Detector Build Script"
    echo ""
    echo "Usage: $0 [options]"
    echo ""
    echo "Options:"
    echo "  -d, --debug       Build with debug symbols"
    echo "  -r, --release     Build optimized release (default)"
    echo "  -t, --test        Run tests after building"
    echo "  -v, --verbose     Show verbose output"
    echo "  --docker          Build Docker image"
    echo "  -c, --clean       Clean before building"
    echo "  -h, --help        Show this help"
    echo ""
    echo "Examples:"
    echo "  $0                    # Release build"
    echo "  $0 -d -t             # Debug build with tests"
    echo "  $0 --docker          # Build Docker image"
    echo "  $0 -c -r -t          # Clean, release build, run tests"
}

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -d|--debug)
            BUILD_TYPE="debug"
            shift
            ;;
        -r|--release)
            BUILD_TYPE="release"
            shift
            ;;
        -t|--test)
            RUN_TESTS=true
            shift
            ;;
        -v|--verbose)
            VERBOSE=true
            shift
            ;;
        --docker)
            DOCKER_BUILD=true
            shift
            ;;
        -c|--clean)
            print_status "Cleaning build artifacts..."
            make clean
            shift
            ;;
        -h|--help)
            show_usage
            exit 0
            ;;
        *)
            print_error "Unknown option: $1"
            show_usage
            exit 1
            ;;
    esac
done

# Show build configuration
print_status "PQC Detector Build Configuration:"
echo "  Build Type: $BUILD_TYPE"
echo "  Run Tests: $RUN_TESTS"
echo "  Verbose: $VERBOSE"
echo "  Docker: $DOCKER_BUILD"
echo ""

# Check if we have required tools
print_status "Checking build requirements..."

if ! command -v gcc &> /dev/null; then
    print_error "gcc compiler not found. Please install gcc."
    exit 1
fi

if ! command -v make &> /dev/null; then
    print_error "make not found. Please install make."
    exit 1
fi

print_success "Build requirements satisfied"

# Docker build
if [[ "$DOCKER_BUILD" == true ]]; then
    print_status "Building Docker image..."
    
    if ! command -v docker &> /dev/null; then
        print_error "Docker not found. Please install Docker."
        exit 1
    fi
    
    docker build -t pqc-detector:latest .
    
    if [[ $? -eq 0 ]]; then
        print_success "Docker image built successfully"
        print_status "You can run it with: docker run --rm pqc-detector:latest www.cloudflare.com"
    else
        print_error "Docker build failed"
        exit 1
    fi
    
    exit 0
fi

# Native build
print_status "Building PQC Detector (native)..."

if [[ "$BUILD_TYPE" == "debug" ]]; then
    make debug
else
    make all
fi

if [[ $? -eq 0 ]]; then
    print_success "Build completed successfully"
else
    print_error "Build failed"
    exit 1
fi

# Run tests if requested
if [[ "$RUN_TESTS" == true ]]; then
    print_status "Running tests..."
    make test
    
    if [[ $? -eq 0 ]]; then
        print_success "All tests passed"
    else
        print_warning "Some tests may have failed (this could be due to network issues)"
    fi
fi

# Show final status
print_success "PQC Detector is ready!"
print_status "Usage examples:"
echo "  ./pqc-detector www.cloudflare.com"
echo "  ./pqc-detector www.google.com -v"
echo "  ./pqc-detector github.com 443 -t 5000"
echo ""
print_status "For help: ./pqc-detector -h"