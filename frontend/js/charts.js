const MAX_POINTS = 120;

const chartIds = [
  ["chart-altitude", "Altitude (m)", "altitude", "#3db8a0"],
  ["chart-pressure", "Pressure (hPa)", "pressure", "#6ea8fe"],
  ["chart-temperature", "Temperature (°C)", "temperature", "#d4a017"],
  ["chart-descent", "Descent Rate (m/s)", "descentRate", "#d64545"],
  ["chart-battery", "Battery (V)", "batteryVoltage", "#3ecf8e"],
];

let charts = {};
let paused = false;
let hasData = false;

function setEmptyState(visible, message) {
  const el = document.getElementById("graphs-empty");
  if (!el) return;
  el.hidden = !visible;
  if (message) el.textContent = message;
}

function makeChart(canvasId, label, color) {
  const ctx = document.getElementById(canvasId);
  return new window.Chart(ctx, {
    type: "line",
    data: {
      labels: [],
      datasets: [
        {
          label,
          data: [],
          borderColor: color,
          backgroundColor: color + "33",
          tension: 0.2,
          pointRadius: 0,
          borderWidth: 1.5,
        },
      ],
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,
      animation: false,
      plugins: {
        legend: {
          labels: { color: "#8ea0b5", boxWidth: 10, font: { size: 10 } },
        },
      },
      scales: {
        x: {
          ticks: { color: "#8ea0b5", maxTicksLimit: 5, font: { size: 9 } },
          grid: { color: "rgba(42,58,77,0.5)" },
        },
        y: {
          ticks: { color: "#8ea0b5", font: { size: 9 } },
          grid: { color: "rgba(42,58,77,0.5)" },
        },
      },
    },
  });
}

export function resizeCharts() {
  for (const chart of Object.values(charts)) {
    chart.resize();
  }
}

export function initCharts() {
  charts = {};
  hasData = false;

  if (typeof window.Chart !== "function") {
    setEmptyState(true, "Chart.js failed to load — check network / CDN.");
    return;
  }

  setEmptyState(true, "Waiting for live flight data…");

  for (const [id, label, , color] of chartIds) {
    charts[id] = makeChart(id, label, color);
  }

  requestAnimationFrame(() => resizeCharts());
  window.addEventListener("resize", resizeCharts);
}

export function setChartsPaused(value) {
  paused = value;
}

export function pushTelemetry(data) {
  if (paused) return;
  if (!Object.keys(charts).length) return;

  const label = String(data.packetCount);
  for (const [id, , key] of chartIds) {
    const chart = charts[id];
    if (!chart) continue;
    chart.data.labels.push(label);
    chart.data.datasets[0].data.push(data[key]);
    if (chart.data.labels.length > MAX_POINTS) {
      chart.data.labels.shift();
      chart.data.datasets[0].data.shift();
    }
    chart.update("none");
  }

  if (!hasData) {
    hasData = true;
    setEmptyState(false);
    resizeCharts();
  }
}

export function getChartCanvases() {
  return chartIds.map(([id]) => document.getElementById(id));
}

/** Named exports for every graph type in the session. */
export function getChartExports() {
  return chartIds.map(([id, label, key]) => {
    const chart = charts[id];
    const canvas = chart?.canvas || document.getElementById(id);
    const slug = key || id.replace(/^chart-/, "");
    return {
      name: slug,
      label,
      canvas,
      hasPoints: (chart?.data?.labels?.length || 0) > 0,
    };
  });
}

export function resetCharts() {
  hasData = false;
  setEmptyState(true, "Waiting for live flight data…");
  for (const chart of Object.values(charts)) {
    chart.data.labels = [];
    chart.data.datasets[0].data = [];
    chart.update("none");
  }
}
