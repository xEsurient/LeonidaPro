/* A copy of the menu to look around in. The names are those of the real one; nothing here reaches a console. */
import { currentTheme, themes, useTheme } from "./theme.js";

const page = (name, rows, told) => ({ name, rows, told });
const on = (name, told, value = false) => ({ name, told, value });
const act = (name, told, mark) => ({ name, told, mark });
const pick = (name, values, told, index = 0) => ({ name, values, told, index });

const portal = [
  "00. Start: Power and Button, Badger R&D Tower", "01. Downtown (L), Button D", "02. Balsero (iF), Button D",
  "03. Key Lento (Ei), Dot Button", "04. Penmarch Isle (S), Button A", "05. La Perle (P), Dot Lever",
  "06. Gellhorn (A), Lever A", "07. East Hamlet (Ss), Button A", "08. Gloriana Key (iN), Button A",
  "09. West Hamlet (G), Dot Lever", "10. Gellhorn (Me), Lever W", "11. South Hamlet (B), Lever D",
  "12. Breakwater Quarry (Y), Lever W", "13. Reactor 2, as Jason, 19:00 to 06:00",
].map((name, i) => act(name, "Goes there. The names say which button or lever, and when.", i < 3 ? "✓" : ""));

const theme = pick("Theme", themes.map(([name]) => name), "Changes the colors of the menu, and of this site.", currentTheme());
theme.changed = (index) => useTheme(index);

const main = page("Main Menu", [
  page("Player", [
    on("God mode"), act("Heal and refill armour"), on("No fall damage"), on("No ragdoll"), on("Endless stamina"),
    on("Endless focus"), on("Never wanted"), on("Fly through walls"), on("Super jump"), on("Super run"),
    page("More moves", [pick("Jump again in the air", ["Off", "Once", "Always"]), on("Dash in the air"), on("Glide"), act("Drop from the sky"), on("Walk through walls")]),
    on("Invisible"),
  ]),
  page("Fitness and relationship", [act("Max out Lucia and Jason"), pick("Person", ["Lucia", "Jason"]), pick("Strength level", ["Level 1", "Level 2", "Level 3", "Level 4"]), pick("Stamina level", ["Level 1", "Level 2", "Level 3", "Level 4"]), pick("Focus level", ["Level 1", "Level 2", "Level 3", "Level 4"]), act("Finish this week's training"), on("No break between trainings")]),
  page("Weapons", [act("All weapons"), act("Special weapons"), act("Give all guns"), act("Put a weapon on the ground"), act("Gold medals", "For the shooting ranges. Save your game in another slot first."), act("Aimbot and recoil"), on("Endless ammo"), on("Never reload")]),
  page("Items", [act("All items"), act("Give a starter kit"), act("Give me a stash bag"), act("Put an item on the ground")]),
  page("Clothes and looks", [act("Wardrobe", "Piece by piece, for who you play.")]),
  page("Vehicles", [act("Every version of a vehicle", "Over 6,000 liveries and builds, sorted by vehicle."), act("Get a vehicle"), act("Change parts and paint"), act("Garage", "10 banks with 10 slots each: room for 100 vehicles"), act("Repair, wash and refuel"), on("Unbreakable"), on("Endless fuel"), on("Boost with L3"), on("Jump with R3")]),
  page("Teleport", [
    act("To the waypoint"),
    page("Places and collectibles", [
      page("Easter Eggs (416)", [page("Vice City Portal, in Order (14)", portal), act("Ghost Ship, in Order (4)"), act("The Final Flush, in Order (29)"), act("UFO Abduction, in Order (11)"), act("Skunk Ape, in Order (20)"), act("Killer Karen, in Order (5)"), act("Bunkers (8)"), act("Cool Dog (8)")]),
      act("Landmarks (32)"), act("Street Art (134)"), act("Cocaine Flamingos (129)"), act("Meteorites (360)"), act("Gold Doubloons (107)"), act("Safes (394)"), act("ATMs (350)"), act("Stunt Jumps (131)"), act("Vehicle Spawns (399)"),
    ], "Over 10,000 places. The long lists are in parts."),
    act("My places"), act("Go through a list"), act("Phone scans (WAiNK)", "Goes to the next thing to scan and helps you to point the phone at it."), act("Check marks"), act("25 m ahead"), act("To my last vehicle"),
  ]),
  page("Unlock collectibles", [pick("List", ["Landmarks", "Curiosities", "Street Art", "Meteorites"]), act("Unlock the next one"), act("Unlock this whole list"), act("Unlock every list")], "The game marks them as found, and you stay where you are. Cannot be undone."),
  page("Money", [pick("Account", ["Cash", "Bank"]), act("Add"), act("Take away")]),
  page("People", [page("Hunting for Bret", [act("The whole deck", "Puts the animals that he wants in front of you."), act("Go to Bret")]), act("Call a bodyguard"), act("People and animals")]),
  page("World", [pick("Weather", ["Clear", "Rain", "Thunder", "Fog"]), on("Keep this weather"), on("Snow on the ground"), pick("Traffic", ["100%", "50%", "0%"]), pick("People", ["100%", "50%", "0%"]), on("Stop the clock")]),
  page("Camera", [act("Field of view and first person"), on("Free cam (Square: land there)"), on("Top-down cam"), on("Orbit cam (360)")]),
  page("Chaos", [on("Meteor shower"), on("Black hole for vehicles"), act("Shockwave"), act("Launch all vehicles")]),
  page("Quick wheel", [], "Triangle on a row puts it on the wheel."),
  page("Misc Menu", [on("60 FPS", "Lifts the limit of the game. What you get depends on the scene and the resolution."), pick("Resolution", ["Game", "1260p", "1080p"]), page("Overlay Menu", [on("Show the overlay", "", true), on("FPS", "", true), on("Frame time (ms)", "", true), on("CPU temperature", "", true), on("Fan speed", "", true)]), act("Radio"), on("Master key"), act("Reveal the whole map (for good)")]),
  page("Settings Menu", [theme, act("Layout")], "Themes, layout and the buttons that open the menu."),
  act("Turn everything off"),
], "");

