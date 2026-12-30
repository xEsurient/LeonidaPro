import "./menu.js";
import { drawBanner } from "./banner.js";
import { drawRelease, payloadOf, sizeOf, versionOf, withReleases } from "./releases.js";
import { look, onLook, setLook, themes } from "./theme.js";

withReleases((releases) => {
  const newest = releases.find(({ prerelease }) => !prerelease); /* as in payloads.json */
  if (!newest) return; /* the page then links to GitHub */
  const payload = payloadOf(newest);
  const button = document.querySelector("[data-download]");
  if (payload) {
    button.href = payload.browser_download_url;
    button.textContent = `Download ${versionOf(newest)}`;
    document.querySelector("[data-size]").textContent = `${payload.name}, ${sizeOf(payload)}`;
  }
  document.querySelector("[data-version]").textContent = `v${versionOf(newest)}`;
  document.querySelector("[data-newest]").replaceChildren(drawRelease(newest, "h3"));
});

/* The address for PS5 Payload Manager. */
const address = document.querySelector("[data-source]");
document.querySelector("[data-copy]").addEventListener("click", async () => {
  const told = document.querySelector("[data-copied]");
  try {
    await navigator.clipboard.writeText(address.href);
    told.textContent = "Copied. Paste it under Add Source.";
  } catch { /* not allowed here, so select it for the visitor */
    getSelection().selectAllChildren(address);
    told.textContent = "Your browser did not allow copying. The address is selected, so copy it yourself.";
  }
});

/* Themes and banners to choose from. They change the menu above as well. */
const swatches = document.querySelector("[data-themes]");
swatches.replaceChildren(...themes.map(({ name, left, right }, index) => {
  const button = document.createElement("button");
  button.type = "button";
  button.style.setProperty("--a", left);
  button.style.setProperty("--b", right);
  button.append(name);
  button.addEventListener("click", () => setLook({ theme: index }));
  return button;
}));
const choices = [...document.querySelectorAll("[data-choice]")];
let isNear = false; /* the pictures are only loaded when the visitor comes close */
function drawChoices() {
  [...swatches.children].forEach((button, index) => button.setAttribute("aria-pressed", String(index === look.theme)));
  for (const button of choices) {
    const index = Number(button.dataset.choice);
    button.setAttribute("aria-pressed", String(index === look.banner));
    if (isNear) drawBanner(button.querySelector("canvas"), index, "header");
  }
}
for (const button of choices) button.addEventListener("click", () => setLook({ banner: Number(button.dataset.choice) }));
onLook(drawChoices);
new IntersectionObserver((entries, watcher) => {
  if (!entries.some(({ isIntersecting }) => isIntersecting)) return;
  watcher.disconnect();
  isNear = true;
  drawChoices();
}, { rootMargin: "600px" }).observe(swatches);
