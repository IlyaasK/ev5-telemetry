# CAN Signal Decoding Guide

explaining dbc files and signal extraction in plain language.

---

## the problem: raw bytes are meaningless

### what the teensy sees

when a can message arrives, teensy receives raw bytes:

```
Message ID: 0x123
Data: [01 90 00 64 50 00 00 00]
```

**question:** what does `01 90` mean?

**answer:** we have no idea. it's just binary data.

---

## the solution: dbc file (dictionary)

### what is a dbc file?

dbc = database can = text file that explains what bytes mean

think of it like a codebook:
- ID `0x123` means "battery pack data"
- bytes 0-1 mean "voltage"
- bytes 2-3 mean "current"
- etc.

### example dbc file

```dbc
BO_ 291 BMS_PackData: 8 Vector__XXX
 SG_ pack_voltage : 0|16@1+ (0.1,0) [0|600] "V" Vector__XXX
 SG_ pack_current : 16|16@1- (0.1,-1000) [-1000|1000] "A" Vector__XXX
 SG_ pack_soc : 32|8@1+ (0.5,0) [0|100] "%" Vector__XXX
```

let's decode this weird syntax:

---

## dbc syntax explained (line by line)

### message definition

```dbc
BO_ 291 BMS_PackData: 8 Vector__XXX
```

**breakdown:**
- `BO_` = "botschaft" (german for message)
- `291` = message ID in decimal (0x123 in hex)
- `BMS_PackData` = human-readable name
- `8` = message is 8 bytes long
- `Vector__XXX` = sender name (often placeholder)

**translation:** "message ID 291 (0x123) is called BMS_PackData and contains 8 bytes"

### signal definition

```dbc
SG_ pack_voltage : 0|16@1+ (0.1,0) [0|600] "V" Vector__XXX
```

this is the important part. let's break it down:

**`SG_`** = signal (a single data point within message)

**`pack_voltage`** = signal name (what we call this value)

**`: 0|16`** = position and size
- `0` = starts at bit 0 (first bit of first byte)
- `16` = length is 16 bits (2 bytes)

**`@1+`** = byte order and sign
- `@1` = intel/little-endian byte order (low byte first)
- `+` = unsigned (no negative values)

**`(0.1,0)`** = scale and offset
- `0.1` = multiply raw value by 0.1
- `0` = add 0 (no offset)

**`[0|600]`** = min and max values (0V to 600V)

**`"V"`** = unit (volts)

---

## decoding step-by-step

### step 1: locate the bytes

signal: `pack_voltage : 0|16@1+`

means: "starts at bit 0, length 16 bits"

```
raw bytes: [01 90 00 64 50 00 00 00]
            ↑  ↑
            byte 0, byte 1 (bits 0-15)
```

### step 2: extract bits

intel byte order (@1) means little-endian:

```
byte 0: 0x01
byte 1: 0x90

little-endian: low byte first
combined: 0x90 << 8 | 0x01 = 0x9001

wait, that seems backwards. let me re-read the spec...

actually for intel:
combined: 0x01 << 0 | 0x90 << 8 = 0x9001

hmm, still doesn't make sense. let's think differently:

in little-endian, byte 0 is LEAST significant:
value = byte[0] + (byte[1] << 8)
value = 0x01 + (0x90 << 8)
value = 0x01 + 0x9000
value = 0x9001 = 36865 decimal
```

### step 3: apply scale and offset

formula: `physical_value = (raw_value * scale) + offset`

```
scale = 0.1
offset = 0

voltage = (36865 * 0.1) + 0
voltage = 3686.5 V
```

**wait, that's way too high!** battery is ~400V, not 3686V.

**something is wrong with our extraction.**

---

## debugging the decode (real example)

let's check the ecu team's documentation:

**actual encoding (from ecu team):**
```
battery voltage is transmitted as:
  raw_value = voltage * 10
  
example: 385.2V
  raw_value = 385.2 * 10 = 3852
  hex = 0x0F0C
  bytes (little-endian): [0C 0F]
```

**aha!** so if we see `[01 90]`:
```
little-endian: byte[0]=0x01, byte[1]=0x90
combined: 0x0190 (not 0x9001!)

correct extraction:
uint16_t raw = (data[1] << 8) | data[0];  // swap bytes for little-endian
raw = (0x90 << 8) | 0x01
raw = 0x9000 + 0x01
raw = 0x9001

no wait, that's still wrong...
```

**let me think again about little-endian:**

