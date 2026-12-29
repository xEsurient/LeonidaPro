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
