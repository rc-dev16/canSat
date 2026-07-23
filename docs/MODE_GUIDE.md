# Data modes: Simulated vs Live Hardware

Short checklist. Full detail: [`../README.md`](../README.md) and [`design.md`](design.md).

## Simulated

1. `./bin/cansat_sim` (terminal 1)
2. `./bin/gcs_bridge` (terminal 2)
3. Open http://localhost:8080 → leave **Simulated** → **Start Session**

## Live Hardware

1. Plug in USB kit (same 15-field CSV as the sim).
2. Start `./bin/gcs_bridge`.
3. UI: **Live Hardware** → Refresh Ports → path + baud → **Apply / Connect** → **Start Session**.

## Rules

- **Stop Session** before switching Simulated ↔ Live.
- Mission buttons only work during an active session.
- Exports include the current session only.
- Log tag: `[sim]` or `[live]` per command line.
