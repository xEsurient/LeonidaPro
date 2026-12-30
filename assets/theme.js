/* The color themes and banners of the menu, from menu/theme.cpp and base/core/src/theme.cpp. Both are saved by their place.
 * `left`, `right`, `light` and `text` color the banner. LeonidaPro has its own colors for everything else: they are in style.css. */
export const themes = [
  { name: "LeonidaPro", left: "#e8486f", right: "#3c1670", light: "#ffd896", text: "#fff6ea" },
  { name: "Ocean", left: "#1e5bff", right: "#0a1a5e", light: "#ffdca8" },
  { name: "Crimson", left: "#e8283c", right: "#5a0c14", light: "#ffd08c" },
  { name: "Lime", left: "#58c832", right: "#16480e", light: "#ffec98" },
  { name: "Amber", left: "#f5a01e", right: "#5e360a", light: "#fff0be" },
  { name: "Violet", left: "#8a48f0", right: "#2a125c", light: "#ffc6dc" },
  { name: "Stock", left: "#e8705a", right: "#3a1a3c", light: "#ffe0b8", keepsCity: true },
];
export const banners = [
  { name: "Map lines", scene: "map" },
  { name: "Wetlands", scene: "wetlands" },
  { name: "City", scene: "city" },
];

const keys = { theme: "leonidapro-theme", banner: "leonidapro-scene" };
const read = (key, list) => {
  try {
    const index = Number(localStorage.getItem(key));
    return list[index] ? index : 0;
  } catch {
    return 0;
  }
};
export const look = { theme: read(keys.theme, themes), banner: read(keys.banner, banners) };
const followers = [];

/* What the other themes make from their two colors. Without these, style.css has those of LeonidaPro. */
const mix = (a, share, b) => `color-mix(in srgb, ${a} ${share}%, ${b})`;
const colorsOf = ({ left, right }) => ({
  "--left": left, "--right": right, "--ground": "#0d0a0f", "--soft": "#c3b9c1", "--heading": "#fff",
  "--button": mix(left, 68, "black"), "--button-over": mix(left, 80, "black"),
  "--bar-left": mix(left, 42, "transparent"), "--bar-right": mix(right, 70, "transparent"),
  "--row-left": mix(left, 48, "transparent"), "--row-right": mix(right, 70, "transparent"), "--edge-left": left, "--edge-right": right,
  "--on-left": left, "--on-right": mix(left, 45, right), "--raised": mix(left, 5, "rgb(255 255 255 / 0.045)"), "--sheet": "rgb(10 10 10 / 0.72)",
  "--off": "#706f7b", "--off-edge": "#29282f",
});

function apply() {
  const { style } = document.documentElement;
  for (const [name, color] of Object.entries(colorsOf(themes[look.theme]))) {
    if (look.theme === 0) style.removeProperty(name);
    else style.setProperty(name, color);
  }
  document.querySelector('meta[name="theme-color"]').content = getComputedStyle(document.documentElement).getPropertyValue("--right").trim();
  for (const follow of followers) follow();
}

/* What to change, such as { theme: 2 }. */
export function setLook(change) {
  Object.assign(look, change);
  try {
    for (const name of Object.keys(change)) localStorage.setItem(keys[name], String(look[name]));
  } catch {
    /* only for this visit then */
  }
  apply();
}

/* Calls it now and after each change. */
export function onLook(follow) {
  followers.push(follow);
  follow();
}

apply();
