// Install page logic: backup/restore with esptool-js and settings over USB.
// Nothing typed here leaves the computer except over the USB cable.
import { ESPLoader, Transport } from "./vendor/esptool.js";

const $ = (id) => document.getElementById(id);
const ESPRESSIF_VID = 0x303a;

function status(el, text, kind = "") {
  el.textContent = text;
  el.className = "status" + (kind ? " " + kind : "");
}

if (!("serial" in navigator)) {
  $("no-serial").hidden = false;
  for (const id of ["backup", "connect", "restore"]) $(id).disabled = true;
}

// ---- D-065: the checklist. A step gets a tick when it is done; steps 1, 2 and 5 are
// remembered in this browser, the rest is read from the device when connected.
const STEPS_KEY = "prylen-steps";
const remembered = new Set(JSON.parse(localStorage.getItem(STEPS_KEY) || "[]"));
function markDone(n, done = true, remember = false) {
  for (const el of document.querySelectorAll(`[data-step="${n}"]`)) el.classList.toggle("done", done);
  if (remember && done && !remembered.has(n)) {
    remembered.add(n);
    localStorage.setItem(STEPS_KEY, JSON.stringify([...remembered]));
  }
}
for (const n of remembered) markDone(n);
$("skip-backup").addEventListener("click", () => markDone(1, true, true));
$("show-pass").addEventListener("change", (e) => ($("pass").type = e.target.checked ? "text" : "password"));

fetch("manifest.json")
  .then((r) => r.json())
  .then((m) => ($("published").textContent = `Senaste version: ${m.version}`))
  .catch(() => ($("published").textContent = ""));

// Log of what esptool says, shown in English if something fails (B-019)
const log = [];
const terminal = {
  clean() {},
  writeLine(l) { log.push(l); if (log.length > 60) log.shift(); console.log(l); },
  write(t) { log.push(t); if (log.length > 60) log.shift(); console.log(t); },
};

// 115200 baud: over the C6's built-in USB the speed is the same anyway, and a
// baud change makes esptool-js reopen the port, which can restart the device.
class Flasher {
  constructor(port) { this.port = port; }
  async connect() {
    this.transport = new Transport(this.port, false);
    this.loader = new ESPLoader({ transport: this.transport, baudrate: 115200, romBaudrate: 115200, terminal });
    await this.loader.main();
  }
  async close(reset = true) {
    if (reset) { try { await this.loader.after("hard_reset"); } catch {} }
    try { await this.transport.disconnect(); } catch {}
  }
  async reconnect() { await this.close(false); await new Promise((r) => setTimeout(r, 500)); await this.connect(); }
}

async function choosePort() {
  return navigator.serial.requestPort({ filters: [{ usbVendorId: ESPRESSIF_VID }] });
}

// D-065: plain Swedish for the usual USB problems; the technical text comes last
function usbProblem(e) {
  const m = String(e?.message ?? e);
  if (e && e.name === "NotFoundError") return "Ingen pryl vald. Klicka igen och välj prylen i listan.";
  if (/open serial port|already open|InvalidStateError/i.test(m) || e?.name === "InvalidStateError")
    return "Kabeln är upptagen av något annat. Stäng installationsrutan, andra flikar med den här sidan och program som Arduino, och försök igen.";
  if (/NetworkError|device has been lost|disconnected/i.test(m))
    return "Kontakten med prylen bröts. Kontrollera kabeln (en del kablar kan bara ladda) och försök igen.";
  return null;
}

function failText(phase, e) {
  const plain = usbProblem(e);
  if (plain && plain.startsWith("Ingen pryl")) return plain;
  const tip = phase === "ansluta"
    ? " Prova att hålla in BOOT medan du slår på prylen med mittenknappen, och försök igen."
    : " Låt kabeln sitta kvar och försök igen.";
  const last = log.slice(-3).join(" | ");
  return (plain ? plain + " " : `Det gick inte att ${phase}.${tip} `) + `(Tekniskt: ${e?.message ?? e}` + (last ? `; ${last}` : "") + ")";
}

