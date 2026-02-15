# EV5 Telemetry Build & Flash Guide

## Quick Start

```bash
# clone repo
git clone https://github.com/your-team/ev5-telemetry
cd ev5-telemetry

# generate dbc decoder
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/

# build
pio run

# flash
pio run --target upload

# monitor
pio device monitor
```

---

## Build Methods

three approaches depending on your environment:

### Method 1: PlatformIO (Recommended)

**why platformio:**
- dependency management (auto-installs libraries)
- cross-platform (linux/mac/windows)
- command-line or vscode gui
- reproducible builds (same result every time)

**install platformio:**

option a: standalone cli
```bash
# install uv (fast package manager)
curl -LsSf https://astral.sh/uv/install.sh | sh

# create project venv
uv venv venv
source venv/bin/activate  # or venv\Scripts\activate on windows

# install platformio
uv pip install platformio

# verify
pio --version
# expected: PlatformIO Core, version 6.x.x
```

option b: vscode extension
```bash
# install vscode
code --version

# install extension
code --install-extension platformio.platformio-ide

# restart vscode
```

**setup udev rules (linux only):**
```bash
# allow non-root access to teensy
curl -fsSL https://www.pjrc.com/teensy/00-teensy.rules | sudo tee /etc/udev/rules.d/00-teensy.rules

# reload rules
sudo udevadm control --reload-rules
sudo udevadm trigger

# add yourself to dialout group
sudo usermod -a -G dialout $USER

# logout/login for group change to take effect
```

**install teensy loader cli:**
```bash
git clone https://github.com/PaulStoffregen/teensy_loader_cli
cd teensy_loader_cli
make
sudo cp teensy_loader_cli /usr/local/bin/

# verify
teensy_loader_cli --help
```

**project structure:**
```
ev5-telemetry/
├── platformio.ini       # build config
├── lib/                 # libraries
│   ├── CANDecoder/
│   ├── RingBuffer/
│   └── TelemetryProtocol/
├── src/                 # source code
│   ├── main.cpp
│   └── tasks/
├── include/             # headers
├── test/                # test scripts
└── tools/               # dbc parser, etc
```

**platformio.ini (complete):**
```ini
[env:teensy41]
platform = teensy
board = teensy41
framework = arduino

lib_deps = 
    tonton81/FlexCAN_T4@^1.0.0
    adafruit/RadioHead@^1.120
    greiman/SdFat@^2.2.0
    mikalhart/TinyGPSPlus@^1.0.3
    greiman/FreeRTOS_TEENSY4@^1.0.0

build_flags = 
    -D CORE_TEENSY
    -D USB_SERIAL
    -O3                   # optimize for speed
    -Wall                 # all warnings
    -Wextra
    -std=gnu++17          # c++17 standard
    -fno-exceptions       # disable exceptions (saves flash)
    -fno-rtti            # disable rtti (saves flash)

monitor_speed = 115200
monitor_filters = 
    time                  # add timestamps to output
    colorize             # color code messages

upload_protocol = teensy-cli
upload_port = /dev/ttyACM0

debug_tool = jlink       # if you have jlink
debug_init_break = tbreak setup
```

**build workflow:**

```bash
# 1. generate dbc decoder (do this first!)
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/

# verify generated file
ls -lh lib/CANDecoder/can_decoder.h

# 2. clean build (removes old artifacts)
pio run --target clean

# 3. build
pio run

# expected output:
# Building .pio/build/teensy41/src/main.cpp.o
# Building .pio/build/teensy41/src/tasks/can_rx.cpp.o
# ...
# Linking .pio/build/teensy41/firmware.elf
# Building .pio/build/teensy41/firmware.hex
# RAM:   [====      ]  42.1% (used 219584 bytes from 524288 bytes)
# Flash: [==        ]  18.3% (used 149392 bytes from 8126464 bytes)

# 4. flash to teensy
pio run --target upload

# when prompted:
# - press white button on teensy
# - led should blink during flash
# - auto-reboots when done

# 5. open serial monitor
pio device monitor --baud 115200

# to exit: ctrl+c
```

**incremental builds:**
```bash
# only rebuild changed files (faster)
pio run

# force full rebuild
pio run --target clean
pio run
```

