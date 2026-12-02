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

fetch("manifest.json")
  .then((r) => r.json())
  .then((m) => ($("published").textContent = `Senaste version: ${m.version}`))
  .catch(() => ($("published").textContent = ""));

const terminal = { clean() {}, writeLine(l) { console.log(l); }, write(t) { console.log(t); } };

async function withLoader(fn) {
  const port = await navigator.serial.requestPort({ filters: [{ usbVendorId: ESPRESSIF_VID }] });
  const transport = new Transport(port, false);
  const loader = new ESPLoader({ transport, baudrate: 921600, romBaudrate: 115200, terminal });
  try {
    await loader.main();
    return await fn(loader);
  } finally {
    try { await loader.after("hard_reset"); } catch {}
    try { await transport.disconnect(); } catch {}
  }
}

// ---- Step 1: backup ----
$("backup").addEventListener("click", async () => {
  const st = $("backup-status"), bar = $("backup-progress");
  $("backup").disabled = true;
  try {
    status(st, "Ansluter… (välj prylen i listan)");
    const data = await withLoader(async (loader) => {
      const id = await loader.readFlashId();
      const size = 1 << ((id >> 16) & 0xff);
      status(st, `Läser ${Math.round(size / 1048576)} MB… låt kabeln sitta kvar.`);
      bar.hidden = false;
      return loader.readFlash(0, size, (_p, done, total) => (bar.value = done / total));
    });
    const blob = new Blob([data], { type: "application/octet-stream" });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = `prylen-sakerhetskopia-${new Date().toISOString().slice(0, 10)}.bin`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
    status(st, "Klart! Filen ligger i Hämtade filer. Prylen startar om.", "ok");
  } catch (e) {
    console.error(e);
    status(st, e.name === "NotFoundError" ? "Ingen pryl vald." : `Det gick inte: ${e.message}`, "err");
  } finally {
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
  try {
    const data = new Uint8Array(await file.arrayBuffer());
    status(st, "Ansluter… (välj prylen i listan)");
    await withLoader(async (loader) => {
      status(st, "Skriver… låt kabeln sitta kvar.");
      bar.hidden = false;
      await loader.writeFlash({
        fileArray: [{ data, address: 0 }],
        flashMode: "keep", flashFreq: "keep", flashSize: "keep",
        eraseAll: false, compress: true,
        reportProgress: (_i, written, total) => (bar.value = written / total),
      });
    });
    status(st, "Klart! Prylen startar om.", "ok");
  } catch (e) {
    console.error(e);
    status(st, e.name === "NotFoundError" ? "Ingen pryl vald." : `Det gick inte: ${e.message}`, "err");
  } finally {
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
    ["Batteri", `${info.battery} %`],
  ];
  const dl = $("info");
  dl.replaceChildren();
  for (const [k, v] of rows) {
    const dt = document.createElement("dt"); dt.textContent = k;
    const dd = document.createElement("dd"); dd.textContent = v;
    dl.append(dt, dd);
  }
  if (info.server && !$("server").value) $("server").value = info.server;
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
  } catch (e) {
    console.error(e);
    status(st, e.name === "NotFoundError" ? "Ingen pryl vald." : e.message, "err");
  }
});

async function command(line, okText, busyText) {
  const st = $("settings-status");
  status(st, busyText || "Skickar…");
  try {
    const reply = await link.send(line);
    if (!reply.startsWith("prylen ok")) throw new Error(reply.replace("prylen err ", ""));
    status(st, okText, "ok");
    await refreshInfo();
    return true;
  } catch (e) {
    const msg = { "wifi-connect": "Kunde inte ansluta till wifi – kontrollera namn och lösenord.", "bad-url": "Adressen måste börja med https://" }[e.message] || `Det gick inte: ${e.message}`;
    status(st, msg, "err");
    return false;
  }
}

$("save-wifi").addEventListener("click", () => {
  const ssid = $("ssid").value.trim(), pass = $("pass").value;
  if (!ssid) return status($("settings-status"), "Skriv nätverksnamnet först.", "err");
  command(`prylen wifi ${b64(ssid)} ${pass ? b64(pass) : "-"}`, "Wifi sparat och anslutet!", "Ansluter till wifi… (upp till 20 sekunder)")
    .then((ok) => { if (ok) $("pass").value = ""; });
});

$("save-server").addEventListener("click", () => {
  const url = $("server").value.trim().replace(/\/+$/, "");
  if (!/^https:\/\/[^\s/]+/.test(url)) return status($("settings-status"), "Adressen måste börja med https://", "err");
  command(`prylen server ${url}`, "Server sparad.");
});

$("new-key").addEventListener("click", async () => {
  if (!confirm("En ny nyckel ersätter den gamla. Du måste klistra in den nya i Cloudflare. Fortsätta?")) return;
  const bytes = crypto.getRandomValues(new Uint8Array(32));
  const key = Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
  if (await command(`prylen key ${key}`, "Nyckeln är sparad på prylen. Kopiera den till Cloudflare nu.")) {
    $("key-value").textContent = key;
    $("key-box").hidden = false;
  }
});

$("copy-key").addEventListener("click", async () => {
  await navigator.clipboard.writeText($("key-value").textContent);
  $("copy-key").textContent = "Kopierad!";
  setTimeout(() => ($("copy-key").textContent = "Kopiera"), 2000);
});
