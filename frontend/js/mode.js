/**
 * Simulated vs Live Hardware mode controls.
 */

let currentMode = "simulated";
let onModeChange = () => {};

export function getCurrentMode() {
  return currentMode;
}

export function setModeChangeHandler(fn) {
  onModeChange = typeof fn === "function" ? fn : () => {};
}

export function applyModeUi(msg) {
  if (!msg) return;
  currentMode = msg.mode === "live" ? "live" : "simulated";

  const badge = document.getElementById("mode-badge");
  if (badge) {
    if (currentMode === "live") {
      const port = msg.port || "—";
      badge.textContent = `MODE: LIVE · ${port}`;
      badge.classList.add("badge-on");
      badge.classList.remove("badge-off", "badge-idle");
    } else {
      badge.textContent = "MODE: SIMULATED";
      badge.classList.add("badge-idle");
      badge.classList.remove("badge-on", "badge-off");
    }
  }

  const simBtn = document.getElementById("mode-sim");
  const liveBtn = document.getElementById("mode-live");
  if (simBtn && liveBtn) {
    simBtn.classList.toggle("mode-active", currentMode === "simulated");
    liveBtn.classList.toggle("mode-active", currentMode === "live");
  }

  const liveControls = document.getElementById("live-controls");
  if (liveControls) {
    liveControls.hidden = currentMode !== "live";
  }

  if (msg.port) {
    const portInput = document.getElementById("serial-port");
    const portSelect = document.getElementById("serial-port-select");
    if (portInput && !portInput.value) portInput.value = msg.port;
    if (portSelect) {
      const opt = [...portSelect.options].find((o) => o.value === msg.port);
      if (opt) portSelect.value = msg.port;
    }
  }
  if (msg.baud) {
    const baudSel = document.getElementById("serial-baud");
    if (baudSel) baudSel.value = String(msg.baud);
  }

  onModeChange(currentMode, msg);
}

export function fillPortList(ports) {
  const select = document.getElementById("serial-port-select");
  if (!select) return;
  const previous = select.value;
  select.innerHTML = "";
  const blank = document.createElement("option");
  blank.value = "";
  blank.textContent = ports?.length ? "Select a serial port…" : "No USB serial ports found";
  select.appendChild(blank);
  for (const p of ports || []) {
    const opt = document.createElement("option");
    opt.value = p;
    opt.textContent = p;
    select.appendChild(opt);
  }
  if (previous && [...select.options].some((o) => o.value === previous)) {
    select.value = previous;
  }
}

export function readLiveSettings() {
  const select = document.getElementById("serial-port-select");
  const input = document.getElementById("serial-port");
  const baudSel = document.getElementById("serial-baud");
  const fromSelect = select?.value || "";
  const fromInput = (input?.value || "").trim();
  return {
    serialPort: fromSelect || fromInput,
    baud: Number(baudSel?.value || 9600),
  };
}

export function initModeControls({ send, isSessionActive, onLog }) {
  const log = onLog || (() => {});

  const requestMode = (mode) => {
    if (isSessionActive()) {
      log("SET_MODE", "Stop the session before switching data mode", false);
      return;
    }
    const live = readLiveSettings();
    const payload = {
      cmd: "SET_MODE",
      mode,
      serialPort: live.serialPort,
      baud: live.baud,
    };
    const ok = send(payload);
    log(
      "SET_MODE",
      ok
        ? `requesting ${mode}${mode === "live" ? ` · ${live.serialPort || "no port"}` : ""}`
        : "WebSocket not connected",
      ok ? null : false
    );
  };

  document.getElementById("mode-sim")?.addEventListener("click", () => {
    requestMode("simulated");
  });
  document.getElementById("mode-live")?.addEventListener("click", () => {
    const liveControls = document.getElementById("live-controls");
    if (liveControls) liveControls.hidden = false;
    requestMode("live");
  });
  document.getElementById("btn-apply-live")?.addEventListener("click", () => {
    requestMode("live");
  });
  document.getElementById("btn-refresh-ports")?.addEventListener("click", () => {
    const ok = send({ cmd: "LIST_PORTS" });
    log("LIST_PORTS", ok ? "refreshing USB serial ports" : "WebSocket not connected", ok ? null : false);
  });
  document.getElementById("serial-port-select")?.addEventListener("change", (e) => {
    const input = document.getElementById("serial-port");
    if (input && e.target.value) input.value = e.target.value;
  });

  // Ask bridge for ports when UI loads (after WS connects — caller may also trigger).
}
