# Marple Integration Guide

setup guide for marple motorsports data platform.

---

## what is marple?

marple = web-based motorsports data analysis platform

**key features:**
- real-time telemetry visualization
- lap time analysis (automatic lap detection)
- track maps w/ data overlay
- video synchronization
- multi-session comparison

**vs grafana:**
- grafana: general-purpose monitoring (servers, iot, etc)
- marple: purpose-built for racing (laps, sectors, driver coaching)

---

## architecture

```
car (teensy) → lora → pit laptop → influxdb ← marple web app
                                      ↑
                                  data store
```

**data flow:**
1. teensy transmits telemetry packets
2. pit laptop receives via lora, writes to influxdb
3. marple queries influxdb for data
4. marple displays plots, track maps, alerts

**why influxdb in middle?**

marple doesn't store data itself - it visualizes data from external sources.

influxdb provides:
- persistent storage (data saved across sessions)
- efficient time-series queries
- local control (no internet dependency)
- backup capability

---

## setup steps

### step 1: install influxdb

**option a: docker (recommended)**
```bash
# pull image
docker pull influxdb:2.7

# run container
docker run -d \
  --name influxdb \
  -p 8086:8086 \
  -v influxdb-data:/var/lib/influxdb2 \
  influxdb:2.7

# verify
curl http://localhost:8086/health
# expected: {"status":"pass"}
```

**option b: native install**
```bash
# ubuntu/debian
wget https://dl.influxdata.com/influxdb/releases/influxdb2-2.7.4-amd64.deb
sudo dpkg -i influxdb2-2.7.4-amd64.deb
sudo systemctl start influxdb

# macos
brew install influxdb
brew services start influxdb

# windows
# download .exe from influxdata.com
```

### step 2: configure influxdb

**open web ui:** http://localhost:8086

**initial setup wizard:**
```
1. username: your_name
2. password: (create secure password)
3. organization: "fsae" or your team name
4. bucket: "telemetry"
5. click "configure"
```

**create api token:**
```
1. click "data" → "tokens"
2. click "generate token" → "read/write token"
3. description: "marple access"
4. select buckets: telemetry (read + write)
5. save token (copy to safe place)
```

### step 3: test influxdb

**write test data:**
```bash
# using curl
curl -X POST "http://localhost:8086/api/v2/write?org=fsae&bucket=telemetry" \
  -H "Authorization: Token YOUR_TOKEN_HERE" \
  -d "test,source=manual value=123.45"

# using influx cli
influx write \
  --bucket telemetry \
  --org fsae \
  --token YOUR_TOKEN_HERE \
  "test,source=manual value=123.45"
```

**query test data:**
```bash
# using influx cli
influx query \
  --org fsae \
  --token YOUR_TOKEN_HERE \
  'from(bucket: "telemetry") |> range(start: -1h)'
```

if data appears, influxdb is working!

### step 4: start telemetry receiver

```bash
cd ev5-telemetry

# activate virtual environment
source venv/bin/activate  # or venv\Scripts\activate on windows

# run receiver
python pit/telemetry_receiver.py \
  --lora-port /dev/ttyUSB0 \
  --influx-url http://localhost:8086 \
  --influx-token YOUR_TOKEN_HERE \
  --influx-org fsae \
  --influx-bucket telemetry

# expected output:
# [lora] thread started
# [lora] seq=001 batt=385.2V current=12.3A speed=0.0km/h rssi=-42dBm
```

**verify data in influxdb:**
```bash
influx query --org fsae --token YOUR_TOKEN_HERE \
  'from(bucket: "telemetry") 
   |> range(start: -5m) 
   |> filter(fn: (r) => r._measurement == "telemetry")
   |> limit(n: 10)'
```

### step 5: create marple account

**sign up:** https://app.marpledata.com/signup