// ---- Step 1: backup, read in 1 MB pieces with retries ----
$("backup").addEventListener("click", async () => {
  const st = $("backup-status"), bar = $("backup-progress");
  $("backup").disabled = true;
  let phase = "ansluta", fl = null;
  try {
    const port = await choosePort();
    fl = new Flasher(port);
    status(st, "Ansluter…");
    await fl.connect();
    const id = await fl.loader.readFlashId();
    const size = 1 << ((id >> 16) & 0xff);
    const CHUNK = 1 << 20;
    const data = new Uint8Array(size);
    bar.hidden = false;
    phase = "läsa minnet";
    for (let addr = 0; addr < size; addr += CHUNK) {
      const len = Math.min(CHUNK, size - addr);
      for (let attempt = 1; ; attempt++) {
        try {
          const part = await fl.loader.readFlash(addr, len, (_p, done) => {
            bar.value = (addr + done) / size;
            status(st, `Läser… ${Math.floor(((addr + done) / size) * 100)} %`);
          });
          data.set(part, addr);
          break;
        } catch (e) {
          if (attempt >= 3) throw e;
          status(st, `Avbrott vid ${Math.floor((addr / size) * 100)} %, försöker igen (${attempt}/2)…`);
          await fl.reconnect();
        }
      }
    }
    const blob = new Blob([data], { type: "application/octet-stream" });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = `prylen-sakerhetskopia-${new Date().toLocaleDateString("sv-SE")}.bin`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
    status(st, "Klart! Filen ligger i Hämtade filer. Prylen startar om.", "ok");
    markDone(1, true, true);
  } catch (e) {
    console.error(e);
    status(st, failText(phase, e), "err");
  } finally {
    if (fl) await fl.close();
    $("backup").disabled = false;
    bar.hidden = true;
  }
});

// ---- Restore own backup ----
$("restore-file").addEventListener("change", () => ($("restore").disabled = !$("restore-file").files.length));
$("restore").addEventListener("click", async () => {
  const st = $("restore-status"), bar = $("restore-progress");
  const file = $("restore-file").files[0];
  if (!file) return;
  if (!confirm("Allt på prylen skrivs över med säkerhetskopian. Fortsätta?")) return;
  $("restore").disabled = true;
  let phase = "ansluta", fl = null;
  try {
    const data = new Uint8Array(await file.arrayBuffer());
    const port = await choosePort();
    fl = new Flasher(port);
    status(st, "Ansluter…");
    await fl.connect();
    phase = "skriva";
    status(st, "Skriver… låt kabeln sitta kvar.");
    bar.hidden = false;
    await fl.loader.writeFlash({
      fileArray: [{ data, address: 0 }],
      flashMode: "keep", flashFreq: "keep", flashSize: "keep",
      eraseAll: false, compress: true,
      reportProgress: (_i, written, total) => (bar.value = written / total),
    });
    status(st, "Klart! Prylen startar om.", "ok");
  } catch (e) {
    console.error(e);
    status(st, failText(phase, e), "err");
  } finally {
    if (fl) await fl.close();
    $("restore").disabled = false;
    bar.hidden = true;
  }
});

// ---- Step 3: settings over USB ("prylen ..." text commands) ----
class Link {
  constructor(port) { this.port = port; this.buf = ""; this.waiters = []; }
  async open() {
    await this.port.open({ baudRate: 115200 });
    this.writer = this.port.writable.getWriter();
    this.reader = this.port.readable.pipeThrough(new TextDecoderStream()).getReader();
    this.loop();
  }
  async loop() {
    try {
      for (;;) {
        const { value, done } = await this.reader.read();
        if (done) break;
        this.buf += value;
        let i;
        while ((i = this.buf.indexOf("\n")) >= 0) {
          const line = this.buf.slice(0, i).replace(/\r$/, "");
          this.buf = this.buf.slice(i + 1);
          const w = this.waiters.find((w) => line.startsWith("prylen "));
          if (w) { this.waiters.splice(this.waiters.indexOf(w), 1); w(line); }
        }
      }
    } catch {}
  }
  async send(line, timeout = 25000) {
    const reply = new Promise((resolve, reject) => {
      const t = setTimeout(() => reject(new Error("Prylen svarade inte")), timeout);
      this.waiters.push((l) => { clearTimeout(t); resolve(l); });
    });
    await this.writer.write(new TextEncoder().encode(line + "\n"));
    return reply;
  }
}