**build for different environments:**
```ini
# add to platformio.ini for debug builds

[env:teensy41_debug]
extends = env:teensy41
build_flags = 
    ${env:teensy41.build_flags}
    -D DEBUG
    -g                    # debug symbols
    -O0                   # no optimization (easier debugging)

# build debug version
pio run -e teensy41_debug
```

**common build errors:**

error: `fatal error: can_decoder.h: No such file or directory`
```bash
# fix: generate dbc decoder first
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/
```

error: `undefined reference to 'FlexCAN_T4<CAN1>::begin()'`
```bash
# fix: library not installed
pio lib install "tonton81/FlexCAN_T4"
```

error: `region 'FLASH' overflowed by 45632 bytes`
```bash
# fix: firmware too large
# - enable link-time optimization: -flto
# - disable debug symbols: remove -g
# - remove unused features
```

---

### Method 2: Arduino IDE (Beginner-Friendly)

**why arduino ide:**
- gui interface (no command line)
- visual library manager
- integrated serial monitor
- familiar to beginners

**install arduino ide 2.x:**
```bash
# download from arduino.cc
wget https://downloads.arduino.cc/arduino-ide/arduino-ide_2.x.x_Linux_64bit.zip

# extract
unzip arduino-ide_2.x.x_Linux_64bit.zip

# run
./arduino-ide
```

**install teensyduino:**
```bash
# download from pjrc.com
wget https://www.pjrc.com/teensy/td_xxx/TeensyduinoInstall.linux64

# make executable
chmod +x TeensyduinoInstall.linux64

# run installer
./TeensyduinoInstall.linux64

# follow prompts, install to arduino ide directory
```

**configure arduino ide:**
```
file → preferences
├─ additional boards manager urls:
│  https://www.pjrc.com/teensy/package_teensy_index.json
└─ click ok

tools → board → boards manager
├─ search "teensy"
├─ install "Teensy by Paul Stoffregen"
└─ close

tools → board → teensy → teensy 4.1
tools → usb type → serial
tools → cpu speed → 600 mhz
tools → optimize → faster
tools → port → /dev/ttyACM0 (or COM3 on windows)
```

**install libraries:**
```
sketch → include library → manage libraries

search and install:
├─ FlexCAN_T4 (by tonton81)
├─ RadioHead (by adafruit)
├─ SdFat (by greiman)
├─ TinyGPSPlus (by mikalhart)
└─ FreeRTOS_TEENSY4 (by greiman)
```

**project structure (arduino):**
```
ev5_telemetry/
├── ev5_telemetry.ino         # main file (rename main.cpp)
├── telemetry_protocol.h
├── ring_buffer.h
├── can_decoder.h             # generated from dbc
├── tasks.h
└── tasks.cpp

note: arduino requires all files in same directory
```

**convert platformio project to arduino:**
```bash
# create arduino sketch folder
mkdir ev5_telemetry

# copy and rename main
cp src/main.cpp ev5_telemetry/ev5_telemetry.ino

# copy headers
cp lib/TelemetryProtocol/*.h ev5_telemetry/
cp lib/RingBuffer/*.h ev5_telemetry/
cp lib/CANDecoder/*.h ev5_telemetry/

# copy task implementations
cat src/tasks/*.cpp > ev5_telemetry/tasks.cpp

# open in arduino
arduino-ide ev5_telemetry/ev5_telemetry.ino
```

**build workflow (arduino):**
```
1. open ev5_telemetry.ino
2. click verify button (checkmark icon)
   - compiles code
   - shows size: "Sketch uses 149392 bytes (1%) of program storage"
3. click upload button (right arrow icon)
   - press button on teensy when prompted
   - progress bar shows flash progress
4. click serial monitor button (magnifying glass icon)
   - set baud rate: 115200
   - should see boot messages
```

**arduino ide shortcuts:**
```
ctrl+r : verify (compile)
ctrl+u : upload
ctrl+shift+m : serial monitor
ctrl+t : auto-format code
ctrl+/ : toggle comment
```

---

### Method 3: Makefile (Advanced/CI)

**why makefile:**
- minimal dependencies
- reproducible builds
- ci/cd integration
- full control over compiler flags

**prerequisites:**
```bash
# install arm toolchain
sudo apt install gcc-arm-none-eabi binutils-arm-none-eabi

# verify
arm-none-eabi-gcc --version
```