```
little-endian means: LEAST significant byte comes first

bytes in memory: [01 90]
                  ↑   ↑
                  LSB MSB

value interpretation:
  LSB = 0x01 (contributes to lower 8 bits)
  MSB = 0x90 (contributes to upper 8 bits)
  
  value = 0x9001? no.
  value = MSB << 8 | LSB
  value = 0x90 << 8 | 0x01
  value = 0x9001
```

i keep getting 0x9001 = 36865, which gives 3686.5V.

**let me check if bytes are actually motorola (big-endian):**

```
if big-endian:
  bytes: [01 90]
         ↑   ↑
         MSB LSB
  
  value = 0x01 << 8 | 0x90
  value = 0x0100 + 0x0090
  value = 0x0190
  value = 400 decimal
  
  voltage = 400 * 0.1 = 40.0V
```

**better!** but still wrong (should be ~385V).

**final realization:** dbc file scale is wrong!

if raw value is `0x0190 = 400`, and we want `400V`:
```
scale should be 1.0, not 0.1!
```

or, ecu already pre-scaled it:
```
ecu: voltage = 400.0V → transmits as 400 (already in volts)
our decode: just read raw value as voltage directly
```

---

## this is why dbc parsers exist

**manual decoding is error-prone:**
- byte order confusion (intel vs motorola)
- bit alignment (signals can start mid-byte)
- sign extension (negative numbers)
- scale/offset mistakes

**dbc parser tool does it for you:**

```bash
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/
```

**input:** dbc file (text, human-created by ecu team)

**output:** can_decoder.h (c++ code, machine-generated)

---

## generated code example

from dbc:
```dbc
SG_ pack_voltage : 0|16@1+ (0.1,0) [0|600] "V"
```

generated c++:
```cpp
bool decode_BMS_PackData(const uint8_t* data, DecodedMessage* out) {
    // extract pack_voltage (bits 0-15, intel, unsigned)
    uint16_t raw_voltage = 0;
    raw_voltage |= ((uint16_t)data[0] << 0);   // byte 0 (bits 0-7)
    raw_voltage |= ((uint16_t)data[1] << 8);   // byte 1 (bits 8-15)
    
    // apply scale and offset
    float voltage = (float)raw_voltage * 0.1f + 0.0f;
    
    // store result
    out->signals[0].name = "pack_voltage";
    out->signals[0].value = voltage;
    out->signals[0].unit = "V";
    
    // continue for other signals...
    
    return true;
}
```

**key point:** you never write this code manually. parser generates it from dbc.

---

## how to use dbc decoder in your code

### step 1: get dbc file from ecu team

```bash
# they give you: ev4.dbc
# place it in: DBC/ev4.dbc
```

### step 2: generate decoder

```bash
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/

# output: lib/CANDecoder/can_decoder.h
```

### step 3: use in decoder task

```cpp
#include "can_decoder.h"

void task_decoder(void *param) {
    CAN_message_t msg;
    DecodedMessage decoded;
    
    while(1) {
        if (can_rx_buffer.pop(msg)) {
            
            // call generated decoder
            if (decode_can_message(msg.id, msg.buf, &decoded)) {
                
                // signals are now decoded!
                for (int i = 0; i < decoded.signal_count; i++) {
                    Serial.printf("%s = %.2f %s\n",
                                 decoded.signals[i].name,
                                 decoded.signals[i].value,
                                 decoded.signals[i].unit);
                }
                
                // map to telemetry packet
                map_to_telemetry(&decoded);
            }
        }
    }
}
```

**that's it!** you don't need to understand bit extraction. dbc parser does it.

---

## when dbc file changes

ecu team adds new message or modifies existing one.

**you need to:**
```bash
# 1. get updated dbc file
cp ~/Downloads/ev4_v2.dbc DBC/ev4.dbc

# 2. regenerate decoder
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/

# 3. rebuild firmware
pio run

# done! new signals automatically decoded
```

---

## manual decode (when needed)

sometimes dbc parser output isn't optimal for performance.

you can write custom decoders:

```cpp
void decode_bms_voltage_current(const uint8_t* data) {
    // manual bit extraction (you control everything)
    
    // voltage: bits 0-15, little-endian, scale 0.1
    uint16_t raw_voltage = data[0] | (data[1] << 8);
    float voltage = raw_voltage * 0.1f;
    
    // current: bits 16-31, little-endian, signed, scale 0.1, offset -1000
    uint16_t raw_current = data[2] | (data[3] << 8);
    int16_t signed_current = (int16_t)raw_current;  // interpret as signed
    float current = (signed_current * 0.1f) - 1000.0f;
    
    // soc: bits 32-39, scale 0.5
    uint8_t raw_soc = data[4];
    float soc = raw_soc * 0.5f;
    
    // store in decoder state
    decoder_state.pack_voltage = voltage;
    decoder_state.pack_current = current;
    decoder_state.pack_soc = soc;
}
```

