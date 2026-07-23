# CanSat Ground Control Software (GCS)

Professional single-page Ground Control Software for CanSat mission operations: real-time telemetry, graphs, GPS tracking, 3D orientation, mission commands, session recording, and dual **Simulated / Live Hardware** data modes.

| Document | Purpose |
|----------|---------|
| This README | Build, run, operate, troubleshoot |
| [`docs/design.md`](docs/design.md) | Full as-built system design |
| [`docs/PROJECT_REPORT.md`](docs/PROJECT_REPORT.md) | Project report (objectives, implementation, results) |
| [`docs/MODE_GUIDE.md`](docs/MODE_GUIDE.md) | Short Simulated vs Live checklist |

---

## Architecture

```
  Simulated:  cansat_sim  ──TCP CSV :9001──┐
  Live:       USB sensor kit (serial) ─────┼──►  gcs_bridge
                                           │       • parse CSV
                                           │       • recompute 4-digit error code
                                           │       • HTTP static files :8080
                                           │       • WebSocket /ws → JSON
                                           ▼
                                      Browser SPA
                                   (Start Session → record)
```

Prebuilt macOS arm64 binaries are in [`bin/`](bin/). Object files and rebuilds use [`build/`](build/).

---

## Prerequisites

- macOS or Linux with a **C++17** compiler (`clang++` or `g++`)
- **make**
- A modern browser (Chrome / Edge / Firefox / Safari)
- Network access for CDN libs used by the dashboard (Chart.js, Leaflet, Three.js, JSZip)

Optional: CMake (see [`CMakeLists.txt`](CMakeLists.txt)).

---

## Repository layout

```
canSat/
├── README.md                 # This file
├── Makefile                  # Primary build
├── CMakeLists.txt            # Optional CMake build
├── bin/                      # Release executables (hand-in)
│   ├── cansat_sim
│   └── gcs_bridge
├── build/                    # Intermediate build output (after make)
├── cpp/
│   ├── common/               # Telemetry parse, error codes, serial I/O
│   ├── sim/                  # Dummy MCU simulator (1 Hz)
│   └── bridge/               # HTTP + WebSocket + source switch
├── frontend/                 # SPA served by gcs_bridge
│   ├── index.html
│   ├── css/
│   └── js/
└── docs/
    ├── design.md
    ├── PROJECT_REPORT.md
    └── MODE_GUIDE.md
```

---

## Build

From the project root:

```bash
make all      # builds build/cansat_sim, build/gcs_bridge, smoke test binary
make test     # runs telemetry unit smoke test
```

Copy fresh binaries into the deliverable folder:

```bash
mkdir -p bin
cp build/cansat_sim build/gcs_bridge bin/
```

Clean:

```bash
make clean
```

**Note:** Files under `bin/` are **Mach-O arm64** (built on Apple Silicon). On other machines, rebuild with `make all` and use `./build/...` or recopy to `bin/`.

---

## Run — Simulated mode (default)

You need **two terminals**. The bridge must connect to the simulator on TCP `127.0.0.1:9001`.

**Terminal 1 — simulator**

```bash
./bin/cansat_sim
# or: ./build/cansat_sim
```

You should see: `Waiting for GCS bridge…` then `GCS connected` and `TX …` lines at 1 Hz.

**Terminal 2 — bridge**

```bash
./bin/gcs_bridge
# or: ./bin/gcs_bridge "$(pwd)/frontend"
# or: ./build/gcs_bridge
```

You should see: `Serving frontend…`, `HTTP/WS listening on http://localhost:8080`, `Connected to cansat_sim`.

**Browser**

1. Open **http://localhost:8080**
2. Leave **Simulated** selected
3. Confirm connection badge shows **CONNECTED**
4. Press **Start Session**

Telemetry values, graphs, map, and orientation update only while a session is active.

---

## Run — Live Hardware mode

The sensor kit must emit the **same 15-field CSV** lines (newline-terminated) as the simulator.

1. Plug in the USB kit.
2. Start the bridge (simulator optional):

```bash
./bin/gcs_bridge
# optional CLI seed:
./bin/gcs_bridge --port /dev/tty.usbmodem14101 --baud 9600 --live
```

3. In the dashboard: **Live Hardware** → **Refresh Ports** → select or type the path → baud (default **9600**) → **Apply / Connect**.
4. Badge should show `MODE: LIVE · /dev/tty…`.
5. Press **Start Session**.

### macOS serial notes

- Prefer `/dev/tty.*` for reading (e.g. `/dev/tty.usbmodem14101`).
- Grant USB accessory permission if macOS prompts.
- Refresh ports after plugging the kit in.
- **Stop Session** before switching Simulated ↔ Live (UI blocks mode change during an active session).

---

## Session model