**Makefile:**
```makefile
# Makefile for EV5 Telemetry

# tools
CC = arm-none-eabi-gcc
CXX = arm-none-eabi-g++
LD = arm-none-eabi-ld
OBJCOPY = arm-none-eabi-objcopy
SIZE = arm-none-eabi-size

# teensy 4.1 config
MCU = cortex-m7
F_CPU = 600000000
ARDUINO = /path/to/arduino-1.8.19
TEENSY = $(ARDUINO)/hardware/teensy/avr

# compiler flags
CFLAGS = -Wall -g -Os -mcpu=$(MCU) -mthumb -mfloat-abi=hard -mfpu=fpv5-d16
CFLAGS += -DF_CPU=$(F_CPU) -DTEENSYDUINO=159 -DARDUINO=10819
CFLAGS += -D__IMXRT1062__ -DUSB_SERIAL -DLAYOUT_US_ENGLISH

CXXFLAGS = $(CFLAGS) -std=gnu++17 -fno-exceptions -fno-rtti -felide-constructors

LDFLAGS = -Os -Wl,--gc-sections,--relax -mcpu=$(MCU) -mthumb
LDFLAGS += -T$(TEENSY)/cores/teensy4/imxrt1062.ld

# include paths
INCLUDES = -I$(TEENSY)/cores/teensy4
INCLUDES += -I$(TEENSY)/libraries/FlexCAN_T4
INCLUDES += -I./lib/TelemetryProtocol
INCLUDES += -I./lib/RingBuffer
INCLUDES += -I./lib/CANDecoder

# source files
SRC = src/main.cpp
SRC += src/tasks/can_rx.cpp
SRC += src/tasks/decoder.cpp
SRC += src/tasks/radio_tx.cpp
SRC += src/tasks/sd_logger.cpp
SRC += src/tasks/watchdog.cpp

# teensy core files
CORE = $(TEENSY)/cores/teensy4
SRC += $(CORE)/main.cpp
SRC += $(CORE)/usb.c
SRC += $(CORE)/analog.c
# ... (add all required core files)

OBJ = $(SRC:.cpp=.o)
OBJ := $(OBJ:.c=.o)

TARGET = firmware

all: $(TARGET).hex

$(TARGET).elf: $(OBJ)
	$(CXX) $(LDFLAGS) -o $@ $^
	$(SIZE) $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

%.o: %.c
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

flash: $(TARGET).hex
	teensy_loader_cli --mcu=TEENSY41 -w -v $<

clean:
	rm -f $(OBJ) $(TARGET).elf $(TARGET).hex

.PHONY: all flash clean
```

**build:**
```bash
# compile
make

# flash
make flash

# clean
make clean
```

---

## Flash Process Details

### teensy bootloader

teensy uses halfkay bootloader:

**entering bootloader mode:**
1. press white button on teensy
2. orange led turns on (bootloader active)
3. upload firmware
4. teensy auto-reboots and runs new code

**manual reboot (if hung):**
1. press white button
2. if unresponsive, power cycle

**bootloader led codes:**
- fast blink: ready for upload
- slow blink: uploading
- solid on: upload failed
- solid off: running user code

### upload methods

**method a: teensy loader gui (windows/mac)**
```
1. open teensy loader application
2. file → open hex file
3. click program button
4. press button on teensy
5. wait for "reboot ok"
```

**method b: teensy_loader_cli (linux)**
```bash
teensy_loader_cli --mcu=TEENSY41 -w -v firmware.hex

# flags:
# --mcu: target microcontroller
# -w: wait for device (auto-detects when pressed)
# -v: verbose output
```

**method c: platformio (automatic)**
```bash
pio run --target upload
# automatically calls teensy_loader_cli
```

### firmware verification

after flashing:
```bash
# open serial monitor immediately
pio device monitor --baud 115200

# expected boot sequence:
=== EV5 TELEMETRY SYSTEM ===
build: Feb 14 2026 14:32:10
init can...ok
init lora...ok
init sd...ok
creating tasks...
[CAN_RX] task started
```

if no output:
- wrong baud rate? (try 9600, 115200)
- wrong port? (`ls /dev/tty*` to find teensy)
- code crashed? (check for compilation warnings)

### recovery from bad flash

if teensy won't boot:

**1. restore button method:**
```
- press and hold white button
- press and release red button (if present)
- release white button
- should enter bootloader
```

**2. power cycle method:**
```
- disconnect usb
- wait 10 seconds
- reconnect usb while holding white button
```

