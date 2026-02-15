# HaLow Integration Plan (14 Days)

you've bought halow hardware. here's how to integrate it fast.

---

## situation assessment

**hardware purchased:** wm1302 halow module ($120)
**deadline:** 14 days until deployment
**current system:** lora + xbee (working)
**goal:** integrate halow without breaking existing system

**risk:** halow integration might fail, need backup plan

---

## strategy: parallel development

**don't remove lora yet.** build dual-radio system, disable lora only if halow proves reliable.

```
week 1: halow bring-up (jayesh) + software prep (you)
week 2: testing + decision point + fallback if needed
```

---

## day-by-day plan

### days 1-2: hardware connection

**jayesh tasks:**
```
□ identify wm1302 pinout (check datasheet)
□ connect to teensy spi:
  - mosi → teensy pin 11
  - miso → teensy pin 12
  - sck  → teensy pin 13
  - cs   → teensy pin 10 (or any gpio)
  - rst  → teensy pin 8 (or any gpio)
  - 3.3v → teensy 3.3v out (verify current capacity)
  - gnd  → teensy gnd
□ verify spi communication (run spi scanner sketch)
□ mount temporarily (breadboard ok for now)
```

**parallel: software prep (you):**
```
□ copy halow_driver.h/.cpp to src/drivers/
□ add to platformio.ini:
  lib_deps = 
    ... existing ...
    SPI@^1.0.0
□ create halow_test.cpp (basic tx/rx test)
□ build and verify compiles (no errors)
```

**deliverable:** halow responds to spi commands, code compiles

### days 3-4: basic transmission

**jayesh tasks:**
```
□ configure halow as AP (access point mode)
  - ssid: "EV5_TELEMETRY"
  - password: "fsae2026"
  - channel: 1
□ verify halow broadcasts beacon
  - use wifi analyzer app (can detect 900mhz?)
  - or: use second halow module as station
□ transmit test packet from teensy
□ receive on pit laptop (second halow module)
```

**parallel: driver development (you):**
```
□ implement halow_driver::begin()
□ implement halow_driver::send()
□ add to main.cpp:
  #ifdef USE_HALOW
    HaLowDriver halow(10, 8);  // cs, rst
    halow.begin();
  #endif
□ test: send "hello world" packet every 1 sec
□ verify reception on pit side
```

**deliverable:** can transmit packets car → pit

### days 5-6: telemetry integration

**integration tasks:**
```
□ modify radio_tx.cpp:
  - add halow send alongside lora
  - if (halow.send(packet)) halow_count++;
  - keep lora active (parallel transmission)
□ modify main.cpp:
  - initialize both radios
  - don't remove lora code yet
□ test: run car w/ both radios transmitting
□ pit: verify receiving from both sources
```

**validation:**
```
□ telemetry_receiver.py sees halow packets
□ influxdb receives data from halow source
□ marple shows data (verify in dashboard)
□ compare lora vs halow:
  - packet loss %
  - latency (timestamp diff)
  - rssi values
```

**deliverable:** dual-radio system operational

### day 7: range testing

**field test:**
```
□ go to parking lot or track
□ setup:
  - car at start
  - pit laptop at 100m, 300m, 500m, 800m, 1km
□ transmit telemetry while stationary
□ measure for each distance:
  - packet loss %
  - rssi (dBm)
  - latency
□ compare halow vs lora at each point
```

**acceptance criteria:**
```
distance | packet loss | rssi      | verdict
---------|-------------|-----------|--------
100m     | <0.1%       | >-80 dBm  | ✓
300m     | <0.5%       | >-90 dBm  | ✓
500m     | <1%         | >-95 dBm  | ✓
800m     | <5%         | >-100 dBm | acceptable
1km      | <10%        | >-110 dBm | marginal
```

**if halow fails at 800m:** cannot use as primary, keep lora

### day 8: decision point

**evaluate halow performance:**

**go/no-go criteria:**
```
✓ range >800m w/ <5% loss
✓ latency <50ms (vs 50ms lora)
✓ integration stable (no crashes)
✓ power consumption acceptable (<2w)
✓ pit reception reliable
```

**decision tree:**

**if all ✓:** proceed to halow-only (days 9-14)
**if some ✗:** keep dual-radio (days 9-14 testing)
**if critical ✗:** abort halow, stick with lora (shelve for ev6)

---

## days 9-14 (path A): halow primary

**if halow passed tests:**

### day 9: disable lora

```
□ comment out lora code in radio_tx.cpp
□ set halow as primary:
  radio_state = HALOW_PRIMARY;
□ remove xbee code (or keep as backup)
□ test: verify telemetry still works
```

### day 10: enclosure redesign

```
□ remove lora module (free up space)
□ secure halow module properly
□ verify antenna mounting (SMA connector)
□ ensure halow module doesn't overheat
□ measure power draw (confirm <2w)
```

### day 11: pit-side setup

```
□ configure pit laptop:
  - connect halow usb adapter
  - or: use built-in wifi (if halow = wifi mode)
□ update telemetry_receiver.py:
  - listen on halow interface
  - or: keep same (if halow outputs serial)
□ test: full car → pit → marple pipeline
```

