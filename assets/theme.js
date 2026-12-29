/* The color themes of the menu, from menu/theme.cpp: left and right end of its bars. */
export const themes = [
  ["Coral Bay", "#e8705a", "#3a1a3c"],
  ["Ocean", "#1e5bff", "#0a1a5e"],
  ["Crimson", "#e8283c", "#5a0c14"],
  ["Lime", "#58c832", "#16480e"],
  ["Amber", "#f5a01e", "#5e360a"],
  ["Violet", "#8a48f0", "#2a125c"],
];

const key = "leonidapro-theme";

export function currentTheme() {
  try {
    const index = Number(localStorage.getItem(key));
    return themes[index] ? index : 0;
  } catch {
    return 0;
  }
}

export function useTheme(index) {
  const [, left, right] = themes[index];
  document.documentElement.style.setProperty("--left", left);
  document.documentElement.style.setProperty("--right", right);
  document.querySelector('meta[name="theme-color"]').content = right;
  try {
    localStorage.setItem(key, String(index));
  } catch {
    /* only for this visit then */
  }
}

useTheme(currentTheme());