**3. blink test (verify hardware):**
```cpp
// flash minimal blink sketch
void setup() {
    pinMode(13, OUTPUT);
}

void loop() {
    digitalWrite(13, HIGH);
    delay(500);
    digitalWrite(13, LOW);
    delay(500);
}
```

if blink works, teensy is ok, issue is in your code.

---

## Optimizing Build Size

**baseline sizes:**
```
firmware.elf: ~180 KB
firmware.hex: ~150 KB
ram usage: ~220 KB
```

if approaching limits:

**1. enable link-time optimization:**
```ini
# platformio.ini
build_flags = 
    -flto                 # link-time optimization
    -ffunction-sections   # separate functions
    -fdata-sections       # separate data
```

**2. reduce debug output:**
```cpp
// add to platformio.ini
build_flags = 
    -D DISABLE_LOGGING    # remove Serial.printf calls

// in code
#ifndef DISABLE_LOGGING
    Serial.printf("...");
#endif
```

**3. use flash strings:**
```cpp
// bad: stores string in ram
Serial.println("hello world");

// good: stores string in flash
Serial.println(F("hello world"));
```

**4. optimize data structures:**
```cpp
// before: 4 bytes per flag
bool flag1, flag2, flag3, flag4;

// after: 1 byte for 8 flags
uint8_t flags;
#define FLAG1 (1<<0)
#define FLAG2 (1<<1)
```

**5. analyze size:**
```bash
# show section sizes
arm-none-eabi-size firmware.elf

# output:
#    text    data     bss     dec     hex filename
#  149392    2200   17824  169416   295d8 firmware.elf

# text = flash (code + const data)
# data = initialized ram
# bss = uninitialized ram

# find largest symbols
arm-none-eabi-nm --size-sort -C firmware.elf | tail -20
```

---

## CI/CD Integration

**github actions workflow:**

```yaml
# .github/workflows/build.yml

name: Build Firmware

on: [push, pull_request]

jobs:
  build:
    runs-on: ubuntu-latest
    
    steps:
    - uses: actions/checkout@v3
    
    - name: Set up Python
      uses: actions/setup-python@v4
      with:
        python-version: '3.10'
    
    - name: Install PlatformIO
      run: |
        pip install platformio
        
    - name: Generate DBC Decoder
      run: |
        python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/
        
    - name: Build Firmware
      run: |
        pio run
        
    - name: Archive Firmware
      uses: actions/upload-artifact@v3
      with:
        name: firmware
        path: .pio/build/teensy41/firmware.hex
        
    - name: Check Size
      run: |
        pio run --target size
```

---

## Troubleshooting

### build fails with "library not found"

```bash
# list installed libraries
pio lib list

# install missing library
pio lib install "library-name"

# update all libraries
pio lib update
```

### upload fails with "no teensy found"

```bash
# check if teensy connected
lsusb | grep Teensy

# check permissions
ls -l /dev/ttyACM0

# if permission denied, add to dialout group
sudo usermod -a -G dialout $USER
```

### compiler warnings about deprecated functions

```bash
# treat warnings as errors (good practice)
build_flags = -Werror

# or suppress specific warnings
build_flags = -Wno-deprecated-declarations
```

---

## Build Checklist

before flashing to competition car:

```
□ dbc decoder regenerated from latest dbc file
□ all compiler warnings resolved
□ firmware size <200 KB (leave headroom)
□ ram usage <300 KB
□ optimization level: -O3
□ debug symbols removed (unless debugging)
□ serial output minimized (or disabled for production)
□ version number updated in code
□ git commit with descriptive message
□ tested on bench before car
```

---

## Version Management

track firmware versions:

```cpp
// in main.cpp
#define FIRMWARE_VERSION "v1.2.3"
#define BUILD_DATE __DATE__
#define BUILD_TIME __TIME__

void setup() {
    Serial.printf("EV5 Telemetry %s\n", FIRMWARE_VERSION);
    Serial.printf("built: %s %s\n", BUILD_DATE, BUILD_TIME);
}
```

tag releases:
```bash
git tag -a v1.2.3 -m "release for competition xyz"
git push origin v1.2.3
```

---

## Further Reading

- [PlatformIO Docs](https://docs.platformio.org)
- [Teensy 4.1 Datasheet](https://www.pjrc.com/teensy/IMXRT1060RM.pdf)
- [ARM GCC Options](https://gcc.gnu.org/onlinedocs/gcc/ARM-Options.html)
