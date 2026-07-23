import { createWsClient, on } from "./ws.js";
import { updateTelemetry } from "./telemetry.js";
import {
  initCharts,
  pushTelemetry,
  setChartsPaused,
  getChartExports,
  resetCharts,
  resizeCharts,
} from "./charts.js";
import { initMap, updateMap, resetMapTrail, resizeMap } from "./map.js";
import { initOrientation, updateOrientation, resizeOrientation } from "./orientation.js";
import { initVideo } from "./video.js";
import {
  appendLog,
  exportCsv,
  exportGraphs,
  beginSession,
  endSession,
  clearSession,
  getSessionMeta,
} from "./export.js";
import { initExpandControls, setExpandResizeHook } from "./expand.js";
import { initInfoTooltips } from "./info.js";
import {
  initModeControls,
  applyModeUi,
  fillPortList,
  getCurrentMode,
} from "./mode.js";

const ws = createWsClient();
/** Session is off until the operator presses Start. */
let sessionActive = false;
const LOG_CAP = 100;

function formatTime(d = new Date()) {
  return d.toLocaleTimeString(undefined, {
    hour12: false,
    hour: "2-digit",
    minute: "2-digit",
    second: "2-digit",
  });
}

function clearMissionLog() {
  const log = document.getElementById("mission-log");
  if (log) log.innerHTML = "";
}

function appendMissionLog(cmd, message, ok = null) {
  const log = document.getElementById("mission-log");
  if (!log) return;
  const entry = document.createElement("div");
  entry.className = "log-entry";
  if (ok === true) entry.classList.add("ok");
  else if (ok === false) entry.classList.add("err");
  else entry.classList.add("pending");

  const modeTag = getCurrentMode() === "live" ? "live" : "sim";
  const result =
    ok === null ? message : `${ok ? "ok" : "fail"} — ${message}`;
  // Example: [21:04:12] [sim] SET_MODE → live · /dev/tty… — Switching…
  entry.textContent = `[${formatTime()}] [${modeTag}] ${cmd} → ${result}`;
  log.insertBefore(entry, log.firstChild);
  while (log.children.length > LOG_CAP) {
    log.removeChild(log.lastChild);
  }
  log.scrollTop = 0;
}

function setMissionStatus(message, ok = true) {
  const el = document.getElementById("mission-status");
  el.textContent = message;
  el.classList.toggle("ok", ok);
  el.classList.toggle("err", !ok);
}

function setConnBadge(connected) {
  const badge = document.getElementById("conn-badge");
  badge.textContent = connected ? "CONNECTED" : "DISCONNECTED";
  badge.classList.toggle("badge-on", connected);
  badge.classList.toggle("badge-off", !connected);
}

function setSessionBadge() {
  const el = document.getElementById("session-badge");
  if (!el) return;
  const meta = getSessionMeta();
  if (sessionActive) {
    el.textContent = `SESSION ACTIVE · ${meta.id || "—"}`;
    el.classList.add("badge-on");
    el.classList.remove("badge-off", "badge-idle");
  } else if (meta.id && meta.rowCount > 0) {
    el.textContent = `SESSION STOPPED · ${meta.rowCount} rows · ready to export`;
    el.classList.remove("badge-on");
    el.classList.add("badge-idle");
    el.classList.remove("badge-off");
  } else {
    el.textContent = "NO SESSION — press Start";
    el.classList.remove("badge-on", "badge-idle");
    el.classList.add("badge-off");
  }
}

function sendLoggedCommand(cmd, pendingMessage) {
  appendMissionLog(cmd, pendingMessage || "issued…", null);
  const ok = ws.sendCommand(cmd);
  if (!ok) {
    appendMissionLog(cmd, "WebSocket not connected", false);
    setMissionStatus(`${cmd}: WebSocket not connected`, false);
  }
  return ok;
}

function resizeAllVisuals() {
  resizeCharts();
  resizeMap();
  resizeOrientation();
}

function startSession() {
  clearMissionLog();
  resetCharts();
  resetMapTrail();

  const meta = beginSession();
  sessionActive = true;
  setChartsPaused(false);

  ws.sendCommand("START");
  ws.sendCommand("RESET_PACKET");

  appendMissionLog(
    "SESSION_START",
    `Session ${meta.id} started (${getCurrentMode()}) — recording graphs & CSV`,
    true
  );
  setMissionStatus(`Session ${meta.id} started · ${getCurrentMode()}`, true);
  setSessionBadge();
}

function stopSession() {
  if (!sessionActive && !getSessionMeta().id) {
    setMissionStatus("No active session to stop", false);
    return;
  }
  sessionActive = false;
  setChartsPaused(true);
  const meta = endSession();
  ws.sendCommand("STOP");

  appendMissionLog(
    "SESSION_STOP",
    `Session ${meta.id} stopped (${getCurrentMode()}) — ${getSessionMeta().rowCount} packets saved for export`,
    true
  );
  setMissionStatus(
    `Session stopped (${getSessionMeta().rowCount} packets, ${getCurrentMode()}). Export CSV / Graphs anytime.`,
    true
  );
  setSessionBadge();
}

