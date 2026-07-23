/** Bind aria labels from data-info; visual tooltips use CSS ::after. */

export function initInfoTooltips() {
  document.querySelectorAll("[data-info]").forEach((el) => {
    const text = el.getAttribute("data-info");
    if (!text) return;
    if (!el.getAttribute("aria-label")) {
      el.setAttribute("aria-label", text);
    }
  });
}
