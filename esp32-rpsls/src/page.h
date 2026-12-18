#pragma once
#include <pgmspace.h>

// The game page, served from flash at "/".
static const char PAGE_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Rock Paper Scissors Lizard Spock</title>
<style>
  *, *::before, *::after { box-sizing: border-box; }
  body {
    margin: 0; min-height: 100vh; display: flex; align-items: center; justify-content: center;
    background: #1a1a1a; color: #e0e0e0; font: 16px system-ui, sans-serif;
  }
  .card { width: min(480px, 100vw - 2rem); padding: 1.5rem; background: #242424; border-radius: 12px; text-align: center; }
  h1 { font-size: 1.25rem; margin: 0 0 1.25rem; }
  .moves { display: grid; grid-template-columns: repeat(5, 1fr); gap: 0.5rem; }
  button {
    background: #333; color: #e0e0e0; border: 1px solid #555; border-radius: 8px;
    padding: 0.6rem 0.2rem; font: inherit; cursor: pointer;
  }
  button:hover { background: #3d3d3d; }
  button:disabled { opacity: 0.5; cursor: default; }
  .moves button .icon { display: block; font-size: 1.8rem; line-height: 1.2; }
  .moves button .name { font-size: 0.75rem; color: #aaa; text-transform: capitalize; }
  .result { margin: 1.5rem 0 0.25rem; font-size: 1.6rem; font-weight: 700; min-height: 2rem; }
  .result.win { color: #81c784; } .result.lose { color: #e57373; } .result.tie { color: #64b5f6; }
  .detail { color: #bbb; min-height: 1.4rem; text-transform: capitalize; }
  .score { display: flex; justify-content: center; gap: 1.5rem; margin: 1.25rem 0 1rem; color: #aaa; }
  .score b { display: block; font-size: 1.4rem; color: #e0e0e0; }
  .reset { font-size: 0.85rem; padding: 0.35rem 0.9rem; }
  .error { color: #e57373; min-height: 1.2rem; font-size: 0.9rem; }
</style>
</head>
<body>
<div class="card">
  <h1>Rock Paper Scissors Lizard Spock</h1>
  <div class="moves" id="moves"></div>
  <div class="result" id="result"></div>
  <div class="detail" id="detail">Pick a move.</div>
  <div class="score">
    <div><b id="wins">0</b>You</div>
    <div><b id="ties">0</b>Ties</div>
    <div><b id="losses">0</b>ESP32</div>
  </div>
  <button class="reset" id="reset">Reset score</button>
  <div class="error" id="error"></div>
</div>
<script>
const MOVES = [
  ["rock", "✊"], ["paper", "✋"], ["scissors", "✌️"],
  ["lizard", "🦎"], ["spock", "🖖"]
];
const ICON = Object.fromEntries(MOVES);
const $ = id => document.getElementById(id);
const buttons = [];

function showScore(s) {
  $("wins").textContent = s.wins;
  $("losses").textContent = s.losses;
  $("ties").textContent = s.ties;
}

async function call(url, opts) {
  $("error").textContent = "";
  try {
    const r = await fetch(url, opts);
    if (!r.ok) throw new Error("HTTP " + r.status);
    return await r.json();
  } catch (e) {
    $("error").textContent = "Couldn't reach the ESP32 (" + e.message + ").";
    return null;
  }
}

async function play(move) {
  buttons.forEach(b => b.disabled = true);
  const d = await call("/play?move=" + move);
  buttons.forEach(b => b.disabled = false);
  if (!d) return;
  const el = $("result");
  el.className = "result " + d.result;
  el.textContent = ICON[d.you] + "  vs  " + ICON[d.me] + "   " +
    ({ win: "You win!", lose: "ESP32 wins", tie: "Tie" })[d.result];
  $("detail").textContent = d.detail;
  showScore(d.score);
}

for (const [name, icon] of MOVES) {
  const b = document.createElement("button");
  b.innerHTML = '<span class="icon">' + icon + '</span><span class="name">' + name + '</span>';
  b.onclick = () => play(name);
  $("moves").appendChild(b);
  buttons.push(b);
}

$("reset").onclick = async () => {
  const d = await call("/reset", { method: "POST" });
  if (!d) return;
  showScore(d.score);
  $("result").textContent = "";
  $("result").className = "result";
  $("detail").textContent = "Pick a move.";
};

call("/score").then(d => d && showScore(d.score));
</script>
</body>
</html>
)HTML";