let link = null;
const b64 = (s) => btoa(String.fromCharCode(...new TextEncoder().encode(s)));

function showInfo(info) {
  const rows = [
    ["Version", info.version],
    ["Wifi", info.wifi === "connected" ? `ansluten till ${info.ssid} (${info.ip})` : info.wifi === "connecting" ? `ansluter till ${info.ssid}…` : "inte inställd"],
    ["Server", info.server || "inte inställd"],
    ["Prylnyckel", info.key ? "finns" : "saknas"],
    ["Batteri", info.battery < 0 ? "mäts…" : info.charging ? `laddar, cirka ${info.battery} %` : `${info.battery} %`],
    ["Senaste omstart", info.restart || "-"],
  ];
  const dl = $("info");
  dl.replaceChildren();
  for (const [k, v] of rows) {
    const dt = document.createElement("dt"); dt.textContent = k;
    const dd = document.createElement("dd"); dd.textContent = v;
    dl.append(dt, dd);
  }
  if (info.server && !$("server").value) $("server").value = info.server;
  markDone(2, !!info.version, true);
  markDone(3, info.wifi === "connected");
  markDone(4, !!info.server && !!info.key);
  // Saved networks (F-034), each with a remove button
  const ul = $("nets");
  ul.replaceChildren();
  for (const name of info.networks || []) {
    const li = document.createElement("li");
    const span = document.createElement("span");
    span.textContent = name;
    if (info.wifi === "connected" && info.ssid === name) {
      const em = document.createElement("em");
      em.textContent = "används";
      span.append(em);
    }
    const btn = document.createElement("button");
    btn.className = "btn small";
    btn.textContent = "Ta bort";
    btn.addEventListener("click", () => {
      if (!confirm(`Ta bort ${name} från prylen?`)) return;
      command(`prylen wifidel ${b64(name)}`, `${name} är borttaget.`);
    });
    li.append(span, btn);
    ul.append(li);
  }
}

async function refreshInfo() {
  const line = await link.send("prylen info", 5000);
  if (!line.startsWith("prylen ok ")) throw new Error(line);
  showInfo(JSON.parse(line.slice(10)));
}

$("connect").addEventListener("click", async () => {
  const st = $("settings-status");
  try {
    const port = await navigator.serial.requestPort({ filters: [{ usbVendorId: ESPRESSIF_VID }] });
    link = new Link(port);
    await link.open();
    status(st, "Pratar med prylen…");
    $("settings").hidden = false;
    let lastErr;
    for (let i = 0; i < 4; i++) {
      try { await refreshInfo(); lastErr = null; break; } catch (e) { lastErr = e; }
    }
    if (lastErr) throw new Error("Prylen svarade inte. Är Prylen installerad (steg 2)?");
    status(st, "Ansluten.", "ok");
    $("connect").disabled = true;
    for (const el of document.querySelectorAll(".linked")) el.hidden = false;
    for (const el of document.querySelectorAll(".needs-link")) el.hidden = true;
  } catch (e) {
    console.error(e);
    status(st, usbProblem(e) || e.message, "err");
  }
});

async function command(line, okText, busyText, st = $("settings-status")) {
  status(st, busyText || "Skickar…");
  try {
    const reply = await link.send(line);
    if (!reply.startsWith("prylen ok")) throw new Error(reply.replace("prylen err ", ""));
    status(st, okText, "ok");
    await refreshInfo();
    return true;
  } catch (e) {
    const msg = {
      "wifi-connect": "Kunde inte ansluta till wifi – kontrollera namn och lösenord. Prylen klarar bara 2,4 GHz-nät.",
      "bad-url": "Adressen måste börja med https://",
      "not-found": "Nätverket fanns inte sparat.",
      "bad-args": "Namnet eller lösenordet är för långt.",
      "Prylen svarade inte": "Prylen svarade inte. Kontrollera kabeln och att prylen är på.",
    }[e.message] || `Det gick inte: ${e.message}`;
    status(st, msg, "err");
    return false;
  }
}