const box = document.querySelector("[data-menu]");
const list = box.querySelector(".rows");
const told = document.querySelector("[data-told]");
const visible = 10;
const trail = [{ page: main, at: 0 }];

const hint = (row) => row.told || (row.rows ? `Opens ${row.name}.` : row.values ? "Left and right change it." : typeof row.value === "boolean" ? "Turns it on or off." : "In the real menu this happens at once.");

function draw(focus) {
  const { page: shown, at } = trail.at(-1);
  box.querySelector("[data-title]").textContent = shown.name.replace(/ \(\d+\)$/, "");
  box.querySelector("[data-at]").textContent = shown.rows.length ? `${at + 1}/${shown.rows.length}` : "0/0";
  list.replaceChildren(...shown.rows.map((row, i) => {
    const button = document.createElement("button");
    button.type = "button";
    button.tabIndex = i === at ? 0 : -1;
    button.className = i === at ? "on" : "";
    const add = (kind, text = "") => {
      const part = document.createElement("span");
      part.className = kind;
      part.textContent = text;
      button.append(part);
      return part;
    };
    if (row.mark) add("mark", row.mark).setAttribute("aria-label", "found");
    add("name", row.name);
    if (row.values) add("value", `‹ ${row.values[row.index]} ›`);
    if (typeof row.value === "boolean") {
      add(row.value ? "switch yes" : "switch");
      button.setAttribute("aria-pressed", String(row.value));
    }
    if (row.rows) add("more");
    button.addEventListener("click", () => { trail.at(-1).at = i; choose(); });
    const item = document.createElement("li");
    item.append(button);
    return item;
  }));
  const height = list.clientHeight / visible;
  const first = Math.min(Math.max(at - visible + 1, Math.round(list.scrollTop / height)), at);
  list.scrollTop = first * height;
  told.textContent = shown.rows.length ? hint(shown.rows[at]) : shown.told;
  if (focus) list.querySelector(".on")?.focus({ preventScroll: true });
}

function choose() {
  const row = trail.at(-1).page.rows[trail.at(-1).at];
  if (row?.rows) {
    trail.push({ page: row, at: 0 });
    list.scrollTop = 0;
  } else if (row?.values) {
    return change(1);
  } else if (typeof row?.value === "boolean") {
    row.value = !row.value;
  }
  draw(true);
}

function change(by) {
  const row = trail.at(-1).page.rows[trail.at(-1).at];
  if (row?.values) {
    row.index = (row.index + by + row.values.length) % row.values.length;
    row.changed?.(row.index);
  }
  draw(true);
}

function back() {
  if (trail.length > 1) trail.pop();
  draw(true);
  if (!list.querySelector(".on")) box.focus();
}

function step(by) {
  const level = trail.at(-1);
  const size = level.page.rows.length;
  if (size) level.at = (level.at + by + size) % size;
  draw(true);
}

box.addEventListener("keydown", (event) => {
  const does = { ArrowDown: () => step(1), ArrowUp: () => step(-1), ArrowRight: () => change(1), ArrowLeft: () => change(-1), Backspace: back, Escape: back }[event.key];
  if (does) {
    event.preventDefault();
    does();
  }
});
document.querySelector("[data-back]").addEventListener("click", back);
list.addEventListener("wheel", (event) => {
  const level = trail.at(-1);
  if (level.page.rows.length > visible) {
    const next = level.at + Math.sign(event.deltaY);
    if (next >= 0 && next < level.page.rows.length) {
      event.preventDefault();
      level.at = next;
      draw(false);
    }
  }
}, { passive: false });
draw(false);