### day 12: static testing

```
□ run all bench tests (TEST.md)
□ verify:
  - boot sequence
  - can message reception
  - halow transmission
  - influxdb writes
  - marple display
□ thermal: monitor temps under load
```

### day 13: dynamic testing

```
□ on-car test (slow roll)
□ verify telemetry during motion
□ check for dropouts when car turns
□ validate at maximum speed
□ stress test: 30min continuous operation
```

### day 14: competition ready

```
□ final validation
□ backup: bring lora modules to competition
□ documentation: how to switch back if halow fails
□ train pit crew on halow troubleshooting
```

---

## days 9-14 (path B): dual-radio

**if halow marginal but acceptable:**

### keep both radios active

```
□ halow: primary (faster, lower latency)
□ lora: backup (longer range, proven)
□ logic:
  - always try halow first
  - if halow fails 3x → switch to lora
  - attempt halow recovery every 10sec
```

### code changes:

```cpp
// radio_tx.cpp
enum RadioState {
    HALOW_PRIMARY,
    LORA_FALLBACK
};

void task_radio_tx(void *param) {
    while(1) {
        TelemetryPacket pkt;
        if (telemetry_buffer.pop(pkt)) {
            
            if (radio_state == HALOW_PRIMARY) {
                if (halow.send(&pkt, sizeof(pkt))) {
                    // success
                    halow_failure_count = 0;
                } else {
                    halow_failure_count++;
                    if (halow_failure_count > 3) {
                        radio_state = LORA_FALLBACK;
                    }
                }
            }
            
            if (radio_state == LORA_FALLBACK) {
                lora.send(&pkt, sizeof(pkt));
                
                // try halow recovery
                if (millis() - halow_last_success > 10000) {
                    if (halow_test()) {
                        radio_state = HALOW_PRIMARY;
                    }
                }
            }
        }
    }
}
```

### benefit: robustness

```
if halow fails during run:
- seamless fallback to lora
- no data loss
- continue w/ slightly higher latency
```

### cost: complexity + weight

```
pros: reliability
cons: 
  - heavier (lora + halow + antennas)
  - more power draw
  - more points of failure
```

---

## days 9-14 (path C): abort halow

**if halow fails critical tests:**

### revert to lora-only

```
□ remove halow code:
  - delete halow_driver files
  - remove from platformio.ini
  - remove from main.cpp
□ verify lora still works perfectly
□ test extensively
□ shelve halow for ev6 (post-season evaluation)
```

### lessons learned (document for ev6):

```
□ what failed? (range? reliability? integration?)
□ what would we do differently?
□ is halow worth revisiting?
□ alternative technologies to explore?
```

---

## troubleshooting guide

### halow not responding to spi

```
check:
□ wiring correct? (mosi/miso not swapped)
□ cs pin correct? (active low)
□ spi mode correct? (mode 0 usually)
□ clock speed ok? (try 1mhz first, then 4mhz)

debug:
□ run spi scanner sketch
□ check signals w/ logic analyzer
□ verify 3.3v on halow module (measure w/ multimeter)
```

### halow connects but no packets

```
check:
□ ssid/password correct?
□ channel config matches pit side?
□ packet size within limits? (<1024 bytes)
□ checksum valid?

debug:
□ use second halow as sniffer
□ check logs on halow module (uart debug)
□ simplify packet (send just "hello")
```

### high packet loss

```
causes:
□ interference (wifi nearby)
□ antenna orientation (nulls in pattern)
□ obstruction (metal, concrete)
□ power supply (voltage sag during tx)

fixes:
□ change channel
□ reorient antenna
□ move pit station
□ add capacitor near halow power pins
```

### halow overheating

```
symptoms: packet errors after 5-10min
causes: inadequate cooling, high tx power

fixes:
□ add heatsink to module
□ reduce tx power (if range allows)
□ add ventilation to enclosure
□ limit duty cycle (only tx when needed)
```

---

## backup plan

**if halow completely fails:**

**day 10:** acknowledge failure, revert to lora
**days 11-12:** test lora extensively
**days 13-14:** competition prep w/ proven system

**no shame in reverting.** racing = reliability > features.

---

## success metrics

**halow is successful if:**
```
□ covers all track distances (<5% loss)
□ latency ≤ lora (≤50ms)
□ zero crashes or hangs
□ team comfortable operating it
□ backup plan exists (lora modules in truck)
```

**partial success:**
```
□ works but marginal → keep dual-radio
□ invest more time in ev6 to optimize
```

**failure:**
```
□ doesn't meet requirements → revert
□ document lessons learned
□ evaluate alternatives
```

---

## final recommendation

**most likely outcome: path B (dual-radio)**

why:
- 14 days is tight for new tech
- halow probably works but needs tuning
- dual-radio = safe + gain halow benefits
- can optimize for ev6

**conservative approach:**
1. integrate halow (days 1-8)
2. keep lora as backup (days 9-14)
3. prefer halow, fall back to lora if needed
4. post-season: analyze data, decide ev6 strategy

**this maximizes learning while minimizing risk.**

you'll ship ev5 with halow operational, but lora available if things go sideways at competition. best of both worlds.

good luck. you got this.
