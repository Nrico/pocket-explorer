"""The two phone pages with a stand-in for the board and made-up signals, so they can be tried without one."""
ENV, APP_ROOM = "pocket", 0x300000

STAND_IN = """<style>html{scrollbar-width:none}</style><script>
// Every network, device and place in here is made up.
(() => {
  const t0 = Date.now(), wave = (i, a) => Math.round(a * Math.sin((Date.now() - t0) / 1700 + i * 2));
  const wifi = [["Harbour Cafe", -44, 1, 0], ["Night Train", -57, 6, 3], ["Gate Garden", -66, 11, 3], ["Quiet Corner", -71, 6, 7], ["Harbour Cafe", -74, 11, 0], ["(hidden)", -82, 3, 3]];
  const ble = [["Bike light", -49, "Battery", "0x180f", -1, ""], ["Weather pebble", -58, "Environmental", "0x181a", -1, ""], ["Earbuds", -63, "Battery", "0x180f", 76, "My earbuds"], ["Heart strap", -77, "Heart rate", "0x180d", -1, ""]];
  const hist = (i, r) => Array.from({ length: 14 }, (_, k) => r + Math.round(5 * Math.sin(k * .8 + i)));
  let mode = "Wi-Fi explorer", message = "Ready", notes = "Lisbon, day 1\\n\\nHotel: Rua do Exemplo 12, room 4\\nTrain: 9:40, platform 2\\nBakery with the blue door";
  const MODES = ["Home", "Wi-Fi explorer", "BLE explorer", "IR remote", "Travel connection", "Device info", "Phone remote", "Trip journal", "Offline notes", "Radio World"];
  const reply = {
    status: () => ({ worldView: 0, hunting: false, worldSelection: "", worldSelectionRevision: 0, version: 3, session: "demo", uptime: Date.now() - t0, mode, message, ap: "Pocket-1a2b", ip: "192.168.4.1", clients: 1, uplink: "disconnected", nat: false, rotation: 0, imuReady: true, heap: 140000,
      irRunning: false, irSent: 0, wifiFocus: mode === "BLE explorer" ? "" : "DE:00:00:00:00:01", bleFocus: "DE:00:00:00:01:02", wifiAge: 2, wifiBusy: false, bleBusy: true, remoteConnected: false, remotePaired: false, connection: "Not connected",
      observations: { wifi: wifi.map(([name, r, channel, auth], i) => ({ name, address: "DE:00:00:00:00:0" + (i + 1), rssi: r + wave(i, 3), channel, auth, age: 1, history: hist(i, r) })),
        ble: ble.map(([name, r, kind, service, company, favorite], i) => ({ name, address: "DE:00:00:00:01:0" + i, rssi: r + wave(i, 3), kind, service, company, favorite, age: i, history: hist(i, r) })) } }),
    config: () => ({ storage: true, country: "US", active: 0, profiles: Array.from({ length: 8 }, (_, slot) => ({ slot, used: slot < 2, name: ["Hotel", "Cafe"][slot] || "", ssid: ["Gate Garden", "Harbour Cafe"][slot] || "", secured: slot === 0 })), favorites: Array.from({ length: 8 }, (_, slot) => ({ slot, used: slot === 0, label: slot ? "" : "My earbuds", address: slot ? "" : "DE:00:00:00:01:02" })) }),
    network: () => ({ state: "Not connected", busy: false, gatewayMs: -1, dnsMs: -1, httpCode: 0, portal: "", samples: [] }), dex: () => ({ species: [] }), "world/settings": () => ({ sweep: 1, bleActive: false, together: true }),
  };
  window.fetch = async (url, o = {}) => {
    const path = new URL(url, "http://board/").pathname.replace("/api/", ""), text = s => new Response(s);
    if (path === "notes") { if (o.method === "POST") { notes = new URLSearchParams(o.body).get("text") || ""; return text("Saved (only in this demo)"); } return text(notes); }
    if (o.method === "POST") { if (path === "mode") { mode = MODES[+new URLSearchParams(o.body).get("mode")]; parent.postMessage({ from: "pocket", mode }, "*"); return text("The board is now showing " + mode); } return text("This is a demo, so nothing was sent."); }
    return reply[path] ? new Response(JSON.stringify(reply[path]()), { headers: { "Content-Type": "application/json" } }) : new Response("", { status: 404 });
  };
  addEventListener("load", () => { const d = document.getElementById("demo"); if (d) { d.click(); const h = document.getElementById("habitat"); setTimeout(() => scrollTo(0, h.getBoundingClientRect().top + scrollY - 12), 300); } });
  // Links between the two pages, and anything else a real board would serve
  addEventListener("click", e => { const a = e.target.closest("a[href]"); if (!a) return; const h = a.getAttribute("href"); if (h === "/world" || h === "/") { e.preventDefault(); location.href = h === "/" ? "dashboard.html" : "world.html"; } else if (h[0] !== "#") e.preventDefault(); }, true);
})();
</script>"""

def make(root, docs):
    (docs / "try").mkdir()
    for name, out in (("page.h", "dashboard.html"), ("world.h", "world.html")):
        s = (root / "src" / name).read_text(); s = s[s.index('R"'):]; tag = s[2:s.index("(")]; s = s[s.index("(") + 1:s.rindex(")" + tag + '"')]
        assert s.count("__TOKEN__") == 1 and s.count("<style>") >= 1, name
        (docs / "try" / out).write_text(s.replace("__TOKEN__", "demo").replace("<style>", STAND_IN + "<style>", 1))
