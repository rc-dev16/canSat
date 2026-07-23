/**
 * Expand a live dashboard panel into a centered overlay.
 * Moves the panel DOM (does not clone) so Chart/Leaflet/Three/video stay alive.
 */

let active = null;
let onAfterResize = () => {};

export function setExpandResizeHook(fn) {
  onAfterResize = typeof fn === "function" ? fn : () => {};
}

function ensureOverlay() {
  let root = document.getElementById("panel-expand-root");
  if (root) return root;

  root = document.createElement("div");
  root.id = "panel-expand-root";
  root.className = "panel-expand-root";
  root.hidden = true;
  root.innerHTML = `
    <div class="panel-expand-backdrop" data-expand-close></div>
    <div class="panel-expand-stage">
      <button type="button" class="btn panel-expand-close" data-expand-close aria-label="Close expanded panel">Close</button>
      <div class="panel-expand-slot"></div>
    </div>
  `;
  document.body.appendChild(root);

  root.addEventListener("click", (e) => {
    if (e.target.closest("[data-expand-close]")) {
      closeExpand();
    }
  });

  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && active) closeExpand();
  });

  return root;
}

function scheduleResize() {
  requestAnimationFrame(() => {
    onAfterResize();
    setTimeout(onAfterResize, 50);
    setTimeout(onAfterResize, 200);
  });
}

export function openExpand(panel) {
  if (!panel) return;
  if (active) closeExpand();

  const root = ensureOverlay();
  const slot = root.querySelector(".panel-expand-slot");
  const placeholder = document.createElement("div");
  placeholder.className = "panel-expand-placeholder";
  placeholder.dataset.forPanel = panel.className;
  placeholder.style.minHeight = `${Math.max(panel.offsetHeight, 120)}px`;
  placeholder.textContent = "Expanded — see center overlay";

  panel.parentNode.insertBefore(placeholder, panel);
  slot.appendChild(panel);
  panel.classList.add("panel-expanded");

  active = { panel, placeholder };
  root.hidden = false;
  document.body.classList.add("expand-open");
  scheduleResize();
}

export function closeExpand() {
  if (!active) return;
  const { panel, placeholder } = active;
  const root = ensureOverlay();
  const slot = root.querySelector(".panel-expand-slot");

  panel.classList.remove("panel-expanded");
  if (placeholder.parentNode) {
    placeholder.parentNode.insertBefore(panel, placeholder);
    placeholder.remove();
  }
  while (slot.firstChild) slot.removeChild(slot.firstChild);

  root.hidden = true;
  document.body.classList.remove("expand-open");
  active = null;
  scheduleResize();
}

export function initExpandControls() {
  ensureOverlay();
  document.querySelectorAll("[data-expand-target]").forEach((btn) => {
    btn.addEventListener("click", () => {
      const sel = btn.getAttribute("data-expand-target");
      const panel = document.querySelector(sel);
      if (!panel) return;
      if (active && active.panel === panel) {
        closeExpand();
      } else {
        openExpand(panel);
      }
    });
  });
}
