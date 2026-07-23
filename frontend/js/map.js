let map;
let marker;
let trail;
let trailLatLngs = [];

export function initMap() {
  const L = window.L;
  if (!L) {
    const status = document.getElementById("map-status");
    if (status) status.textContent = "Map library failed to load";
    return;
  }
  map = L.map("map", { zoomControl: true }).setView([28.6139, 77.209], 15);
  L.tileLayer("https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png", {
    maxZoom: 19,
    attribution: "&copy; OpenStreetMap",
  }).addTo(map);

  trail = L.polyline([], { color: "#3db8a0", weight: 3 }).addTo(map);
  marker = L.circleMarker([28.6139, 77.209], {
    radius: 7,
    color: "#3db8a0",
    fillColor: "#3db8a0",
    fillOpacity: 0.9,
  }).addTo(map);

  setTimeout(() => resizeMap(), 200);
  window.addEventListener("resize", resizeMap);
}

export function resizeMap() {
  if (map) map.invalidateSize();
}

export function updateMap(data) {
  const status = document.getElementById("map-status");
  if (!data.gpsAvailable) {
    status.textContent = "GPS UNAVAILABLE — tracking paused (simulated dropout from cansat_sim)";
    return;
  }

  const latlng = [data.latitude, data.longitude];
  trailLatLngs.push(latlng);
  if (trailLatLngs.length > 500) trailLatLngs.shift();
  trail.setLatLngs(trailLatLngs);
  marker.setLatLng(latlng);
  map.panTo(latlng, { animate: false });
  status.textContent = `Simulated fix @ ${data.latitude.toFixed(5)}, ${data.longitude.toFixed(5)} (demo origin: New Delhi)`;
}

export function resetMapTrail() {
  trailLatLngs = [];
  trail?.setLatLngs([]);
}
