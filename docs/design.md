# CanSat Ground Control Software — As-Built Design

This document describes the **implemented** CanSat GCS: architecture, modules, protocols, algorithms, and operational constraints. For build/run steps see [`../README.md`](../README.md). For project narrative see [`PROJECT_REPORT.md`](PROJECT_REPORT.md).

---

## 1. Mission / purpose

The GCS is a real-time mission operations console for a CanSat-class payload. Operators monitor telemetry, visualize trends and geography, inspect attitude, issue critical commands, and export session data for post-flight analysis. Development and demos use a software simulator; the same pipeline accepts a USB serial kit that speaks the identical CSV protocol.

**Category:** Real-time telemetry monitoring and mission operations.

---

## 2. Layered architecture

```mermaid
flowchart TB
  subgraph sources [Telemetry sources]
    Sim[cansat_sim TCP 9001]
    Kit[USB serial kit]
  end
  subgraph bridge [gcs_bridge]
    Parse[CSV parse]
    Err[computeErrorCode]
    Http[HTTP static :8080]
    Ws[WebSocket /ws]
  end
  subgraph ui [Browser SPA]
    Sess[Session gate]
    Panels[Telemetry Charts Map 3D Mission Export]
  end
  Sim -->|CSV NL| Parse
  Kit -->|CSV NL| Parse
  Parse --> Err
  Err -->|JSON telemetry| Ws
  Http --> ui
  Ws --> Sess
  Sess --> Panels
  Panels -->|JSON cmd| Ws
  Ws -->|text cmd NL| Sim
  Ws -->|text cmd NL| Kit
```

| Layer | Technology | Role |
|-------|------------|------|
| Source | C++ `cansat_sim` or USB UART | Emit 15-field CSV at ~1 Hz (sim) or kit rate |
| Bridge | C++ POSIX sockets + termios | Parse, error codes, HTTP, WebSocket broadcast, mode switch |
| UI | Vanilla HTML/CSS/JS ES modules | Dashboard, session recording, visualization, exports |

No external C++ web framework: the bridge embeds a minimal HTTP/1.1 + WebSocket server.

---

## 3. C++ modules

### 3.1 Common — [`cpp/common/`](../cpp/common/)

| File | Responsibility |
|------|----------------|
| `telemetry.hpp` / `.cpp` | `CanSatTelemetry` struct; CSV split/parse; `toCsv` / `toJson`; `computeErrorCode`; `validateMissionHealth` |
| `protocol.hpp` | Ports, baud default, command string constants, descent envelope, separation altitude, `DataMode` |
| `serial_port.hpp` / `.cpp` | POSIX termios open/read/write; `listSerialPorts()` for macOS/Linux device names |
| `telemetry_smoke.cpp` | Unit smoke tests for parse + error digits |

### 3.2 Simulator — [`cpp/sim/main.cpp`](../cpp/sim/main.cpp)

- Listens on `127.0.0.1:9001`, accepts one GCS client at a time.
- Generates a looping flight profile: climb → descent → short ground dwell → relaunch.
- Injects occasional GPS dropouts and descent-rate excursions for error-digit demos.
- Auto-separates payload near 350 m on descent if not already commanded.
- Command reader thread applies `MANUAL_SEP`, `EMERGENCY_CHUTE`, `REDUNDANT_ACT`, `RESET_PACKET`.

### 3.3 Bridge — [`cpp/bridge/main.cpp`](../cpp/bridge/main.cpp)

| Concern | Behavior |
|---------|----------|
| HTTP | Serves `frontend/` (resolved from CLI arg or relative paths); `GET /` → `index.html` |
| WebSocket | Upgrade on `/ws`; register client FDs; parse masked frames; dispatch commands |
| Telemetry loop | Connects to sim TCP or serial; line-buffers; `processTelemetryLine`; broadcasts JSON when `g_broadcasting` |
| Mode switch | `SET_MODE` updates `DataMode`, path, baud; forces reconnect |
| TCP EOF | `recv() == 0` treated as link loss → close and retry (avoids infinite idle spin) |
| CLI | `--sim` / `--live`, `--port`, `--baud`, optional frontend root path |

---

## 4. Frontend modules

Served from [`frontend/`](../frontend/). Entry: `index.html` → ES module [`js/app.js`](../frontend/js/app.js).

CDN globals are read via `window.Chart`, `window.L`, `window.THREE`, `window.JSZip` (ES modules do not see bare CDN globals).

| Module | Role |
|--------|------|
| `ws.js` | WebSocket client, reconnect backoff, typed event bus (`telemetry`, `ack`, `mode`, `ports`, …) |
| `app.js` | Session state, control binding, mission log, routes events to panels |
| `telemetry.js` | DOM readouts + error digit styling |
| `charts.js` | Five Chart.js time series; pause when session inactive |
| `map.js` | Leaflet map + polyline trail |
| `orientation.js` | Three.js simple vehicle / attitude model |
| `video.js` | `getUserMedia` local camera |
| `export.js` | In-memory session rows; CSV download; multi-chart ZIP export |
| `mode.js` | Simulated / Live UI; `SET_MODE` / `LIST_PORTS`; blocks switch while session active |
| `info.js` / `expand.js` | Tooltips and panel expand overlays |

**Session gate:** `on("telemetry")` updates UI/charts/log **only if** `sessionActive`. This scopes exports and mission effects to Start→Stop.

---

## 5. Protocols

### 5.1 CSV telemetry (wire format)

Newline-terminated, **15 comma-separated fields**:

```
packetCount,altitude,pressure,temperature,descentRate,batteryVoltage,
gpsAvailable,latitude,longitude,payloadSeparated,parachuteDeployed,
roll,pitch,yaw,errorCode
```

Booleans encoded as `0`/`1`. Field 15 from the source is parsed then **replaced** by the bridge’s `computeErrorCode`.

### 5.2 WebSocket JSON (bridge → UI)

| `type` | Payload |
|--------|---------|
| `telemetry` | `{ data: { packetCount, altitude, … errorCode } }` |
| `ack` | `{ cmd, ok, message }` |
| `time_sync` | `{ pcEpochMs }` |
| `mode` | `{ mode, ok, message, port, baud }` |
| `ports` | `{ ports: string[] }` |

### 5.3 Commands (UI → bridge → source)

Text commands forwarded to the active link as `CMD\n` (except `START`/`STOP`/`SYNC_TIME`/`SET_MODE`/`LIST_PORTS`, which are bridge-local or hybrid).

Constants live in `protocol.hpp`: `START`, `STOP`, `SYNC_TIME`, `RESET_PACKET`, `MANUAL_SEP`, `EMERGENCY_CHUTE`, `REDUNDANT_ACT`, `SET_MODE`, `LIST_PORTS`.

---

## 6. Error-code algorithm

Implemented in `computeErrorCode(telem, separationExpected)`:

| Index | Logic |
|-------|--------|
| `[0]` | Fault if `descentRate > 0` **and** rate ∉ `[8, 10]` m/s (ascent / hover not faulted) |
| `[1]` | Fault if `!gpsAvailable` |
| `[2]` | Fault if `separationExpected && !payloadSeparated` |
| `[3]` | Fault if `parachuteDeployed` |

**Separation expected (bridge):** peak altitude tracked; after apogee (descent rate &gt; 0 with altitude below peak) and altitude ≤ `kSeparationAltitudeM` (400 m).

`validateMissionHealth` prints stderr warnings for each fault digit (useful when watching the bridge terminal).

---

## 7. Session lifecycle

```mermaid
stateDiagram-v2
  [*] --> Idle
  Idle --> Active: Start_Session
  Active --> Stopped: Stop_Session
  Stopped --> Active: Start_Session
  Active --> Idle: Reset_Packet
  Stopped --> Idle: Reset_Packet
  Stopped --> Stopped: Export_CSV_or_Graphs
```

- **Idle:** no recording; telemetry ignored by UI; mission cmds blocked.
- **Active:** charts/map/orientation/CSV buffer update; mission cmds allowed; mode switch blocked.
- **Stopped:** buffer retained for export; broadcast may be stopped via `STOP`.

Session IDs are timestamps `YYYYMMDD_HHMMSS`. Mission log tags `[sim]` or `[live]` from the UI’s current mode.

---

## 8. Simulated vs live switching

| Mode | Transport | Default |
|------|-----------|---------|
| Simulated | TCP to `cansat_sim` | Yes |
| Live | `SerialPort` at chosen path/baud | Opt-in |

Switching calls `applyMode` → close current FD → `g_forceReconnect` → telemetry thread opens the new source. UI and CLI (`--live --port … --baud …`) both supported. Live kits must implement the same CSV and preferably accept the same text commands.

---

## 9. UI module mapping (requirements → as-built)

| Original module theme | Implementation |
|----------------------|----------------|
| Interface layout | CSS grid SPA in `index.html` + `dashboard.css` |
| Top control bar | Start/Stop session, export, sync time, reset |
| Mission control | Three command buttons + status + scroll log |
| Telemetry display | Live `dd` fields; continuous WS updates in session |
| Error code | Four spans; C++ recompute + color faults |
| Graphs | Chart.js × 5 |
| Tracking map | Leaflet + trail |
| Orientation | Three.js model |
| Video | Browser webcam (local), not RF video downlink |
| Data management | Session CSV + ZIP graph export |
| Hardware simulation | `cansat_sim` as dummy MCU |

---

## 10. Non-goals and limits

- Not a multi-user collaborative GCS; one primary operator browser is assumed.
- Camera panel is **local PC webcam**, not onboard CanSat video.
- Live kit firmware is out of scope; only the PC-side serial client is provided.
- Prebuilt `bin/` executables are host-architecture specific (e.g. macOS arm64).
- Map tiles and JS libraries load from CDNs (offline use needs local vendoring).
- Orientation requires WebGL; if unavailable, other panels still function.
- Simulator accepts a single TCP client; restart sim if the link is wedged.

---

## 11. Configuration constants

| Symbol | Value | Meaning |
|--------|-------|---------|
| `kSimHost` / `kSimPort` | `127.0.0.1` / `9001` | Simulator listen address |
| `kHttpPort` | `8080` | GCS HTTP/WS |
| `kDefaultBaud` | `9600` | Live serial default |
| `kDescentRateMin/Max` | `8` / `10` m/s | Safe descent envelope |
| `kSeparationAltitudeM` | `400` m | Separation expectation threshold |

---

## 12. Build artifacts

| Artifact | Description |
|----------|-------------|
| `build/cansat_sim`, `build/gcs_bridge` | Dev build outputs |
| `bin/cansat_sim`, `bin/gcs_bridge` | Deliverable executables |
| `build/telemetry_smoke` | Automated parse/error smoke test (`make test`) |

Primary build: [`Makefile`](../Makefile). Optional: [`CMakeLists.txt`](../CMakeLists.txt).
