/* Draws the banners in the colors of a theme, as the menu does (base/core/src/images.cpp). */
import { banners, look, themes } from "./theme.js";

const pictures = new Map();
function load(url) {
  if (!pictures.has(url)) {
    pictures.set(url, new Promise((done, failed) => {
      const image = new Image();
      image.onload = () => done(image);
      image.onerror = () => { pictures.delete(url); failed(new Error(url)); };
      image.src = url;
    }));
  }
  return pictures.get(url);
}

const parts = (color) => [1, 3, 5].map((at) => parseInt(color.slice(at, at + 2), 16));

/* The city has colors of its own. For each brightness: the shares of the left, right and light color. */
const tints = [[0, 0, 40, 0], [40, 6, 170, 0], [75, 62, 205, 0], [125, 160, 90, 0], [178, 225, 10, 60], [205, 90, 0, 190], [225, 14, 0, 241], [255, 0, 0, 255]];
const shares = Array.from({ length: 256 }, (_, brightness) => {
  const above = Math.max(1, tints.findIndex(([at]) => at >= brightness));
  const [low, high] = [tints[above - 1], tints[above]];
  const at = (brightness - low[0]) / (high[0] - low[0]);
  return [1, 2, 3].map((i) => low[i] + (high[i] - low[i]) * at);
});

/* Into a canvas of the size of the picture. `what` is "header" or "footer". */
export async function drawBanner(canvas, index, what) {
  const { scene } = banners[index];
  const theme = themes[look.theme];
  const wanted = `${index} ${look.theme}`;
  canvas.dataset.wanted = wanted;
  let image;
  try {
    image = await load(new URL(`banners/${scene}/${what}.png`, import.meta.url).href);
  } catch {
    return; /* the bars below do without it */
  }
  if (canvas.dataset.wanted !== wanted) return; /* something else was chosen meanwhile */
  const context = canvas.getContext("2d", { willReadFrequently: true });
  context.drawImage(image, 0, 0);
  if (scene === "city" && theme.keepsCity) return; /* its own theme shows it as it is */
  const pixels = context.getImageData(0, 0, canvas.width, canvas.height);
  const { data } = pixels;
  const [left, right, light] = [theme.left, theme.right, scene === "map" ? theme.text ?? "#ffffff" : theme.light].map(parts);
  for (let i = 0; i < data.length; i += 4) {
    const [a, b, c] = scene === "city" ? shares[(77 * data[i] + 150 * data[i + 1] + 29 * data[i + 2]) >> 8] : [data[i], data[i + 1], data[i + 2]];
    for (let k = 0; k < 3; k++) data[i + k] = (a * left[k] + b * right[k] + c * light[k]) / 255; /* the array keeps it in 0 to 255 */
  }
  context.putImageData(pixels, 0, 0);
}
