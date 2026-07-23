const listeners = new Map();

function emit(event, detail) {
  const set = listeners.get(event);
  if (!set) return;
  for (const fn of set) fn(detail);
}

export function on(event, fn) {
  if (!listeners.has(event)) listeners.set(event, new Set());
  listeners.get(event).add(fn);
  return () => listeners.get(event).delete(fn);
}

export function createWsClient(url = `ws://${location.host}/ws`) {
  let socket = null;
  let retryMs = 1000;
  let closedByUser = false;

  function connect() {
    socket = new WebSocket(url);

    socket.addEventListener("open", () => {
      retryMs = 1000;
      emit("connection", { connected: true });
    });

    socket.addEventListener("close", () => {
      emit("connection", { connected: false });
      if (!closedByUser) {
        setTimeout(connect, retryMs);
        retryMs = Math.min(retryMs * 1.5, 8000);
      }
    });

    socket.addEventListener("message", (ev) => {
      let msg;
      try {
        msg = JSON.parse(ev.data);
      } catch {
        return;
      }
      if (msg.type === "telemetry") emit("telemetry", msg.data);
      else if (msg.type === "ack") emit("ack", msg);
      else if (msg.type === "time_sync") emit("time_sync", msg);
      else if (msg.type === "mode") emit("mode", msg);
      else if (msg.type === "ports") emit("ports", msg);
    });
  }

  connect();

  return {
    send(payload) {
      if (!socket || socket.readyState !== WebSocket.OPEN) return false;
      socket.send(JSON.stringify(payload));
      return true;
    },
    sendCommand(cmd, extra = {}) {
      return this.send({ cmd, ...extra });
    },
    close() {
      closedByUser = true;
      socket?.close();
    },
  };
}
