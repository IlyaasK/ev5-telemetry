# tools/dbc_parser.py
#!/usr/bin/env python3

import cantools
import sys
from pathlib import Path

def generate_decoder(dbc_file, output_dir):
    """generate c++ decoder from dbc file"""
    
    db = cantools.database.load_file(dbc_file)
    
    header = """
// AUTO-GENERATED from {dbc_file}
// DO NOT EDIT MANUALLY

#ifndef CAN_DECODER_H
#define CAN_DECODER_H

#include <stdint.h>

struct SignalValue {{
    const char* name;
    float value;
    const char* unit;
}};

struct DecodedMessage {{
    uint16_t can_id;
    const char* message_name;
    SignalValue signals[32];
    uint8_t signal_count;
}};

""".format(dbc_file=dbc_file)
    
    # generate signal extraction functions
    decode_funcs = []
    
    for msg in db.messages:
        func = f"""
// decode message: {msg.name} (0x{msg.frame_id:X})
bool decode_{msg.name.lower()}(const uint8_t* data, DecodedMessage* out) {{
    out->can_id = 0x{msg.frame_id:X};
    out->message_name = "{msg.name}";
    out->signal_count = {len(msg.signals)};
    
"""
        
        for i, signal in enumerate(msg.signals):
            # calculate bit extraction
            start_byte = signal.start // 8
            start_bit = signal.start % 8
            
            if signal.length <= 8:
                # single byte extraction
                func += f"""
    // {signal.name}: start_bit={signal.start}, length={signal.length}
    uint8_t raw_{signal.name} = (data[{start_byte}] >> {start_bit}) & 0x{(1 << signal.length) - 1:02X};
    out->signals[{i}].name = "{signal.name}";
    out->signals[{i}].value = (float)raw_{signal.name} * {signal.scale}f + {signal.offset}f;
    out->signals[{i}].unit = "{signal.unit}";
"""
            else:
                # multi-byte extraction (little-endian)
                num_bytes = (signal.length + 7) // 8
                func += f"""
    // {signal.name}: multi-byte
    uint32_t raw_{signal.name} = 0;
"""
                for byte_idx in range(num_bytes):
                    func += f"    raw_{signal.name} |= ((uint32_t)data[{start_byte + byte_idx}] << {byte_idx * 8});\n"
                
                func += f"""    raw_{signal.name} = (raw_{signal.name} >> {start_bit}) & 0x{(1 << signal.length) - 1:X};
    out->signals[{i}].name = "{signal.name}";
    out->signals[{i}].value = (float)raw_{signal.name} * {signal.scale}f + {signal.offset}f;
    out->signals[{i}].unit = "{signal.unit}";
"""
        
        func += """
    return true;
}
"""
        decode_funcs.append(func)
    
    # generate dispatcher
    dispatcher = """
bool decode_can_message(uint16_t can_id, const uint8_t* data, DecodedMessage* out) {
    switch(can_id) {
"""
    
    for msg in db.messages:
        dispatcher += f"""        case 0x{msg.frame_id:X}:
            return decode_{msg.name.lower()}(data, out);
"""
    
    dispatcher += """        default:
            return false;  // unknown message
    }
}

#endif
"""
    
    # write output
    output_file = Path(output_dir) / "can_decoder.h"
    with open(output_file, 'w') as f:
        f.write(header)
        for func in decode_funcs:
            f.write(func)
        f.write(dispatcher)
    
    print(f"generated {output_file}")
    print(f"  {len(db.messages)} messages")
    print(f"  {sum(len(m.signals) for m in db.messages)} signals")

if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("usage: dbc_parser.py <input.dbc> <output_dir>")
        sys.exit(1)
    
    generate_decoder(sys.argv[1], sys.argv[2])
