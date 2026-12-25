const APP = {
  name: "Pocket Explorer", fetching: "Packing the tools", writing: "Installing Pocket Explorer", done: "It opens on a list of its nine tools. Device info has the key for your phone.",
  progress(bar, pct) {                                // a suitcase on its way
    if (!bar.firstChild) bar.innerHTML = `<i><svg viewBox="0 0 64 42" aria-hidden="true"><path d="M22 9V3H42V9" fill="none" stroke="#16130a" stroke-width="4"/><rect x="4" y="9" width="56" height="30" rx="5" fill="#5b2bd9"/><path d="M16 9V39M48 9V39" stroke="#ffc400" stroke-width="4"/></svg></i><b></b>`;
    bar.firstChild.style.left = `calc((100% - 150px) * ${pct / 100})`; bar.lastChild.textContent = pct + "%";
  },
};
const TOOLS = [
  ["Wi-Fi explorer", "wifi", "Browse networks and follow one signal as you walk", "Sort and filter the list, see crowded channels, check which networks are open"],
  ["BLE explorer", "ble", "Browse Bluetooth gadgets and follow one to find it", "Name your own devices, see what they announce, watch a live signal graph"],
  ["IR remote", "ir", "Send a TV or appliance command", "Type in addresses, ranges of commands or your own pulse patterns"],
  ["Travel connection", "travel", "Join a saved hotel or cafe Wi-Fi and share it", "Set up the eight saved networks, open the hotel’s login page, check the connection"],
  ["Device info", "info", "Shows the Wi-Fi name and key for your phone", "Choose your radio region"],
  ["Phone remote", "remote", "Play, pause, skip, change the volume or press the camera shutter", "Your phone is what it controls. Pair it once in Bluetooth settings"],
  ["Trip journal", "journal", "Save a snapshot of the signals around you", "Name each stop, then download the journal"],
  ["Offline notes", "notes", "Shows the address to open", "Write and read your notes. This one needs the phone"],
  ["Radio World", "world", "Meet, collect and battle the creatures", "A wider world to wander, with every creature’s details"],
];
const shot = el("img", { alt: "The board’s screen" }), phone = document.querySelector("iframe");
const screen = makeBoard($("board"), { pcb: "#fff", onButton: (i, down) => { if (down) show(i === 1 ? at : (at + (i ? 1 : 8)) % 9, true); } });
screen.classList.add("pixels"); screen.append(shot);
let at = 8;
function page(p) { if (!phone.src.endsWith(p)) phone.src = "try/" + p; document.querySelectorAll("#tabs button").forEach(b => b.classList.toggle("on", b.dataset.p === p)); }
function show(i) { at = i; shot.src = `pics/${TOOLS[i][1]}.png`; [...$("tools").children].forEach((r, k) => r.classList.toggle("on", k === i)); }
TOOLS.forEach(([name, , alone, phoneUse], i) => $("tools").append(el("tr", { onclick: () => { show(i); page(i === 8 ? "world.html" : "dashboard.html"); } }, el("td", {}, el("button", { type: "button", textContent: name })), el("td", { textContent: alone }), el("td", { textContent: phoneUse }))));
document.querySelectorAll("#tabs button").forEach(b => { b.onclick = () => page(b.dataset.p); });
addEventListener("message", e => { if (e.source !== phone.contentWindow || e.data.from !== "pocket") return; const i = TOOLS.findIndex(t => t[0] === e.data.mode); if (i >= 0) show(i); });
for (const [p, text] of [["world", "Tour the creatures nearby"], ["crowd", "Zoom out to see the crowd"], ["card", "Every one has a card"], ["radar", "Hunt one down by signal"], ["dex", "Fill in all 45 kinds"], ["battle", "Settle who’s stronger"]]) $("shots").append(el("li", {}, el("img", { src: `pics/${p}.png`, alt: "" }), el("span", { textContent: text })));
show(8);

