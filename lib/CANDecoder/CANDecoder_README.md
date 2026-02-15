# CANDecoder Library

auto-generated can message decoder from dbc files.

---

## what is this?

this directory contains **auto-generated c++ code** that decodes can bus messages.

**you should NOT edit these files manually.** they are regenerated whenever the dbc file changes.

---

## how it works

### step 1: ecu team creates dbc file

```dbc
BO_ 291 BMS_PackData: 8 Vector__XXX
 SG_ pack_voltage : 0|16@1+ (0.1,0) [0|600] "V"
 SG_ pack_current : 16|16@1- (0.1,-1000) [-1000|1000] "A"
 SG_ pack_soc : 32|8@1+ (0.5,0) [0|100] "%"
```

this defines:
- message ID 291 (0x123 in hex)
- contains voltage, current, soc signals
- specifies bit positions, scales, units

### step 2: run dbc parser

```bash
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/
```

### step 3: parser generates can_decoder.h

```cpp
// AUTO-GENERATED - DO NOT EDIT

bool decode_BMS_PackData(const uint8_t* data, DecodedMessage* out) {
    // extract voltage (bits 0-15)
    uint16_t raw_voltage = data[0] | (data[1] << 8);
    out->signals[0].value = raw_voltage * 0.1f;
    out->signals[0].name = "pack_voltage";
    
    // extract current (bits 16-31, signed)
    uint16_t raw_current = data[2] | (data[3] << 8);
    int16_t signed_current = (int16_t)raw_current;
    out->signals[1].value = (signed_current * 0.1f) - 1000.0f;
    out->signals[1].name = "pack_current";
    
    // ... etc
}

bool decode_can_message(uint16_t can_id, const uint8_t* data, 
                       DecodedMessage* out) {
    switch(can_id) {
        case 0x123:
            return decode_BMS_PackData(data, out);
        // ... other messages
        default:
            return false;
    }
}
```

### step 4: your code uses it

```cpp
#include "can_decoder.h"

CAN_message_t msg;
DecodedMessage decoded;

if (decode_can_message(msg.id, msg.buf, &decoded)) {
    for (int i = 0; i < decoded.signal_count; i++) {
        Serial.printf("%s = %.2f %s\n",
                     decoded.signals[i].name,
                     decoded.signals[i].value,
                     decoded.signals[i].unit);
    }
}
```

---

## when to regenerate

**always regenerate when:**
- ecu team updates dbc file
- new can messages added
- signal definitions change
- scale factors corrected

**command:**
```bash
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/
```

**then rebuild firmware:**
```bash
pio run
```

---

## file structure

```
lib/CANDecoder/
├── README.md          # this file
└── can_decoder.h      # generated decoder (appears after running parser)
```

**after running parser:**
```
lib/CANDecoder/
├── README.md
└── can_decoder.h      # <-- auto-generated, ~500-2000 lines
```

---

## what if dbc file is missing?

if you don't have a dbc file yet:

**option 1: get from ecu team**
```
ask ecu lead for latest .dbc file
place in: DBC/ev4.dbc
```

**option 2: create minimal placeholder**
```dbc
VERSION ""

BO_ 291 TestMessage: 8 Vector__XXX
 SG_ test_signal : 0|16@1+ (1,0) [0|100] "" Vector__XXX
```

save as `DBC/ev4.dbc`, then regenerate.

---

## troubleshooting

### error: can_decoder.h not found

**cause:** decoder not generated yet

**fix:**
```bash
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/
```

### error: unknown CAN ID 0x456

**cause:** message not in dbc file

**fix:**
- check if ecu actually sends that message
- ask ecu team to add to dbc
- regenerate decoder

### signals have wrong values

**cause:** dbc file has incorrect scale/offset

**fix:**
- verify with ecu team
- test with known values (e.g., 400V battery)
- update dbc file
- regenerate

---

## advanced: manual decoder

if you need custom decoding (performance, special handling):

create `lib/CANDecoder/manual_decoder.h`:

```cpp
#ifndef MANUAL_DECODER_H
#define MANUAL_DECODER_H

// custom high-performance decoder
inline void decode_bms_fast(const uint8_t* data, 
                           uint16_t* voltage_out, 
                           int16_t* current_out) {
    *voltage_out = data[0] | (data[1] << 8);
    *current_out = (int16_t)(data[2] | (data[3] << 8));
}

#endif
```

use in decoder.cpp:
```cpp
#include "manual_decoder.h"

// fast path for critical messages
uint16_t voltage_raw;
int16_t current_raw;
decode_bms_fast(msg.buf, &voltage_raw, &current_raw);
```

---

## version control

**do NOT commit can_decoder.h to git** (it's generated)

add to `.gitignore`:
```
lib/CANDecoder/can_decoder.h
```

**do commit:**
- DBC/*.dbc files (source of truth)
- tools/dbc_parser.py (generator)
- lib/CANDecoder/README.md (this file)

team members regenerate locally when needed.

---

## summary

```
DBC file (source) → parser (tool) → can_decoder.h (generated) → firmware (uses it)

you maintain:  DBC file
parser creates: can_decoder.h
you use:        decode_can_message()

don't edit generated code, edit dbc file instead.
```