function bindControls() {
  const startBtn = document.getElementById("btn-start");
  if (!startBtn) {
    console.error("[GCS] Start button missing from DOM");
    return;
  }
  startBtn.addEventListener("click", () => {
    try {
      startSession();
    } catch (err) {
      console.error("[GCS] Start Session failed:", err);
      setMissionStatus(`Start failed: ${err.message}`, false);
    }
  });
  document.getElementById("btn-stop").addEventListener("click", () => {
    stopSession();
  });
  document.getElementById("btn-export-csv").addEventListener("click", () => {
    const result = exportCsv();
    appendMissionLog("EXPORT_CSV", result.message, result.ok);
    setMissionStatus(result.message, result.ok);
  });
  document.getElementById("btn-export-graph").addEventListener("click", async () => {
    const chartsList = getChartExports().filter((c) => c.hasPoints);
    const result = await exportGraphs(chartsList.length ? chartsList : getChartExports());
    appendMissionLog("EXPORT_GRAPH", result.message, result.ok);
    setMissionStatus(result.message, result.ok);
  });
  document.getElementById("btn-sync-time").addEventListener("click", () => {
    sendLoggedCommand("SYNC_TIME", "checking PC clock");
  });
  document.getElementById("btn-reset-packet").addEventListener("click", () => {
    clearSession();
    clearMissionLog();
    resetCharts();
    resetMapTrail();
    sessionActive = false;
    setChartsPaused(true);
    setMissionStatus("Awaiting command…", true);
    const ok = ws.sendCommand("RESET_PACKET");
    if (!ok) {
      appendMissionLog("RESET_PACKET", "Not connected — could not reset", false);
      setMissionStatus("RESET_PACKET: Not connected", false);
    } else {
      setMissionStatus("Cleared — press Start to begin a new session", true);
    }
    setSessionBadge();
  });

  document.getElementById("btn-manual-sep").addEventListener("click", () => {
    if (!sessionActive) {
      setMissionStatus("Start a session first — commands apply only during a session", false);
      appendMissionLog("MANUAL_SEP", "blocked — no active session", false);
      return;
    }
    sendLoggedCommand("MANUAL_SEP", "Manual Separation commanded");
    setMissionStatus("Manual Separation commanded…");
  });
  document.getElementById("btn-emergency-chute").addEventListener("click", () => {
    if (!sessionActive) {
      setMissionStatus("Start a session first — commands apply only during a session", false);
      appendMissionLog("EMERGENCY_CHUTE", "blocked — no active session", false);
      return;
    }
    sendLoggedCommand("EMERGENCY_CHUTE", "Emergency Parachute commanded");
    setMissionStatus("Emergency Parachute commanded…");
  });
  document.getElementById("btn-redundant").addEventListener("click", () => {
    if (!sessionActive) {
      setMissionStatus("Start a session first — commands apply only during a session", false);
      appendMissionLog("REDUNDANT_ACT", "blocked — no active session", false);
      return;
    }
    sendLoggedCommand("REDUNDANT_ACT", "Redundant Activation commanded");
    setMissionStatus("Redundant Activation commanded…");
  });
}

on("connection", ({ connected }) => {
  setConnBadge(connected);
  if (connected) {
    ws.sendCommand("LIST_PORTS");
  }
});

on("mode", (msg) => {
  applyModeUi(msg);
  appendMissionLog(
    "SET_MODE",
    `${msg.mode}${msg.port ? ` · ${msg.port}` : ""} — ${msg.message || ""}`,
    !!msg.ok
  );
  setMissionStatus(msg.message || `Mode: ${msg.mode}`, !!msg.ok);
});

on("ports", (msg) => {
  fillPortList(msg.ports || []);
  appendMissionLog("LIST_PORTS", `${(msg.ports || []).length} port(s) listed`, true);
});

on("telemetry", (data) => {
  if (!sessionActive) return;
  updateTelemetry(data);
  pushTelemetry(data);
  updateMap(data);
  updateOrientation(data);
  appendLog(data);
  const el = document.getElementById("session-badge");
  if (el && sessionActive) {
    const meta = getSessionMeta();
    el.textContent = `SESSION ACTIVE · ${meta.id} · ${meta.rowCount} pkts · ${getCurrentMode()}`;
  }
});

on("ack", (msg) => {
  const ok = !!msg.ok;
  if (
    msg.cmd === "RESET_PACKET" ||
    msg.cmd === "START" ||
    msg.cmd === "STOP" ||
    msg.cmd === "SET_MODE" ||
    msg.cmd === "LIST_PORTS"
  ) {
    // Already logged via session/mode handlers (or silent).
    if (msg.cmd === "SET_MODE" || msg.cmd === "LIST_PORTS") {
      return;
    }
    return;
  }
  setMissionStatus(`${msg.cmd}: ${msg.message}`, ok);
  appendMissionLog(msg.cmd || "ACK", msg.message || "", ok);
});

on("time_sync", (msg) => {
  const local = Date.now();
  const delta = local - Number(msg.pcEpochMs || local);
  document.getElementById("clock-delta").textContent = `Δt ${delta} ms`;
  setMissionStatus(`PC time synced (Δt ${delta} ms)`, true);
  appendMissionLog("SYNC_TIME", `clock check (Δt ${delta} ms)`, true);
});

function safeInit(name, fn) {
  try {
    fn();
  } catch (err) {
    console.error(`[GCS] ${name} init failed:`, err);
    setMissionStatus(`${name} failed to start: ${err.message}`, false);
  }
}

setExpandResizeHook(resizeAllVisuals);
initInfoTooltips();
safeInit("Charts", initCharts);
safeInit("Map", initMap);
safeInit("Orientation", initOrientation);
safeInit("Video", initVideo);
safeInit("Expand", initExpandControls);
safeInit("Mode", () =>
  initModeControls({
    send: (payload) => ws.send(payload),
    isSessionActive: () => sessionActive,
    onLog: appendMissionLog,
  })
);
bindControls();
setChartsPaused(true);
setSessionBadge();
applyModeUi({ mode: "simulated", ok: true, message: "Default simulated mode", port: "", baud: 9600 });