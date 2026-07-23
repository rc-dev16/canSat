let renderer;
let scene;
let camera;
let cansat;
let hostEl;

export function initOrientation() {
  const THREE = window.THREE;
  hostEl = document.getElementById("orientation-host");
  if (!THREE || !hostEl) {
    const readout = document.getElementById("orientation-readout");
    if (readout) readout.textContent = "3D library failed to load";
    return;
  }
  const width = hostEl.clientWidth || 300;
  const height = hostEl.clientHeight || 320;

  scene = new THREE.Scene();
  scene.background = new THREE.Color(0x0b1016);

  camera = new THREE.PerspectiveCamera(45, width / height, 0.1, 100);
  camera.position.set(2.4, 1.8, 2.8);
  camera.lookAt(0, 0, 0);

  renderer = new THREE.WebGLRenderer({ antialias: true });
  renderer.setSize(width, height);
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
  hostEl.innerHTML = "";
  hostEl.appendChild(renderer.domElement);

  const ambient = new THREE.AmbientLight(0xffffff, 0.55);
  const key = new THREE.DirectionalLight(0x9fdfff, 0.9);
  key.position.set(3, 4, 2);
  scene.add(ambient, key);

  const body = new THREE.Mesh(
    new THREE.CylinderGeometry(0.35, 0.35, 1.2, 24),
    new THREE.MeshStandardMaterial({ color: 0x3db8a0, metalness: 0.35, roughness: 0.45 })
  );
  const nose = new THREE.Mesh(
    new THREE.ConeGeometry(0.35, 0.35, 24),
    new THREE.MeshStandardMaterial({ color: 0xd4a017, metalness: 0.2, roughness: 0.5 })
  );
  nose.position.y = 0.775;

  cansat = new THREE.Group();
  cansat.add(body, nose);

  const axes = new THREE.AxesHelper(1.2);
  scene.add(cansat, axes);

  const grid = new THREE.GridHelper(4, 8, 0x2a3a4d, 0x1a2738);
  scene.add(grid);

  const animate = () => {
    requestAnimationFrame(animate);
    renderer.render(scene, camera);
  };
  animate();

  window.addEventListener("resize", resizeOrientation);
}

export function resizeOrientation() {
  if (!renderer || !camera || !hostEl) return;
  const w = hostEl.clientWidth || 300;
  const h = hostEl.clientHeight || 320;
  camera.aspect = w / h;
  camera.updateProjectionMatrix();
  renderer.setSize(w, h);
}

function degToRad(d) {
  return (d * Math.PI) / 180;
}

export function updateOrientation(data) {
  if (!cansat) return;
  cansat.rotation.set(degToRad(data.roll), degToRad(data.yaw), degToRad(data.pitch));
  const readout = document.getElementById("orientation-readout");
  readout.textContent = `R: ${data.roll.toFixed(1)}°  P: ${data.pitch.toFixed(1)}°  Y: ${data.yaw.toFixed(1)}°`;
}