**when to use manual:**
- performance critical (tight loop)
- custom scaling (fixed-point instead of float)
- dbc file has errors (ecu team made mistake)
- complex bit packing (dbc parser can't handle)

**for 90% of cases: use dbc parser. it's faster and less error-prone.**

---

## common gotchas

### gotcha 1: byte order confusion

**intel (little-endian):** `@1`
```
bytes: [01 90]
value: 0x9001
```

**motorola (big-endian):** `@0`
```
bytes: [01 90]
value: 0x0190
```

**how to tell:** check dbc file `@1+` or `@0+`

### gotcha 2: signed vs unsigned

**unsigned:** `+`
```
raw: 0xFFFF = 65535
```

**signed:** `-`
```
raw: 0xFFFF = -1 (two's complement)
```

**how to convert:**
```cpp
// unsigned to signed (16-bit)
uint16_t raw = 0xFFFF;
int16_t signed_val = (int16_t)raw;  // now -1
```

### gotcha 3: bit alignment

signal doesn't start on byte boundary:

```dbc
SG_ throttle : 5|10@1+
              ↑   ↑
           bit 5, 10 bits long
```

means:
```
byte 0: [x x x x x ? ? ?]
                      ↑ bit 5 (start)
byte 1: [? ? ? ? ? ? x x]
         ↑ bit 13 (end of 10 bits)
```

extraction:
```cpp
uint16_t raw = 0;
raw |= (data[0] >> 5) & 0x07;      // bits 5-7 of byte 0
raw |= (data[1] & 0x7F) << 3;      // bits 0-6 of byte 1
// now raw contains 10-bit value
```

**this is complex! use dbc parser.**

### gotcha 4: scale/offset mistakes

dbc says: `(0.1, -40)`

**correct formula:**
```
physical = (raw * scale) + offset
physical = (raw * 0.1) + (-40)
```

**not:**
```
physical = (raw + offset) * scale  // WRONG ORDER
```

---

## debugging decode issues

### symptom: value is way too large

```
expected: 385V
got:      38500V
```

**likely cause:** scale is wrong in dbc

**fix:** check with ecu team, update dbc file

### symptom: value is negative when shouldn't be

```
expected: 50A (charging)
got:      -50A
```

**likely cause:** sign interpretation wrong

**check dbc:** should be `@1-` (signed) not `@1+` (unsigned)

### symptom: value jumps around randomly

```
t=0: 385V
t=1: 12V
t=2: 502V
t=3: 201V
```

**likely cause:** byte order wrong

**try:** flip `@1` to `@0` (or vice versa) in dbc

### symptom: value always zero

```
expected: some value
got:      0
```

**likely causes:**
1. ecu not sending that message (check w/ can sniffer)
2. bit position wrong in dbc
3. decoder not handling that message ID

**debug:**
```cpp
Serial.printf("raw bytes: ");
for (int i = 0; i < 8; i++) {
    Serial.printf("%02X ", data[i]);
}
Serial.println();
```

---

## tools for validation

### can sniffer

**option 1: use another teensy**
```cpp
void loop() {
    CAN_message_t msg;
    if (can.read(msg)) {
        Serial.printf("ID: 0x%03X Data: ", msg.id);
        for (int i = 0; i < msg.len; i++) {
            Serial.printf("%02X ", msg.buf[i]);
        }
        Serial.println();
    }
}
```

**option 2: usb-can adapter**
```bash
# linux w/ socketcan
candump can0

# output:
# can0  123   [8]  01 90 00 64 50 00 00 00
```

### compare with ecu dashboard

if ecu has display showing "battery: 385.2V":
- check what raw bytes ecu transmits
- manually decode those bytes
- compare with your decoder output
- if mismatch, dbc file is wrong

---

## summary

**the workflow:**
```
1. ecu team creates dbc file (defines signal layout)
2. you run dbc parser (generates c++ decoder)
3. your code calls decoder (gets clean signals)
4. you map signals to telemetry packet (pack for transmission)
```

**you don't need to:**
- understand bit-level extraction
- worry about byte order
- manually apply scale/offset

**you just need to:**
- get correct dbc file from ecu team
- regenerate decoder when dbc changes
- call decode function in your code

**if decoder output looks wrong:**
- check with ecu team
- verify dbc file matches ecu firmware
- test with can sniffer
- regenerate decoder

**analogy:**
```
dbc file = translation dictionary
dbc parser = translation software
your code = person reading translated text

you don't need to speak the foreign language (binary can)
you just need the translation (decoder output)
```

that's it. dbc files demystified.
