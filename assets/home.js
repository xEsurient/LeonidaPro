import "./menu.js";
import { drawRelease, payloadOf, sizeOf, versionOf, withReleases } from "./releases.js";

withReleases(([newest]) => {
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
