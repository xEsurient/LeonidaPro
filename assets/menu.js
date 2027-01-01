/* A copy of the menu to look around in. The names are those of the real one; nothing here reaches a console. */
import { drawBanner } from "./banner.js";
import { banners, look, onLook, setLook, themes } from "./theme.js";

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

const theme = pick("Theme", themes.map(({ name }) => name), "Changes the colors of the menu, and of this site.");
theme.changed = (index) => setLook({ theme: index });
const banner = pick("Banner", banners.map(({ name }) => name), "The pictures above and below the rows. They take on the colors of the theme.");
banner.changed = (index) => setLook({ banner: index });

const places = page("Places and collectibles", [
  page("Easter Eggs (416)", [page("Vice City Portal, in Order (14)", portal), act("Ghost Ship, in Order (4)"), act("The Final Flush, in Order (29)"), act("UFO Abduction, in Order (11)"), act("Skunk Ape, in Order (20)"), act("Killer Karen, in Order (5)"), act("Bunkers (8)"), act("Cool Dog (8)")]),
  act("Landmarks (32)"), act("Street Art (134)"), act("Cocaine Flamingos (129)"), act("Meteorites (360)"), act("Gold Doubloons (107)"), act("Safes (361)"), act("ATMs (350)"), act("Stunt Jumps (131)"), act("Vehicle Spawns (399)"),
], "Over 10,000 places in lists. Choose one to go there.");

