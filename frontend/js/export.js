const rows = [];
let sessionMeta = {
  id: null,
  startedAt: null,
  stoppedAt: null,
  active: false,
};

const CSV_HEADER = [
  "packetCount",
  "altitude",
  "pressure",
  "temperature",
  "descentRate",
  "batteryVoltage",
  "gpsAvailable",
  "latitude",
  "longitude",
  "payloadSeparated",
  "parachuteDeployed",
  "roll",
  "pitch",
  "yaw",
  "errorCode",
].join(",");

function stamp() {
  const d = new Date();
  const p = (n) => String(n).padStart(2, "0");
  return `${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}_${p(d.getHours())}${p(d.getMinutes())}${p(d.getSeconds())}`;
}

export function beginSession() {
  rows.length = 0;
  const id = stamp();
  sessionMeta = {
    id,
    startedAt: new Date().toISOString(),
    stoppedAt: null,
    active: true,
  };
  return sessionMeta;
}

export function endSession() {
  sessionMeta.active = false;
  sessionMeta.stoppedAt = new Date().toISOString();
  return { ...sessionMeta, rowCount: rows.length };
}

export function clearSession() {
  rows.length = 0;
  sessionMeta = {
    id: null,
    startedAt: null,
    stoppedAt: null,
    active: false,
  };
  return getSessionMeta();
}

export function getSessionMeta() {
  return { ...sessionMeta, rowCount: rows.length };
}

export function appendLog(data) {
  if (!sessionMeta.active) return;
  rows.push({ ...data });
}

export function clearLog() {
  rows.length = 0;
}

export function exportCsv() {
  if (!rows.length) {
    return { ok: false, message: "No session data to export. Start a session first." };
  }
  const id = sessionMeta.id || stamp();
  const lines = [CSV_HEADER];
  for (const d of rows) {
    lines.push(
      [
        d.packetCount,
        d.altitude,
        d.pressure,
        d.temperature,
        d.descentRate,
        d.batteryVoltage,
        d.gpsAvailable ? 1 : 0,
        d.latitude,
        d.longitude,
        d.payloadSeparated ? 1 : 0,
        d.parachuteDeployed ? 1 : 0,
        d.roll,
        d.pitch,
        d.yaw,
        d.errorCode,
      ].join(",")
    );
  }
  triggerDownload(new Blob([lines.join("\n")], { type: "text/csv" }), `cansat_session_${id}_telemetry.csv`);
  return { ok: true, message: `CSV saved (${rows.length} rows) for session ${id}` };
}

function dataUrlToBase64(dataUrl) {
  const i = dataUrl.indexOf(",");
  return i >= 0 ? dataUrl.slice(i + 1) : dataUrl;
}

function buildCombinedCanvas(list) {
  const gap = 16;
  const labelH = 28;
  const pad = 20;
  const widths = list.map((item) => item.canvas.width || item.canvas.clientWidth || 600);
  const heights = list.map((item) => item.canvas.height || item.canvas.clientHeight || 140);
  const width = Math.max(...widths, 640) + pad * 2;
  const height =
    pad * 2 +
    list.reduce((sum, _, i) => sum + labelH + heights[i] + gap, 0);

  const out = document.createElement("canvas");
  out.width = width;
  out.height = height;
  const ctx = out.getContext("2d");
  ctx.fillStyle = "#0b1016";
  ctx.fillRect(0, 0, width, height);

  let y = pad;
  list.forEach((item, i) => {
    ctx.fillStyle = "#d7e2ef";
    ctx.font = "600 16px sans-serif";
    ctx.fillText(item.label || item.name || `Graph ${i + 1}`, pad, y + 18);
    y += labelH;
    try {
      ctx.drawImage(item.canvas, pad, y, widths[i], heights[i]);
    } catch {
      ctx.fillStyle = "#8ea0b5";
      ctx.fillText("(could not draw chart)", pad, y + 20);
    }
    y += heights[i] + gap;
  });
  return out;
}

function triggerDownload(blob, filename) {
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 2000);
}

/**
 * Export every chart type in ONE zip (plus one combined PNG).
 * Browsers block multiple PNG downloads — zip avoids that.
 */
export async function exportGraphs(chartExports) {
  const list = (chartExports || []).filter((c) => c && c.canvas);
  if (!list.length) {
    return { ok: false, message: "No graphs to export. Start a session and wait for data." };
  }
  const id = sessionMeta.id || stamp();

  try {
    // Always save a single combined image with all graph types.
    const combined = buildCombinedCanvas(list);
    const combinedBlob = await new Promise((resolve) =>
      combined.toBlob((b) => resolve(b), "image/png")
    );
    if (combinedBlob) {
      triggerDownload(combinedBlob, `cansat_session_${id}_all_graphs.png`);
    }

    // Also pack each graph as its own PNG inside one zip download.
    if (typeof window.JSZip === "function") {
      const zip = new window.JSZip();
      const folder = zip.folder(`cansat_session_${id}_graphs`);
      for (const item of list) {
        const name = item.name || "graph";
        const dataUrl = item.canvas.toDataURL("image/png");
        folder.file(`${name}.png`, dataUrlToBase64(dataUrl), { base64: true });
      }
      // Include the combined sheet too.
      if (combinedBlob) {
        folder.file("all_graphs.png", combinedBlob);
      }
      const zipBlob = await zip.generateAsync({ type: "blob" });
      // Small delay so the PNG and zip don't collide in the download manager.
      await new Promise((r) => setTimeout(r, 400));
      triggerDownload(zipBlob, `cansat_session_${id}_all_graphs.zip`);
      return {
        ok: true,
        message: `Saved all ${list.length} graphs (combined PNG + ZIP) for session ${id}`,
      };
    }

    return {
      ok: true,
      message: `Saved combined PNG with all ${list.length} graphs for session ${id}`,
    };
  } catch (err) {
    return { ok: false, message: `Graph export failed: ${err.message}` };
  }
}
