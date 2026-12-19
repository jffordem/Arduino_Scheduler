#pragma once
#include <pgmspace.h>

// The web page, served from flash at "/". It polls /api/status and
// /api/devices and draws everything in the browser.
static const char PAGE_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>netwatch</title>
<style>
  *, *::before, *::after { box-sizing: border-box; }
  body { margin: 0; background: #1a1a1a; color: #e0e0e0; font: 15px system-ui, sans-serif; }
  main { max-width: 860px; margin: 0 auto; padding: 1rem; }
  header { display: flex; align-items: baseline; gap: 1rem; margin-bottom: 1rem; }
  h1 { font-size: 1.3rem; margin: 0; }
  nav button { background: none; border: none; color: #999; font: inherit; padding: 0.3rem 0.6rem; cursor: pointer; border-bottom: 2px solid transparent; }
  nav button.on { color: #e0e0e0; border-bottom-color: #64b5f6; }
  .badge { background: #e57373; color: #1a1a1a; border-radius: 99px; padding: 0 0.45rem; font-size: 0.75rem; font-weight: 700; margin-left: 0.3rem; }
  .card { background: #242424; border-radius: 10px; padding: 1rem 1.1rem; margin-bottom: 1rem; }
  .banner { display: flex; align-items: center; gap: 0.9rem; }
  .dot { width: 14px; height: 14px; border-radius: 50%; flex-shrink: 0; background: #666; }
  .ok .dot, .dot.ok { background: #81c784; } .bad .dot, .dot.bad { background: #e57373; } .dot.off { background: #555; }
  .state { font-size: 1.35rem; font-weight: 700; }
  .ok .state { color: #81c784; } .bad .state { color: #e57373; }
  .muted { color: #999; font-size: 0.88rem; }
  .checks { display: flex; flex-wrap: wrap; gap: 0.4rem 1.4rem; margin-top: 0.7rem; font-size: 0.9rem; }
  .checks .pass { color: #81c784; } .checks .fail { color: #e57373; } .checks .skip { color: #999; }
  .bar { display: flex; height: 30px; gap: 1px; margin: 0.6rem 0 0.25rem; }
  .bar span { flex: 1; background: #333; border-radius: 1px; }
  .bar .g { background: #66bb6a; } .bar .a { background: #ffb74d; } .bar .r { background: #e57373; }
  .axis { display: flex; justify-content: space-between; color: #777; font-size: 0.75rem; }
  h2 { font-size: 1rem; margin: 0 0 0.6rem; }
  table { width: 100%; border-collapse: collapse; font-size: 0.9rem; }
  th { text-align: left; color: #999; font-weight: 500; padding: 0.3rem 0.4rem; border-bottom: 1px solid #333; }
  td { padding: 0.35rem 0.4rem; border-bottom: 1px solid #2e2e2e; vertical-align: middle; }
  tr.new td { background: #3a2a1a; }
  .tag { font-size: 0.7rem; border-radius: 4px; padding: 0.05rem 0.35rem; margin-left: 0.3rem; background: #333; color: #aaa; white-space: nowrap; }
  .tag.new { background: #ffb74d; color: #1a1a1a; font-weight: 700; }
  input[type=text] { background: #333; color: #e0e0e0; border: 1px solid #444; border-radius: 5px; padding: 0.3rem 0.45rem; font: inherit; width: 100%; min-width: 8rem; }
  input[type=text]:focus { border-color: #64b5f6; outline: none; }
  button.act { background: #333; color: #e0e0e0; border: 1px solid #555; border-radius: 6px; padding: 0.3rem 0.7rem; font: inherit; font-size: 0.85rem; cursor: pointer; }
  button.act:hover { background: #3d3d3d; }
  .mono { font-family: ui-monospace, monospace; font-size: 0.82rem; color: #bbb; }
  .row { display: flex; align-items: center; justify-content: space-between; gap: 1rem; flex-wrap: wrap; margin-bottom: 0.6rem; }
  .err { color: #e57373; }
  .ev td:first-child { width: 1.4rem; }
  .hidden { display: none; }
</style>
</head>
<body>
<main>
  <header>
    <h1>netwatch</h1>
    <nav>
      <button id="tab-status" class="on" onclick="show('status')">Status</button>
      <button id="tab-devices" onclick="show('devices')">Devices<span id="newcount"></span></button>
    </nav>
  </header>
  <div id="error" class="err"></div>

  <section id="status">
    <div class="card" id="banner"><div class="banner"><div class="dot"></div><div><div class="state">Checking…</div><div class="muted" id="since"></div></div></div><div class="checks" id="checks"></div></div>
    <div class="card">
      <h2>Last 24 hours <span class="muted" id="daypct"></span></h2>
      <div class="bar" id="bar"></div>
      <div class="axis"><span>24 h ago</span><span>12 h ago</span><span>now</span></div>
    </div>
    <div class="card">
      <h2>Outages and restarts</h2>
      <table class="ev"><tbody id="events"></tbody></table>
    </div>
    <div class="row muted" id="alertrow" style="margin-top:0.4rem">
      <span id="alertinfo"></span>
      <button class="act hidden" id="testbtn" onclick="testAlert()">Send test alert</button>
    </div>
    <div class="muted" id="netinfo"></div>
  </section>

  <section id="devices" class="hidden">
    <div class="card">
      <div class="row">
        <div id="devsummary" class="muted"></div>
        <button class="act" id="scanbtn" onclick="scanNow()">Scan now</button>
      </div>
      <table>
        <thead><tr><th></th><th>Name</th><th>IP</th><th>MAC</th><th>First seen</th><th>Last seen</th><th></th></tr></thead>
        <tbody id="devrows"></tbody>
      </table>
      <p class="muted">Name a device to mark it known. Devices tagged "private" use a random MAC address (common on phones), so they may reappear as a new device.</p>
    </div>
  </section>
</main>
<script>
const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"']/g, c => ({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"})[c]);
const CAUSE = { ok: "Online", wifi: "Wi-Fi down", router: "Router not responding", dns: "DNS not answering", internet: "Internet down", unknown: "Checking…" };
const CAUSE_LONG = {
  wifi: "netwatch lost its Wi-Fi connection",
  router: "the router stopped answering",
  dns: "the DNS server stopped answering",
  internet: "the router was fine but the internet was unreachable"
};
let tab = "status", editing = false;

function dur(s) {
  if (s == null || s < 0) return "";
  if (s < 60) return s + " s";
  if (s < 3600) return Math.round(s / 60) + " min";
  if (s < 86400) { const h = Math.floor(s / 3600), m = Math.round((s % 3600) / 60); return h + " h" + (m ? " " + m + " min" : ""); }
  const d = Math.floor(s / 86400), h = Math.round((s % 86400) / 3600); return d + " d" + (h ? " " + h + " h" : "");
}
const when = t => t ? new Date(t * 1000).toLocaleString([], { month: "short", day: "numeric", hour: "numeric", minute: "2-digit" }) : "—";
function ago(t, now) { return t && now ? dur(now - t) + " ago" : "—"; }

function show(name) {
  tab = name;
  for (const n of ["status", "devices"]) {
    $(n).classList.toggle("hidden", n !== name);
    $("tab-" + n).classList.toggle("on", n === name);
  }
  refresh();
}

async function get(url) {
  const r = await fetch(url, { cache: "no-store" });
  if (!r.ok) throw new Error("HTTP " + r.status);
  return r.json();
}
async function post(url, data) {
  const r = await fetch(url, { method: "POST", body: new URLSearchParams(data) });
  if (!r.ok) throw new Error("HTTP " + r.status);
}

function drawStatus(d) {
  const s = d.status.state, ok = s === "ok";
  const b = $("banner");
  b.className = "card " + (s === "unknown" ? "" : ok ? "ok" : "bad");
  b.querySelector(".state").textContent = CAUSE[s] || s;
  $("since").textContent = s === "unknown" ? "" : "for " + dur(d.status.sinceAgo);

  const l = d.last;
  if (l) {
    const item = (label, pass, ms, skip) => skip
      ? `<span class="skip">${label}: ${skip}</span>`
      : `<span class="${pass ? "pass" : "fail"}">${pass ? "✓" : "✗"} ${label}${pass && ms != null ? " " + ms + " ms" : ""}</span>`;
    $("checks").innerHTML =
      item("Wi-Fi", l.wifi, null) +
      item("Router", l.router, l.routerMs, !d.status.routerAnswersPing && !l.router ? "doesn't answer ping" : "") +
      item("DNS", l.dns, l.dnsMs) +
      item("Internet", l.internet, l.internetMs) +
      `<span class="muted">checked ${l.ago} s ago</span>`;
  }

  $("bar").innerHTML = d.day.map(p => `<span class="${p < 0 ? "" : p >= 100 ? "g" : p >= 50 ? "a" : "r"}"></span>`).join("");
  $("daypct").textContent = d.dayPercent != null ? "· " + d.dayPercent.toFixed(2) + "% online" : "· collecting data";

  const rows = d.events.map(e => {
    if (e.type === "boot")
      return `<tr><td><span class="dot off"></span></td><td>netwatch restarted <span class="muted">(${esc(e.reason)})</span></td><td class="muted">${when(e.start)}</td><td></td></tr>`;
    const length = e.open ? e.duration : (e.end && e.start ? e.end - e.start : null);
    return `<tr><td><span class="dot bad"></span></td><td>${esc(CAUSE[e.cause] || e.cause)}${e.open ? ' <span class="tag new">ongoing</span>' : ""}<div class="muted">${esc(CAUSE_LONG[e.cause] || "")}</div></td><td class="muted">${when(e.start)}</td><td>${dur(length)}</td></tr>`;
  });
  $("events").innerHTML = rows.join("") || `<tr><td></td><td class="muted">No outages recorded yet.</td></tr>`;

  const a = d.alerts || {};
  if (!a.enabled) {
    $("alertinfo").textContent = "Alerts: off (add NTFY_TOPIC to secrets.h)";
  } else {
    let t = `Alerts: on · ntfy topic ${a.topic} · ${a.sent} sent`;
    if (a.queued) t += ` · ${a.queued} waiting`;
    if (a.lastError) t += ` · last attempt failed: ${a.lastError}`;
    $("alertinfo").textContent = t;
  }
  $("testbtn").classList.toggle("hidden", !a.enabled);

  const n = d.network;
  $("netinfo").textContent = `${n.ssid} · signal ${n.rssi} dBm · netwatch at ${n.ip} · router ${n.gateway} · DNS ${n.dns} · up ${dur(d.board.uptime)}`;
}

function drawDevices(d) {
  const list = d.devices.slice().sort((a, b) =>
    (b.new - a.new) || (b.online - a.online) || (a.name || "~").localeCompare(b.name || "~") ||
    a.ip.split(".").pop() - b.ip.split(".").pop());
  const newCount = list.filter(x => x.new).length, online = list.filter(x => x.online).length;
  $("newcount").innerHTML = newCount ? `<span class="badge">${newCount}</span>` : "";
  const scan = d.scanning ? "scanning now…" : d.scanAgo >= 0 ? "last scan " + dur(d.scanAgo) + " ago" : "first scan shortly";
  $("devsummary").textContent = `${list.length} devices · ${online} online now · ${newCount} new · ${scan}`;
  if (editing) return;  // don't redraw under someone typing a name
  $("devrows").innerHTML = list.map(x => `
    <tr class="${x.new ? "new" : ""}">
      <td><span class="dot ${x.online ? "ok" : "off"}" title="${x.online ? "online" : "not seen in the last scan"}"></span></td>
      <td><input type="text" value="${esc(x.name)}" placeholder="${x.new ? "New device: name it" : "unnamed"}" data-mac="${x.mac}"></td>
      <td>${esc(x.ip)}</td>
      <td class="mono">${esc(x.mac)}${x.private ? '<span class="tag">private</span>' : ""}</td>
      <td class="muted">${when(x.first)}</td>
      <td class="muted">${x.online ? "now" : ago(x.last, d.now)}</td>
      <td>${x.new ? `<button class="act" onclick="ack('${x.mac}')">OK</button> ` : ""}<button class="act" onclick="forget('${x.mac}')" title="Remove from the list">✕</button></td>
    </tr>`).join("");
  for (const input of document.querySelectorAll("#devrows input")) {
    input.onfocus = () => editing = true;
    input.onblur = async () => {
      editing = false;
      await post("/api/devices/update", { mac: input.dataset.mac, name: input.value }).catch(showError);
      refresh();
    };
    input.onkeydown = e => { if (e.key === "Enter") input.blur(); };
  }
}

async function ack(mac) { await post("/api/devices/update", { mac, ack: "1" }).catch(showError); refresh(); }
async function forget(mac) {
  if (!confirm("Remove " + mac + " from the list? It will come back as new if it's seen again.")) return;
  await post("/api/devices/forget", { mac }).catch(showError); refresh();
}
async function scanNow() {
  $("scanbtn").disabled = true;
  await post("/api/scan", {}).catch(showError);
  setTimeout(() => { $("scanbtn").disabled = false; refresh(); }, 2000);
}
async function testAlert() {
  $("testbtn").disabled = true;
  await post("/api/alerts/test", {}).catch(showError);
  setTimeout(() => { $("testbtn").disabled = false; refresh(); }, 3000);
}
function showError(e) { $("error").textContent = "Couldn't reach netwatch (" + e.message + ")."; }

async function refresh() {
  try {
    if (tab === "status") drawStatus(await get("/api/status"));
    drawDevices(await get("/api/devices"));
    $("error").textContent = "";
  } catch (e) { showError(e); }
}
refresh();
setInterval(refresh, 10000);
</script>
</body>
</html>
)HTML";
