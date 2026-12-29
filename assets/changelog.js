import { dateOf, drawRelease, versionOf, withReleases } from "./releases.js";

const log = document.querySelector("[data-log]");
const versions = document.querySelector("[data-versions]");
const search = document.querySelector("[data-search]");
const status = document.querySelector("[data-status]");
let jumpedTo = -1; /* where the link to one release led; -1: not yet */

function filter() {
  const words = search.value.toLowerCase().split(/\s+/).filter(Boolean);
  let shown = 0;
  for (const article of log.children) {
    const text = article.textContent.toLowerCase();
    article.hidden = !words.every((word) => text.includes(word));
    versions.querySelector(`[href="#${article.id}"]`).parentElement.hidden = article.hidden;
    shown += article.hidden ? 0 : 1;
  }
  status.textContent = !log.children.length ? "The releases could not be loaded. They are on GitHub."
    : !shown ? "No release mentions that." : words.length ? `${shown} of ${log.children.length} releases` : "";
}

const seen = new IntersectionObserver((entries) => {
  for (const { isIntersecting, target } of entries) {
    if (!isIntersecting) continue;
    versions.querySelector("[aria-current]")?.removeAttribute("aria-current");
    versions.querySelector(`[href="#${target.id}"]`)?.setAttribute("aria-current", "true");
  }
}, { rootMargin: "-10% 0px -75%" });

withReleases((releases) => {
  const scrollBefore = scrollY;
  seen.disconnect();
  log.replaceChildren(...releases.map((release) => drawRelease(release)));
  versions.replaceChildren(...releases.map((release) => {
    const link = document.createElement("a");
    link.href = `#v${versionOf(release)}`;
    link.append(versionOf(release), dateOf(release, { day: "numeric", month: "short" }));
    const item = document.createElement("li");
    item.append(link);
    return item;
  }));
  versions.querySelector("a")?.setAttribute("aria-current", "true");
  for (const article of log.children) seen.observe(article);
  filter();
  /* Once more for the list from GitHub, unless the visitor has scrolled on. */
  const target = document.getElementById(location.hash.slice(1));
  if (target && (jumpedTo < 0 || Math.abs(scrollBefore - jumpedTo) < 2)) {
    target.scrollIntoView({ behavior: "instant" });
    jumpedTo = scrollY;
  }
});
search.addEventListener("input", filter);