/* In the order of the real menu. */
const main = page("Main Menu", [
  page("Player", [
    page("Fitness and relationship", [act("Max out Lucia and Jason"), on("Freeze the relationship"), pick("Person", ["Lucia", "Jason"]), on("Lock the criminal profile"), page("Fitness app", [pick("Strength level", ["Level 1", "Level 2", "Level 3", "Level 4"]), pick("Stamina level", ["Level 1", "Level 2", "Level 3", "Level 4"]), pick("Focus level", ["Level 1", "Level 2", "Level 3", "Level 4"]), act("Finish this week's training"), on("No break between trainings")]), act("Strength, stamina and focus"), on("Never hungry"), on("Never tired")], "Their fitness levels and training, the criminal profile, and how well they get on."),
    on("God mode"), act("Heal and refill armour"), on("No fall damage"), on("No ragdoll"), on("Endless stamina"), on("Endless focus"),
    on("Never wanted"), on("The world ignores me", "People, animals and police do not mind you."),
    pick("Police difficulty", ["Normal", "Very easy", "Easy", "Medium", "Hard", "Very hard"], "How quickly the police notice, recognize and find you."),
    page("Moves", [on("Super run"), on("Walk through walls"), on("Drunk walk", "You sway and stumble until you turn it off."), on("Super jump"), pick("Jump again in the air", ["Off", "Double", "Triple"], "Press your jump button again while you are in the air."), on("Dash in the air"), on("Fly through walls"), on("Glide"), act("Drop from the sky"), on("Sink to the sea floor"), on("Walk under water")], "Super run, super jump, flying, gliding, and walking through walls and under water."),
    page("Special powers", [on("Hulk"), act("Forcefield")], "Hulk and a forcefield."),
    on("Invisible"), act("Clean blood, dirt and water"),
  ], "Health, police, moves and powers, and the fitness of Lucia and Jason."),
  page("Weapons", [
    act("All weapons"), act("Special weapons", "Stay on one for a moment, and somebody shows you the real one."), act("Look at a unique weapon", "Somebody shows you the real one, with its own paint and parts. You do not get it."), act("Give all guns"), act("Saved loadouts", "Your weapons with their parts, look and ammo."), on("Endless ammo"), on("Never reload"), pick("Explosive shots", ["Off", "Grenade", "Sticky bomb", "Molotov"]),
    page("Bullets", [on("One shot kill"), on("Sleep bullets"), on("Rapid fire"), on("Forcefield bullets"), on("Guided rockets")], "What your shots do."),
    page("Aimbot", [on("Aimbot (hold L2)", "Helps you aim while you hold L2."), pick("Aim help", ["Assist", "Lock on"]), on("Lock on to the next after a kill"), on("Aim snap"), on("Silent aim (shots find the target)"), on("Triggerbot", "Shoots when your crosshair is on somebody."), act("Whom and where to aim")], "Aims for you. You choose whom and where."),
    page("ESP and skeletons", [on("ESP"), pick("Style of the boxes", ["Boxes", "Glow (lighter)", "Glow, only behind walls"]), on("Boxes around people", "", true), on("Skeletons"), pick("Names of people", ["Off", "Kind", "Full name"]), on("Health bars"), on("Distance to people"), on("Mark animals too"), on("Boxes around vehicles", "Not around your own."), on("Only what is in view"), on("Darker behind walls"), pick("Colour of the marks", ["By kind", "White", "Red", "Green", "Blue", "Yellow", "Pink"])], "Boxes, names and more on people and vehicles, also behind walls."),
    on("No recoil", "Shots do not move your aim."), pick("Laser sight", ["Off", "Red", "Green", "Blue"]), pick("Slow motion while aiming", ["Off", "While aiming (L2)", "While shooting (L2 + R2)"]), pick("Slow motion speed", ["x0.5", "x0.25", "x0.1"], "How slow it gets while you aim.", 1), act("Put a weapon on the ground"),
  ], "Get weapons, endless ammo, aimbot, no recoil, and marks on people and vehicles."),
  page("Vehicles", [
    act("Get a vehicle", "Every vehicle by its kind. R3 finds one by its name or make."),
    page("Garage", [act("Favourites"), act("Saved vehicles"), act("Save in a free slot"), act("Get the vehicle in this slot"), act("Save my vehicle in this slot"), act("Give it a name"), act("Add or remove favourite"), act("Clear this slot", "Asks once more before it deletes the saved vehicle.")], "Save up to 100 vehicles with their parts and paint."),
    page("Cars that Jason and Lucia own", [act("Cars they own", "Bring one, or go to it."), act("Make this car yours for good", "The one you sit in joins their real cars. It changes your save."), act("Take back the last car made yours")], "Bring one, go to it, or make another car yours for good."), act("Bring my last vehicle"), act("Repair, wash and refuel"), on("Unbreakable"), on("Endless fuel"),
    page("Drive to the waypoint", [act("Drive me there"), act("Get a driver", "Somebody takes the wheel and drives you there."), act("Stop")], "The game drives for you, or a driver takes you there."),
    page("Driving", [on("Boost with L3"), on("Stronger engine"), on("Jump with R3"), on("Drive through other vehicles"), on("Manual gears", "You change the gears yourself."), pick("Shift with", ["D-pad Left and Right", "L1 and R1"]), act("Attach the nearest trailer"), act("Release the trailer"), on("Show the speed"), pick("Speed in", ["km/h", "mph"]), pick("Speedometer style", ["Street", "Slim", "Simple", "Festival", "Classic"]), pick("Speedometer colours", ["Its own", "Menu theme", "Horizon"])], "Boost, manual gears, trailers and the speedometer."),
    page("Flying car, water and stunts", [on("Nitro always full"), on("Nitro in every car"), on("Speed limiter"), on("Flying car"), on("Drive on water"), on("Drive under water"), pick("Trick", ["Bunny hop", "Barrel roll", "Backflip", "Front flip", "360 spin", "Long jump", "Slingshot"]), on("Drive on two wheels"), on("Hydraulics"), on("Turns upright by itself"), on("No dents")], "Nitro, a flying car, driving on water, and tricks."),
    page("UFO", [act("Fly a UFO"), act("Leave the UFO"), act("Light on the saucer")], "A saucer to fly."),
    act("Change parts and paint"), act("Stance and wheels"), act("Handling and drift"), act("Doors, lights and windows"), act("License plate", "Your own text on it."),
  ], "Get a vehicle, the garage, repairs, driving, the UFO, and all that can be changed."),
  page("Teleport", [
    act("To the waypoint", "Set one on the map first. In a vehicle, it comes along."), act("Back to where I was"), act("To my last vehicle"), act("25 m ahead", "Also through walls."), act("50 m up"),
    places, act("My places", "Five places that you save yourself."), pick("Where to land", ["The best spot", "On the street", "On the roof", "Exactly there"], "For the places in the lists and for your waypoint."),
  ], "To the waypoint, to any place in the lists, to places of your own, and back."),
  page("Collectibles", [
    places, act("Go through a list", "One place after the other."), act("Phone scans (WAiNK)", "Goes to the next thing to scan and helps you to point the phone at it."), act("Check marks", "What you have found, and what the marks in the lists mean."), on("Mark the nearest one left", "A dot on the map. When you find it, the dot goes to the next one."),
    page("Unlock collectibles", [pick("List", ["Landmarks", "Curiosities", "Street Art", "Meteorites"]), act("Unlock the next one"), act("Unlock this whole list"), act("Unlock every list")], "The game marks them as found, and you stay where you are. Cannot be undone."),
  ], "Go to them one after the other, scan them, see what is left, or unlock them."),
  page("Missions", [act("Story"), act("Contacts and strangers"), act("Races and challenges"), act("Activities"), act("Restart from checkpoint", "For the mission that you are in."), act("Restart mission"), act("Skip this section"), act("Quit mission"), page("Hunting for Bret", [act("The whole deck", "Puts the animals that he wants in front of you."), act("Go to Bret")]), page("Cars for Moses, Randy and Wyman", [act("Cars for Moses"), act("Cars for Randy"), act("Cars for Wyman to scan"), act("Go to Moses' shop"), act("Go to Randy's showroom"), act("Go to Wyman's yard")]), act("Gold medals at the shooting ranges", "Save your game in another slot first.")], "Which are open, done or locked, and the way to their start."),
  page("Money", [pick("Account", ["Cash", "Bank"], "The bank holds at most $2,000,000."), pick("Amount", ["$1,000", "$10,000", "$100,000", "$500,000", "$1,000,000"]), act("Add"), act("Take away")], "Add cash or money in the bank, or take it away."),
  page("Items", [act("All items"), act("Give a starter kit"), act("Give me a stash bag"), act("Put an item on the ground")], "Get anything for the backpack, or put it on the ground."),
  page("Clothes and looks", [act("Wardrobe", "Piece by piece, for who you play."), on("Show it on somebody else first (test)", "Somebody like you wears it, and you stay as you are."), act("From people in the street", "Over 1,000 pieces that no shop has."), act("Saved outfits", "Eight each for Lucia and Jason."), act("Body shape", "Fat and muscle, for the whole body or a part of it.")], "Clothes, hair, tattoos, saved outfits, and the shape of the body."),
  page("People", [page("Bodyguards", [act("Call a bodyguard"), on("Bodyguards cannot be hurt"), on("Bodyguards on the map"), on("Bodyguards drive behind me"), pick("Convoy car", ["Granger", "Bison", "'98 Stanier", "'19 Buffalo", "Baller"]), act("Send all bodyguards away")], "They follow you, ride with you or drive behind you."), act("People and animals"), pick("They come as", ["Bystander", "Bodyguard", "Enemy"]), act("Remove everybody I got")], "Bodyguards, and any person or animal of the game."),
  page("World", [pick("Weather", ["Sunny", "Clear", "Clouds", "Overcast", "Fog", "Rain", "Thunderstorm", "Hurricane", "Sandstorm"]), on("Keep this weather", "For the weather that you set here."), pick("Wind", ["Natural", "Breeze", "Windy", "Strong wind", "Storm", "Hurricane"]), pick("Puddles", ["Natural", "None", "A few", "Many", "Everywhere"]), on("Snow on the ground", "Covers the ground around you."), page("World effects", [pick("Fireworks", ["Off", "A few", "Many", "Grand finale"], "High in the sky in front of you. Best at night."), on("Money rain", "Only to look at: you cannot pick up the notes."), pick("Kind of clouds", ["Natural", "None", "Few", "Scattered", "Thin layer", "Thick layer", "Hurricane", "Mixed", "Heavy mixed", "Tropical storm"]), pick("Fog and haze", ["Off", "Dense fog", "Sea fog", "Mist", "Haze", "Heavy haze", "Dust", "Smog", "Pitch black"], "On top of the weather that you have."), pick("In the air", ["Off", "Fireflies", "Butterflies", "Bees", "Falling leaves", "Embers"], "It comes along with you until you choose Off."), pick("Leave an effect here", ["Fountain", "Bonfire", "Torch", "Sparkler", "Flare", "Smoke", "Electric sparks", "Small lightning", "Steam", "Snow machine"], "Puts it where you stand, and it stays there."), pick("Waves", ["Natural", "Calm", "Light", "Medium", "Strong", "Storm", "Hurricane"], "How high they are, in any weather."), pick("Colour of the water", ["Natural", "Crystal clear", "Turquoise", "Deep blue", "Green", "Muddy", "Red", "Purple", "Milky", "Black"]), pick("Lights out", ["Off", "The city", "Everything"]), on("No gravity for vehicles"), on("Bouncy vehicles")], "Fireworks, money rain, clouds, fog, fireflies, the sea, lights out and cars without gravity."), page("Time of day", [act("One hour later"), act("One hour earlier"), on("Stop the clock"), on("Fast clock"), act("Dawn, 05:30"), act("Noon, 12:00"), act("Sunset, 19:00"), act("Midnight, 00:00")]), pick("Slow motion", ["Off", "x0.75", "x0.5", "x0.25"]), pick("Traffic", ["100%", "50%", "0%"]), pick("People", ["100%", "50%", "0%"]), act("Fill the streets now"), on("Master key", "Unlocks the doors near you."), act("Learn all safe codes (for good)", "It stays in your save, so you have to press it twice."), act("Reveal the whole map (for good)", "It stays in your save, so you have to press it twice.")], "Weather, effects, snow, time, slow motion, traffic, locked doors, safe codes and the whole map."),
  page("Chaos", [act("Zombies"), on("Meteor shower"), on("Black hole for vehicles"), on("Lightning storm"), on("Launch cars and people"), act("Shockwave"), act("Launch all vehicles")], "Zombies, explosions, lightning, riots and more."),
  page("Camera", [pick("Field of view", ["100%", "110%", "120%", "130%"]), page("Free, top-down and orbit camera", [on("Free cam (Square: land there)"), on("Top-down cam"), on("Orbit cam (360)"), on("Look at yourself (right stick)")]), on("First person on foot"), on("First person in vehicles"), act("Reset the camera")], "Field of view, first person, free camera, from above and around you."),
  page("Display", [on("60 FPS", "Lifts the limit of the game. What you get depends on the scene and the resolution."), pick("Resolution", ["As the game does", "Faster, 1260p", "Fastest, 1080p"]), page("Clean picture", [on("No vignette"), on("No dark edges"), on("No lens flare"), on("No bloom"), on("No depth of field"), on("No motion blur")]), act("Colours"), act("Picture sliders"), act("Screen effects", "145 of the game's own: dreams, lenses, cheats and more."), act("HUD and map"), page("Overlay", [on("Show the overlay", "", true), on("FPS", "", true), on("Frame time (ms)", "", true), on("CPU temperature", "", true), on("Fan speed", "", true)])], "60 FPS, resolution, the picture, the HUD and minimap, and the overlay."),
  page("Radio", [act("Next song"), act("Next station"), act("Songs of this station"), act("Songs of all stations"), on("Radio on foot", "The radio plays on when you get out.")], "Choose a station or a song, on foot and in every vehicle."),
  page("Quick access", [], "Your own page with rows from anywhere. Triangle on a row adds it."),
  page("Settings", [theme, act("My theme", "Make two themes of your own with sliders."), banner, pick("Design", ["Present", "Precise"], "There is a picture of both further down on this page."), pick("Menu style", ["Classic", "Categories"], "Categories shows the main menu beside each page."), pick("Notification style", ["Default", "Pill", "Card", "Medallion", "Colour block", "Small menu", "Countdown"], "What shows when you use a hotkey or the quick wheel."), act("Layout"), act("My own files", "A theme or a picture for the header from files that you put on the console."), act("Hotkeys"), page("Quick wheel", [act("Arrange the wheel", "Pick a row up and point where it goes."), act("Ready-made wheels", "Eight rows at once, for driving, fighting and more."), pick("Slow motion while it is open", ["Off", "x0.5", "x0.25", "x0.1"], "The game slows down while you choose.", 3)], "Choose what is on it. Triangle on a row puts it on the wheel too."), on("Search with R3", "", true), on("Start with everything off")], "How the menu looks, where it stands, its buttons, hotkeys and the quick wheel."),
  page("About", [on("Look for a new version", "", true), act("Stored copy", "The copy of the menu that starts next time. Press it twice to update it.")], "Version, updates, and the copy of the menu that starts next time."),
  act("Turn everything off", "All that changes the game. How the menu and the picture look stays."),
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
    if (row.mark) {
      const mark = add("mark", row.mark);
      mark.setAttribute("role", "img");
      mark.setAttribute("aria-label", "found");
    }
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
  if (event.altKey || event.ctrlKey || event.metaKey) return; /* those belong to the browser, such as Alt and Left to go back */
  const does = { ArrowDown: () => step(1), ArrowUp: () => step(-1), ArrowRight: () => change(1), ArrowLeft: () => change(-1), Backspace: back, Escape: back }[event.key];
  if (does) {
    event.preventDefault();
    does();
  }
});
document.querySelector("[data-back]").addEventListener("click", back);
/* The look can also be chosen further down on the page. */
onLook(() => {
  theme.index = look.theme;
  banner.index = look.banner;
  for (const canvas of box.querySelectorAll("canvas")) drawBanner(canvas, look.banner, canvas.dataset.banner);
  draw(false);
});