**pricing (as of 2026):**
- free tier: 1 user, 10GB storage, basic features
- team: $50/month, 5 users, 100GB, advanced features
- pro: custom pricing, unlimited users/storage

for competition team, "team" tier recommended.

### step 6: connect marple to influxdb

**in marple web ui:**
```
1. click "data sources"
2. click "add data source"
3. select "influxdb"
4. fill in details:
   - name: "ev5 telemetry"
   - url: http://YOUR_LAPTOP_IP:8086
   - organization: fsae
   - token: YOUR_TOKEN_HERE
   - default bucket: telemetry
5. click "test connection"
6. if successful, click "save"
```

**note on network access:**

marple web app runs in cloud, needs to reach your influxdb.

**options:**

**option a: influxdb cloud (easiest)**
```bash
# use influxdb's cloud service instead of local
# marple connects directly (no firewall issues)
# signup at cloud.influxdata.com
```

**option b: ngrok tunnel (for local influxdb)**
```bash
# install ngrok
brew install ngrok  # or download from ngrok.com

# create tunnel
ngrok http 8086

# copy https url (e.g., https://abc123.ngrok.io)
# use this url in marple connection settings
```

**option c: vpn (for team network)**
```bash
# setup tailscale/wireguard on pit laptop
# marple connects via vpn
# requires network admin setup
```

### step 7: create marple dashboard

**in marple:**
```
1. click "dashboards" → "new dashboard"
2. name: "ev5 live telemetry"
3. click "add widget" → "time series"
4. configure query:
   - data source: ev5 telemetry
   - measurement: telemetry
   - field: battery_voltage
   - time range: last 5 minutes
5. click "apply"
6. repeat for other signals:
   - motor_rpm
   - speed_kmh
   - throttle_position
   - motor_temp
```

**dashboard layout tips:**
- critical signals (voltage, temp) top row, large
- performance signals (speed, rpm) middle row
- less critical bottom row
- use color coding (green=good, yellow=warning, red=critical)

### step 8: setup alerts

**in marple:**
```
1. click "alerts" → "new alert"
2. name: "battery voltage low"
3. condition:
   - metric: battery_voltage
   - operator: less than
   - threshold: 350
   - duration: 10 seconds
4. notification:
   - method: email / slack / webhook
   - recipients: team members
5. save
```

**recommended alerts:**
- battery voltage < 350v
- motor temp > 80°c
- inverter temp > 75°c
- cell voltage imbalance > 0.1v
- imd fault detected

---

## marple features

### lap timing

**automatic lap detection:**
```
marple detects laps by:
1. gps coordinates (if gps enabled)
2. speed crossing threshold
3. manual lap markers

no configuration needed if gps present
```

**lap comparison:**
```
1. select session (e.g., "practice 1")
2. click "laps" tab
3. select two laps
4. click "compare"
5. overlay plots show differences
```

### track maps

**if gps enabled:**
```
marple automatically:
1. plots car path on map
2. overlays speed as color gradient
3. shows braking points
4. identifies corners
```

**add racing line:**
```
1. upload track outline (kml/gpx file)
2. marple aligns telemetry to track
3. shows deviation from ideal line
```

### video sync

**upload onboard video:**
```
1. record gopro during run
2. upload to marple
3. marple auto-syncs via timestamp
4. scrub video timeline, telemetry follows
```

**use case:** driver asks "why slow in turn 3?"
```
1. review lap 5 video
2. see telemetry overlay
3. notice early lift-off throttle
4. coach driver: "keep foot down 2 sec longer"
```

### data export

**export for offline analysis:**
```
1. select time range
2. click "export" → "csv"
3. download includes:
   - timestamp
   - all signals
   - calculated channels (if any)
```

**import to matlab/python:**
```python
import pandas as pd

df = pd.read_csv('marple_export.csv')

# plot battery voltage vs time
import matplotlib.pyplot as plt
plt.plot(df['timestamp'], df['battery_voltage'])
plt.xlabel('time (s)')
plt.ylabel('voltage (v)')
plt.show()
```

