/* The releases of the project, straight from GitHub. releases.json is a copy for when GitHub does not answer. */
import "./theme.js";

const source = "https://api.github.com/repos/xEsurient/LeonidaPro/releases?per_page=100";
const cacheKey = "leonidapro-releases";
const cacheTime = 10 * 60 * 1000; /* GitHub allows 60 questions an hour */

const numbers = (release) => (release.tag_name.match(/\d+/g) ?? []).map(Number);
const newestFirst = (a, b) => {
  const [x, y] = [numbers(a), numbers(b)];
  return y[0] - x[0] || y[1] - x[1] || y[2] - x[2];
};
const isShown = (release) => !release.draft && /v\d+\.\d+\.\d+$/.test(release.tag_name);
/* Only what the site needs, and the same from both places. */
const keep = ({ tag_name, name, published_at, draft, prerelease, html_url, body, assets }) => ({
  tag_name, name, published_at, draft, prerelease, html_url, body,
  assets: assets.map(({ name, size, browser_download_url }) => ({ name, size, browser_download_url })),
});
const prepare = (list) => list.filter(isShown).map(keep).sort(newestFirst);
export const versionOf = (release) => release.tag_name.replace(/^.*v/, "");

async function read(url) {
  const answer = await fetch(url);
  if (!answer.ok) throw new Error(`${url}: ${answer.status}`);
  const list = await answer.json();
  if (!Array.isArray(list)) throw new Error(`${url}: not a list`);
  return list;
}

async function fromGitHub() {
  try {
    const saved = JSON.parse(localStorage.getItem(cacheKey));
    if (saved && Date.now() - saved.at < cacheTime) return saved.list;
  } catch { /* nothing usable is saved */ }
  const list = (await read(source)).map(keep);
  try {
    localStorage.setItem(cacheKey, JSON.stringify({ at: Date.now(), list }));
  } catch { /* asks again next time */ }
  return list;
}

/* Shows the copy at once, and then what GitHub has, if that is something else. */
export async function withReleases(show) {
  let isLive = false;
  let shown = "";
  const showNew = (list) => {
    const releases = prepare(list);
    const now = JSON.stringify(releases);
    if (now === shown) return; /* drawing it again would close what the visitor has opened */
    shown = now;
    show(releases);
  };
  const copy = read(new URL("../releases.json", import.meta.url)).then((list) => { if (!isLive) showNew(list); });
  const live = fromGitHub().then((list) => { isLive = true; showNew(list); });
  const results = await Promise.allSettled([copy, live]);
  if (results.every(({ status }) => status === "rejected")) show([]);
}

/* --- What a release says --------------------------------------------------------------------- */

const make = (tag, text, name) => {
  const element = document.createElement(tag);
  if (text) element.textContent = text;
  if (name) element.className = name;
  return element;
};

/* Only `code` and **bold**; all of it goes in as text, never as HTML. */
function write(element, text) {
  for (const part of text.split(/(`[^`]+`|\*\*[^*]+\*\*)/)) {
    if (part.length > 2 && part.startsWith("`")) element.append(make("code", part.slice(1, -1)));
    else if (part.length > 4 && part.startsWith("**")) element.append(make("strong", part.slice(2, -2)));
    else element.append(part);
  }
  return element;
}

/* The notes start with "## Changes" and "### title", and end with how to use it, which is the same for all. */
export function readNotes(release) {
  const body = (release.body ?? "").replaceAll("\r", "");
  const sum = body.match(/SHA-256: `([0-9a-f]{64})`/)?.[1];
  const start = body.indexOf("## Changes");
  if (start < 0) return { title: "", lines: [], sum };
  const lines = body.slice(start).split(/^## How to use/m)[0].split("\n").slice(1);
  const at = lines.findIndex((line) => line.startsWith("### "));
  const version = versionOf(release).replaceAll(".", "\\.");
  const title = at < 0 ? "" : lines[at].slice(4)
    .replace(new RegExp(`^LeonidaPro ${version}:?\\s*`), "")
    .replace(new RegExp(`\\s*\\(${version}\\)$`), "");
  return { title: title && title[0].toUpperCase() + title.slice(1), lines: lines.slice(at + 1), sum };
}

function writeNotes(place, lines) {
  let list = null;
  let open = null; /* what the next line may go on with */
  lines.forEach((line, i) => {
    const item = line.match(/^\s*[-*] (.*)/);
    const text = line.trim();
    if (!text) {
      open = null;
      if (!lines.slice(i + 1).find((next) => next.trim())?.match(/^\s*[-*] /)) list = null;
    } else if (item) {
      if (!list) place.append(list = make("ul"));
      list.append(open = make("li"));
      open.raw = item[1];
    } else if (open) {
      open.raw += ` ${text}`;
    } else if (text.startsWith("#") || (text.length < 40 && !/[.:]$/.test(text) && /^\s*[-*] /.test(lines[i + 1] ?? ""))) {
      list = null;
      place.append(make("h4", text.replace(/^#+ /, "")));
    } else {
      list = null;
      place.append(open = make("p"));
      open.raw = text;
    }
  });
  for (const element of place.querySelectorAll("li, p")) if (element.raw) write(element, element.raw);
}

export const dateOf = (release, options = { day: "numeric", month: "long", year: "numeric" }) => {
  const time = make("time", new Date(release.published_at).toLocaleDateString("en-GB", options));
  time.dateTime = release.published_at;
  return time;
};
export const payloadOf = (release) => release.assets.find(({ name }) => name.endsWith(".elf"));
export const sizeOf = (file) => `${(file.size / 1e6).toFixed(1)} MB`;

export function drawRelease(release, heading = "h2") {
  const { title, lines, sum } = readNotes(release);
  const article = make("article", "", "release");
  const version = versionOf(release);
  article.id = `v${version}`;
  const header = make("header");
  header.append(make(heading, version, "number"), dateOf(release));
  if (release.prerelease) header.append(make("span", "Pre-release"));
  article.append(header);
  if (title) article.append(make("p", title, "about"));
  if (lines.some((line) => line.trim())) writeNotes(article, lines);
  else if (!title) article.append(make("p", "This release has no notes.", "none"));
  const files = make("div", "", "files");
  const payload = payloadOf(release);
  const link = (text, url) => { const a = make("a", text); a.href = url; files.append(a); };
  if (payload) link(`Download ${payload.name} (${sizeOf(payload)})`, payload.browser_download_url);
  link("On GitHub", release.html_url);
  article.append(files);
  if (sum) {
    const details = make("details", "", "sum");
    details.append(make("summary", "SHA-256 of the file"), make("code", sum));
    article.append(details);
  }
  return article;
}
