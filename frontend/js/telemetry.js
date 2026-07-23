function setText(id, value) {
  const el = document.getElementById(id);
  if (el) el.textContent = value;
}

function fmt(n, digits = 1, unit = "") {
  if (typeof n !== "number" || Number.isNaN(n)) return "—";
  return `${n.toFixed(digits)}${unit}`;
}

export function updateTelemetry(data) {
  setText("t-packet", String(data.packetCount ?? "—"));
  setText("t-altitude", fmt(data.altitude, 1, " m"));
  setText("t-pressure", fmt(data.pressure, 1, " hPa"));
  setText("t-temperature", fmt(data.temperature, 1, " °C"));
  setText("t-descent", fmt(data.descentRate, 2, " m/s"));
  setText("t-battery", fmt(data.batteryVoltage, 2, " V"));
  setText("t-gps", data.gpsAvailable ? "AVAILABLE" : "UNAVAILABLE");
  setText("t-lat", fmt(data.latitude, 5, "°"));
  setText("t-lon", fmt(data.longitude, 5, "°"));
  setText("t-sep", data.payloadSeparated ? "YES" : "NO");
  setText("t-chute", data.parachuteDeployed ? "DEPLOYED" : "STOWED");
  setText(
    "t-rpy",
    `${fmt(data.roll, 1)} / ${fmt(data.pitch, 1)} / ${fmt(data.yaw, 1)}`
  );

  const code = String(data.errorCode || "0000").padStart(4, "0").slice(0, 4);
  const digits = document.querySelectorAll("#error-digits span");
  digits.forEach((span, i) => {
    const bit = code[i] || "0";
    span.textContent = bit;
    span.classList.toggle("fault", bit === "1");
  });
}