---

## workflow: race day

### before event

**day before:**
```
□ charge pit laptop
□ test influxdb connection
□ verify marple dashboard loads
□ test lora range at venue
□ backup previous race data
```

### at event

**setup (30min before):**
```
1. power on pit laptop
2. start influxdb
   docker start influxdb
3. connect lora dongle
4. start telemetry receiver
   python pit/telemetry_receiver.py ...
5. open marple dashboard in browser
6. verify data flowing (test with can injector)
```

**during runs:**
```
1. monitor marple dashboard real-time
2. watch for alerts (voltage, temp)
3. radio driver if action needed
4. take notes on issues
```

**between runs:**
```
1. review previous lap
2. compare with best lap
3. identify improvement areas
4. adjust strategy
```

**end of day:**
```
1. export all session data
2. backup influxdb
   docker exec influxdb influx backup /tmp/backup
   docker cp influxdb:/tmp/backup ./backup_2026-02-14
3. upload backup to cloud storage
4. shutdown cleanly
```

---

## troubleshooting

### marple can't connect to influxdb

**check 1: influxdb running?**
```bash
curl http://localhost:8086/health
# should return: {"status":"pass"}
```

**check 2: firewall blocking?**
```bash
# allow port 8086
sudo ufw allow 8086
```

**check 3: token valid?**
```bash
# test token
curl -H "Authorization: Token YOUR_TOKEN" \
  http://localhost:8086/api/v2/buckets
# should list buckets
```

### no data appearing in marple

**check 1: data in influxdb?**
```bash
influx query --org fsae --token YOUR_TOKEN \
  'from(bucket: "telemetry") |> range(start: -1h) |> limit(n: 1)'
# should show recent data
```

**check 2: marple query correct?**
```
- verify measurement name: "telemetry"
- verify field names: battery_voltage, not batteryVoltage
- check time range: last 5 min, not last 5 hours
```

**check 3: clock sync?**
```bash
# teensy timestamp must match pit laptop time
# if off by >5min, marple won't find data in time range
```

### high latency (>5 sec delay)

**check 1: marple refresh rate**
```
dashboard settings → refresh interval → 1 second
```

**check 2: network speed**
```
if using ngrok tunnel, latency expected
use local influxdb for real-time
```

**check 3: influxdb query performance**
```
too many signals? reduce to essentials
downsample: 1sec avg instead of raw 50hz
```

---

## cost analysis

**influxdb cloud:**
- free tier: 30-day retention, 5mb/sec writes
- pay-as-you-go: $0.002/GB storage/month
- estimated cost: $5-10/month for team

**marple:**
- free tier: limited features
- team plan: $50/month (recommended)
- annual: $500/year (save $100)

**total: ~$60/month or $600/year**

worth it vs building custom grafana setup (hundreds of dev hours).

---

## alternatives to marple

if budget constrained:

**option 1: grafana (free)**
```
pros: free, powerful, customizable
cons: no motorsports features, steep learning curve
setup: see grafana docs (not covered here)
```

**option 2: custom web app**
```
pros: full control, no subscription
cons: months of development, ongoing maintenance
tech stack: react + plotly.js + flask
```

**option 3: matlab/python offline analysis**
```
pros: free, flexible
cons: no real-time, no web ui
workflow: export csv from influxdb → analyze locally
```

for competition team w/ limited dev resources: marple recommended despite cost.

---

## summary

```
1. install influxdb (local or cloud)
2. run telemetry_receiver.py (writes to influxdb)
3. signup for marple (team plan)
4. connect marple to influxdb
5. create dashboard
6. monitor race in real-time
7. review data post-race
8. improve car/driver performance
```

marple handles visualization, influxdb handles storage, teensy handles acquisition. clean separation of concerns.

questions? check marple docs: docs.marpledata.com