| Action | Effect |
|--------|--------|
| **Start Session** | Clears charts/map trail for a new session ID; starts recording packets for CSV/graphs; enables mission commands; sends `START` + `RESET_PACKET` |
| **Stop Session** | Stops recording UI updates; keeps session data for export; sends `STOP` |
| **Reset Packet** | Clears session data + mission log; resets charts/map; forwards `RESET_PACKET` |
| **Export CSV** | Downloads packets logged in the **current session only** |
| **Export Graph** | ZIP of all five chart PNGs (+ combined overview) for the session |

Mission buttons (**Manual Separation**, **Emergency Parachute**, **Redundant Activation**) work **only during an active session**.

---

## Packet format (CSV, 15 fields)

```
packetCount,altitude,pressure,temperature,descentRate,batteryVoltage,
gpsAvailable,latitude,longitude,payloadSeparated,parachuteDeployed,
roll,pitch,yaw,errorCode
```

- `gpsAvailable`, `payloadSeparated`, `parachuteDeployed`: `0` or `1`
- Units: altitude m, pressure hPa, temperature °C, descent rate m/s, battery V, angles °
- The bridge **recomputes** `errorCode` in C++ after parsing (source digit is overwritten for consistency)

---

## Error code (4 digits, computed in C++)

| Digit | Meaning when `1` |
|-------|------------------|
| 1 | Descending (`descentRate > 0`) and rate outside **8–10 m/s** |
| 2 | GPS unavailable |
| 3 | Separation expected (post-apogee and altitude ≤ **400 m**) but payload not separated |
| 4 | Emergency parachute deployed |

UI digits turn fault-colored when set to `1`. Bridge stderr also prints health warnings.

---

## Mission commands & WebSocket API

Client ↔ bridge on `ws://localhost:8080/ws`. Commands are JSON objects with a `cmd` field.

| Command | Behavior |
|---------|----------|
| `START` / `STOP` | Gate WebSocket telemetry broadcast |
| `SYNC_TIME` | Reply with `time_sync` (`pcEpochMs`) |
| `RESET_PACKET` | Forward to sim/kit; UI clears session when using the button |
| `MANUAL_SEP` | Forward to source |
| `EMERGENCY_CHUTE` | Forward to source |
| `REDUNDANT_ACT` | Forward to source |
| `SET_MODE` | `{"cmd":"SET_MODE","mode":"simulated"|"live","serialPort":"…","baud":9600}` |
| `LIST_PORTS` | Reply `{type:"ports", ports:[…]}` |

Telemetry frames: `{"type":"telemetry","data":{…}}` (camelCase fields matching the CSV).

Mission Control log lines:

```text
[HH:MM:SS] [sim|live] COMMAND → result
```

---

## Dashboard features

- Top bar: Start / Stop session, Export CSV, Export Graph, Sync PC Time, Reset Packet
- Mode panel: Simulated vs Live Hardware, port list, baud, Apply / Connect
- Telemetry readouts + live 4-digit error code
- Five Chart.js graphs: altitude, pressure, temperature, descent rate, battery
- Leaflet GPS map with trail (Delhi-area demo coordinates from the sim)
- Three.js 3D orientation (roll / pitch / yaw)
- Local webcam via `getUserMedia` (operator camera, not flight video downlink)
- Info tooltips and expand overlays on key panels

---

## Ports

| Service | Address |
|---------|---------|
| Simulator TCP | `127.0.0.1:9001` |
| GCS HTTP + WebSocket | `http://localhost:8080` (`/ws`) |
| Live kit | USB serial path + baud (UI or `--port` / `--baud`) |

---

## Troubleshooting

| Symptom | What to check |
|---------|----------------|
| `ERR_CONNECTION_REFUSED` | `gcs_bridge` not running, or port 8080 taken |
| `http bind: Address already in use` | Kill the old bridge: `lsof -iTCP:8080 -sTCP:LISTEN` then stop that PID |
| CONNECTED but telemetry stays `—` | Start a **session**; ensure sim is running and bridge log shows `Connected to cansat_sim` |
| Bridge stuck / no sim link | Restart both processes; bridge reconnects if TCP peer closes (EOF handled) |
| Stale UI after code change | Hard refresh: **Cmd+Shift+R** (Mac) / **Ctrl+Shift+R** |
| Live mode no data | Wrong port/baud; kit must send newline-terminated 15-field CSV |
| Mode switch disabled | **Stop Session** first |
| Graphs flat after landing | Sim loops flights after a short ground dwell — start a new session if needed |
| Orientation / WebGL errors | GPU/WebGL unavailable in some headless environments; rest of GCS still works |

Verify link with:

```bash
lsof -nP -iTCP:9001 -iTCP:8080
```

You want `cansat_sim` LISTEN (and ideally ESTABLISHED to the bridge) and `gcs_bridge` LISTEN on 8080.

---

## Hand-in package

Source under `cpp/` and `frontend/`, executables under `bin/`, and documentation under `docs/` constitute the GCS software deliverable. A ready archive is [`CanSat_GCS_Source.zip`](CanSat_GCS_Source.zip) (source + docs + `bin/` binaries). Rebuild on the target machine if binary architecture differs.
