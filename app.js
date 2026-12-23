/* Arcadian web glue: starts the WebAssembly arcade, draws its 112x36 cell grid on a
   canvas, and forwards keyboard / mouse / touch input to it. No libraries. */
(function () {
  "use strict";
  var W = 112, H = 36;
  var GAMES = ["Breakout", "Connect Four", "Guess the Flag", "Guess the Number", "Hangman", "Minesweeper"];
  var $ = function (id) { return document.getElementById(id); };

  var params = new URLSearchParams(location.search);
  var gameParam = params.get("game");
  var gameIdx = (gameParam !== null && /^[0-5]$/.test(gameParam)) ? parseInt(gameParam, 10) : -1;
  var wantsPlay = params.has("play") || gameIdx >= 0;
  if (!wantsPlay) return;                       // landing page only

  var running = false, ready = false;
  var M = null;                                 // the emscripten Module

  /* ------------------------------------------------------------ view switch */
  $("landing").hidden = true;
  $("stage").hidden = false;
  document.title = (gameIdx >= 0 ? GAMES[gameIdx] + " - " : "") + "Arcadian";
  $("nowplaying").textContent = gameIdx >= 0 ? "Now playing: " + GAMES[gameIdx] : "Full arcade";
  if (gameIdx >= 0) window.arcadianGame = gameIdx;

  /* --------------------------------------------------------------- renderer */
  var cv = $("screen"), ctx = cv.getContext("2d", { alpha: false });
  var cw = 10, ch = 20, prev = new Uint32Array(W * H * 3), full = true;
  var FONT = "Consolas, 'DejaVu Sans Mono', Menlo, 'Courier New', monospace";
  var colorCache = {};
  function css(c) {
    var s = colorCache[c];
    if (s === undefined) {
      s = "#" + (c | 0x1000000).toString(16).slice(1);
      if (Object.keys(colorCache).length > 6000) colorCache = {};
      colorCache[c] = s;
    }
    return s;
  }
  function mix(a, b, t) {
    var r = Math.round(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t);
    var g = Math.round(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t);
    var bl = Math.round((a & 255) * (1 - t) + (b & 255) * t);
    return (r << 16) | (g << 8) | bl;
  }
  function fit() {
    var box = $("screenwrap").getBoundingClientRect();
    var dpr = window.devicePixelRatio || 1;
    var target = Math.max(320, Math.min(box.width * dpr, 2400));
    cw = Math.max(4, Math.floor(target / W));
    ch = cw * 2;
    cv.width = W * cw;
    cv.height = H * ch;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.font = Math.round(ch * 0.8) + "px " + FONT;
    full = true;
  }
  function drawCell(i, cp, fg, bg) {
    var x = (i % W) * cw, y = ((i / W) | 0) * ch;
    ctx.fillStyle = css(bg);
    ctx.fillRect(x, y, cw, ch);
    if (cp === 32 || cp === 0) return;
    var hh = ch >> 1, lw = Math.max(1, Math.round(cw / 8));
    switch (cp) {
      case 0x2580: ctx.fillStyle = css(fg); ctx.fillRect(x, y, cw, hh); return;           // upper half block
      case 0x2588: ctx.fillStyle = css(fg); ctx.fillRect(x, y, cw, ch); return;           // full block
      case 0x258C: ctx.fillStyle = css(fg); ctx.fillRect(x, y, cw >> 1, ch); return;      // left half block
      case 0x2591: ctx.fillStyle = css(mix(bg, fg, 0.3)); ctx.fillRect(x, y, cw, ch); return; // light shade
      case 0x2500: ctx.fillStyle = css(fg); ctx.fillRect(x, y + hh - (lw >> 1), cw, lw); return;
      case 0x2501: ctx.fillStyle = css(fg); ctx.fillRect(x, y + hh - lw, cw, lw * 2); return;
      case 0x2502: ctx.fillStyle = css(fg); ctx.fillRect(x + (cw >> 1) - (lw >> 1), y, lw, ch); return;
      case 0x256D: case 0x256E: case 0x256F: case 0x2570: {                               // rounded corners
        var cx = x + cw / 2, cy = y + hh, r = cw / 2;
        ctx.strokeStyle = css(fg); ctx.lineWidth = lw; ctx.beginPath();
        if (cp === 0x256D) { ctx.moveTo(cx, y + ch); ctx.lineTo(cx, cy + r); ctx.quadraticCurveTo(cx, cy, cx + r, cy); ctx.lineTo(x + cw, cy); }
        else if (cp === 0x256E) { ctx.moveTo(cx, y + ch); ctx.lineTo(cx, cy + r); ctx.quadraticCurveTo(cx, cy, cx - r, cy); ctx.lineTo(x, cy); }
        else if (cp === 0x256F) { ctx.moveTo(cx, y); ctx.lineTo(cx, cy - r); ctx.quadraticCurveTo(cx, cy, cx - r, cy); ctx.lineTo(x, cy); }
        else { ctx.moveTo(cx, y); ctx.lineTo(cx, cy - r); ctx.quadraticCurveTo(cx, cy, cx + r, cy); ctx.lineTo(x + cw, cy); }
        ctx.stroke();
        return;
      }
      case 0x25CF: ctx.fillStyle = css(fg); ctx.beginPath(); ctx.arc(x + cw / 2, y + hh, cw * 0.42, 0, 6.2832); ctx.fill(); return;   // circle
      case 0x25B6: ctx.fillStyle = css(fg); ctx.beginPath(); ctx.moveTo(x + cw * 0.2, y + ch * 0.22); ctx.lineTo(x + cw * 0.85, y + hh); ctx.lineTo(x + cw * 0.2, y + ch * 0.78); ctx.fill(); return;
      case 0x25BC: ctx.fillStyle = css(fg); ctx.beginPath(); ctx.moveTo(x + cw * 0.12, y + ch * 0.3); ctx.lineTo(x + cw * 0.88, y + ch * 0.3); ctx.lineTo(x + cw / 2, y + ch * 0.74); ctx.fill(); return;
      case 0x2716: ctx.strokeStyle = css(fg); ctx.lineWidth = lw * 1.6; ctx.beginPath();
        ctx.moveTo(x + cw * 0.15, y + ch * 0.3); ctx.lineTo(x + cw * 0.85, y + ch * 0.7);
        ctx.moveTo(x + cw * 0.85, y + ch * 0.3); ctx.lineTo(x + cw * 0.15, y + ch * 0.7); ctx.stroke(); return;
    }
    ctx.fillStyle = css(fg);
    ctx.fillText(String.fromCodePoint(cp), x + cw / 2, y + hh + ch * 0.04);
  }
  window.webPresent = function (heap, off) {
    var n = W * H;
    for (var i = 0; i < n; i++) {
      var o = off + i * 3, cp = heap[o], fg = heap[o + 1], bg = heap[o + 2], p = i * 3;
      if (!full && prev[p] === cp && prev[p + 2] === bg && (cp === 32 || prev[p + 1] === fg)) continue;
      prev[p] = cp; prev[p + 1] = fg; prev[p + 2] = bg;
      drawCell(i, cp, fg, bg);
    }
    full = false;
  };
  window.addEventListener("resize", fit);
  if (window.ResizeObserver) new ResizeObserver(fit).observe($("screenwrap"));
  fit();

  /* ------------------------------------------------------------------ sound */
  var actx = null, nextT = 0, skip = false;
  function ensureAudio() {
    try {
      if (!actx) { var AC = window.AudioContext || window.webkitAudioContext; if (AC) actx = new AC(); }
      if (actx && actx.state === "suspended") actx.resume();
    } catch (e) { actx = null; }
  }
  window.webSeq = function () {
    if (!actx) { skip = true; return; }
    var t = actx.currentTime;
    if (nextT - t > 0.4) { skip = true; return; }
    skip = false;
    if (nextT < t) nextT = t;
  };
  window.webTone = function (f, d) {
    if (skip || !actx) return;
    var dur = d / 1000;
    if (f > 0) {
      var o = actx.createOscillator(), g = actx.createGain();
      o.type = "square"; o.frequency.value = f;
      g.gain.setValueAtTime(0.035, nextT);
      g.gain.exponentialRampToValueAtTime(0.0001, nextT + dur);
      o.connect(g); g.connect(actx.destination);
      o.start(nextT); o.stop(nextT + dur + 0.02);
    }
    nextT += dur;
  };

  /* ------------------------------------------------------------------ input */
  function sendKey(vk, ch, down) { if (ready) M._web_key(vk, ch, down ? 1 : 0); }
  function sendMouse(x, y, b) { if (ready) M._web_mouse(x, y, b); }
  function tap(vk, ch) { sendKey(vk, ch, true); sendKey(vk, 0, false); }
  var kbd = $("kbd");
  function kbdFocused() { return document.activeElement === kbd; }

  window.addEventListener("keydown", function (e) {
    if (!running || kbdFocused() || e.ctrlKey || e.metaKey || e.altKey || e.keyCode === 229) return;
    ensureAudio();
    var ch = 0, k = e.key;
    if (k.length === 1) ch = k.codePointAt(0);
    else if (k === "Enter") ch = 13; else if (k === "Escape") ch = 27; else if (k === "Backspace") ch = 8; else if (k === "Tab") ch = 9;
    sendKey(e.keyCode, ch, true);
    if (!(e.keyCode >= 112 && e.keyCode <= 123)) e.preventDefault();      // keep F-keys for the browser
  });
  window.addEventListener("keyup", function (e) {
    if (!running || kbdFocused() || e.keyCode === 229) return;
    sendKey(e.keyCode, 0, false);
  });
  window.addEventListener("blur", function () { if (ready) M._web_blur(); });

  /* mouse + touch (pointer events cover both) */
  var btn = 0;
  function cellOf(e) {
    var r = cv.getBoundingClientRect();
    return [Math.max(0, Math.min(W - 1, Math.floor((e.clientX - r.left) / r.width * W))),
            Math.max(0, Math.min(H - 1, Math.floor((e.clientY - r.top) / r.height * H)))];
  }
  cv.addEventListener("pointerdown", function (e) {
    ensureAudio();
    try { cv.setPointerCapture(e.pointerId); } catch (x) { }
    var c = cellOf(e);
    btn = e.pointerType === "mouse" ? (e.buttons & 3) : 1;
    if (e.pointerType !== "mouse") sendMouse(c[0], c[1], 0);     // hover first, then press
    sendMouse(c[0], c[1], btn);
    e.preventDefault();
  });
  cv.addEventListener("pointermove", function (e) {
    var c = cellOf(e);
    sendMouse(c[0], c[1], e.pointerType === "mouse" ? (e.buttons & 3) : btn);
  });
  function up(e) { var c = cellOf(e); btn = 0; sendMouse(c[0], c[1], 0); }
  cv.addEventListener("pointerup", up);
  cv.addEventListener("pointercancel", up);
  cv.addEventListener("contextmenu", function (e) { e.preventDefault(); });

  /* touch pad buttons */
  var padBtns = document.querySelectorAll("#pad button[data-vk]");
  Array.prototype.forEach.call(padBtns, function (b) {
    var vk = +b.getAttribute("data-vk"), ch = +b.getAttribute("data-ch"), rep = b.getAttribute("data-rep") === "1";
    var t1 = null, t2 = null;
    function stop() {
      if (t1 === null && t2 === null && !b.classList.contains("on")) return;
      clearTimeout(t1); clearInterval(t2); t1 = t2 = null;
      b.classList.remove("on"); sendKey(vk, 0, false);
    }
    b.addEventListener("pointerdown", function (e) {
      e.preventDefault(); ensureAudio();
      try { b.setPointerCapture(e.pointerId); } catch (x) { }
      b.classList.add("on");
      sendKey(vk, ch, true);
      if (rep) t1 = setTimeout(function () { t2 = setInterval(function () { sendKey(vk, ch, true); }, 85); }, 380);
    });
    b.addEventListener("pointerup", stop);
    b.addEventListener("pointercancel", stop);
    b.addEventListener("lostpointercapture", stop);
    b.addEventListener("contextmenu", function (e) { e.preventDefault(); });
  });

  /* on-screen keyboard (phones): a hidden text input whose changes become key presses */
  var SENT = "........";
  function vkOf(c) {
    var u = c.toUpperCase().charCodeAt(0);
    if ((u >= 48 && u <= 57) || (u >= 65 && u <= 90) || u === 32) return u;
    return 0;
  }
  function resetKbd() { kbd.value = SENT; try { kbd.setSelectionRange(SENT.length, SENT.length); } catch (x) { } }
  $("btnKbd").addEventListener("click", function () {
    ensureAudio();
    if (kbdFocused()) { kbd.blur(); return; }
    resetKbd(); kbd.focus();
  });
  kbd.addEventListener("input", function () {
    var v = kbd.value, i = 0;
    while (i < v.length && i < SENT.length && v[i] === SENT[i]) i++;
    for (var r = i; r < SENT.length; r++) tap(8, 8);
    var added = v.slice(i);
    for (var a = 0; a < added.length; a++) tap(vkOf(added[a]), added.codePointAt(a));
    resetKbd();
  });
  kbd.addEventListener("keydown", function (e) {
    if (e.key === "Enter") { tap(13, 13); e.preventDefault(); }
    else if (e.key === "Escape") { tap(27, 27); kbd.blur(); e.preventDefault(); }
  });

  /* top bar buttons */
  $("btnSound").addEventListener("click", function () { ensureAudio(); tap(77, 109); cv.focus(); });
  var padOn = ("ontouchstart" in window) || (window.matchMedia && matchMedia("(pointer: coarse)").matches);
  function showPad() { $("pad").hidden = !padOn; }
  showPad();
  $("btnPad").addEventListener("click", function () { padOn = !padOn; showPad(); });
  $("btnFull").addEventListener("click", function () {
    var w = $("screenwrap");
    if (document.fullscreenElement) document.exitFullscreen();
    else if (w.requestFullscreen) w.requestFullscreen();
    else if (w.webkitRequestFullscreen) w.webkitRequestFullscreen();
  });
  document.addEventListener("fullscreenchange", function () { setTimeout(fit, 60); });

  /* ---------------------------------------------------------- start the wasm */
  window.webQuit = function () { running = false; ready = false; $("done").hidden = false; };
  function fail(msg) { running = false; $("loading").hidden = true; $("failmsg").textContent = msg; $("fail").hidden = false; }
  window.addEventListener("error", function (e) { if (!ready) fail("Could not start the arcade (" + (e.message || "error") + ")."); });

  window.Module = {
    print: function () { },
    printErr: function (t) { if (window.console) console.warn(t); },
    onRuntimeInitialized: function () { M = window.Module; ready = true; running = true; $("loading").hidden = true; cv.focus(); }
  };
  var s = document.createElement("script");
  s.src = "arcadian.js";
  s.onerror = function () { fail("arcadian.js was not found. Build it first (see README)."); };
  document.body.appendChild(s);
})();