$("save-wifi").addEventListener("click", () => {
  const ssid = $("ssid").value.trim(), pass = $("pass").value;
  if (!ssid) return status($("settings-status"), "Skriv nätverksnamnet först.", "err");
  command(`prylen wifi ${b64(ssid)} ${pass ? b64(pass) : "-"}`, "Wifi tillagt och anslutet!", "Ansluter till wifi… (upp till 20 sekunder)")
    .then((ok) => { if (ok) $("pass").value = ""; });
});

$("save-server").addEventListener("click", () => {
  const url = $("server").value.trim().replace(/\/+$/, "");
  if (!/^https:\/\/[^\s/]+/.test(url)) return status($("server-status"), "Adressen måste börja med https://", "err");
  command(`prylen server ${url}`, "Server sparad.", null, $("server-status"));
});

$("new-key").addEventListener("click", async () => {
  if (!confirm("En ny nyckel ersätter den gamla. Du måste klistra in den nya i Cloudflare. Fortsätta?")) return;
  const bytes = crypto.getRandomValues(new Uint8Array(32));
  const key = Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
  if (await command(`prylen key ${key}`, "Nyckeln är sparad på prylen. Lägg in den hos servern nu.", null, $("server-status"))) {
    $("key-value").textContent = key;
    $("key-box").hidden = false;
  }
});

$("copy-key").addEventListener("click", async () => {
  await navigator.clipboard.writeText($("key-value").textContent);
  $("copy-key").textContent = "Kopierad!";
  setTimeout(() => ($("copy-key").textContent = "Kopiera"), 2000);
});

// ---- Step 5: does the device reach the server with the right key? (D-065) ----
const CHECK_TEXT = {
  ok: "Allt fungerar: prylen når servern och nyckeln stämmer.",
  "no-wifi": "Prylen har inget wifi än – gör steg 3.",
  "no-server": "Serveradressen saknas – fyll i den i steg 4.",
  "no-key": "Prylnyckeln saknas – skapa en i steg 4.",
  busy: "Prylen är upptagen just nu. Försök igen om en stund.",
  "bad-key": "Servern svarar, men nyckeln stämmer inte. Skapa en ny nyckel i steg 4 och lägg in den hos servern.",
  "server-keys": "Servern svarar men saknar sina egna nycklar och behöver ställas in.",
  blocked: "Servern nekade anslutningen. Den tar bara emot anrop från Sverige.",
  unreachable: "Prylen når inte servern. Kontrollera adressen i steg 4 och att wifi fungerar.",
  "server-error": "Servern svarade med ett fel. Försök igen om en stund.",
};
$("check").addEventListener("click", async () => {
  const st = $("check-status");
  $("check").disabled = true;
  status(st, "Kontrollerar… (upp till 20 sekunder)");
  try {
    const reply = await link.send("prylen check", 30000);
    const m = reply.match(/^prylen ok check (\S+)/);
    const res = m ? m[1] : reply.replace("prylen err ", "");
    status(st, CHECK_TEXT[res] || `Det gick inte: ${res}`, res === "ok" ? "ok" : "err");
    $("try").hidden = res !== "ok";
    if (res === "unknown") status(st, "Prylen har en äldre version. Installera om i steg 2 eller vänta på uppdateringen.", "err");
  } catch (e) {
    status(st, e.message === "Prylen svarade inte" ? "Prylen svarade inte. Kontrollera kabeln." : e.message, "err");
  } finally {
    $("check").disabled = false;
  }
});
$("tried").addEventListener("click", () => {
  markDone(5, true, true);
  status($("check-status"), "Härligt! Prylen är klar att använda.", "ok");
  $("try").hidden = true;
});
