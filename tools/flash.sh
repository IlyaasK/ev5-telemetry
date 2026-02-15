#!/bin/bash
# tools/flash.sh
# Automated firmware flash script

set -e  # exit on error

echo "╔═══════════════════════════════════════════════════╗"
echo "║       EV5 TELEMETRY - AUTOMATED FLASH             ║"
echo "╚═══════════════════════════════════════════════════╝"
echo ""

# check if platformio installed
if ! command -v pio &> /dev/null; then
    echo "❌ ERROR: platformio not found"
    echo "Install with: uv pip install platformio"
    exit 1
fi

# check if in correct directory
if [ ! -f "platformio.ini" ]; then
    echo "❌ ERROR: run this script from project root"
    exit 1
fi

# check if DBC file exists
if [ ! -f "DBC/ev4.dbc" ]; then
    echo "⚠ WARNING: DBC/ev4.dbc not found"
    echo "Decoder may be outdated"
fi

# regenerate DBC decoder
echo "[1/5] Regenerating DBC decoder..."
if [ -f "tools/dbc_parser.py" ] && [ -f "DBC/ev4.dbc" ]; then
    python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/
    echo "✓ DBC decoder generated"
else
    echo "⚠ Skipping DBC generation (files missing)"
fi

# clean build
echo ""
echo "[2/5] Cleaning previous build..."
pio run --target clean
echo "✓ Clean complete"

# build firmware
echo ""
echo "[3/5] Building firmware..."
pio run
if [ $? -ne 0 ]; then
    echo "❌ Build failed"
    exit 1
fi
echo "✓ Build successful"

# check firmware size
echo ""
echo "[4/5] Checking firmware size..."
pio run --target size

# flash to teensy
echo ""
echo "[5/5] Flashing to Teensy..."
echo "Press the white button on Teensy when prompted..."
pio run --target upload
if [ $? -ne 0 ]; then
    echo "❌ Flash failed"
    exit 1
fi

echo ""
echo "╔═══════════════════════════════════════════════════╗"
echo "║               FLASH COMPLETE                      ║"
echo "╚═══════════════════════════════════════════════════╝"
echo ""
echo "Next steps:"
echo "  1. Open serial monitor: pio device monitor"
echo "  2. Verify boot sequence"
echo "  3. Test with can_injector.py"
echo ""
