// Simulador web de PagoGotchi: copia del firmware de arduino_code/pagogotchi_app
// (Heltec V4 + TFT 480x320 tactil). Las pantallas, medidas, colores, textos y
// reglas siguen a ui.cpp, pagogotchi_app.ino, charges.cpp y storage.cpp.
// El gateway y el servidor son simulados: nada sale de esta pagina.
(function () {
  "use strict";

  // Incrustado en la pagina publica: solo la pantalla, en modo demo, sin guardar
  // nada en el navegador y arrancando solo cuando se ve.
  const EMBED = !!window.PAGOGOTCHI_EMBED;
  // Las hojas de Gotchi estan junto a este archivo, sea cual sea la pagina.
  const BASE = document.currentScript ? document.currentScript.src.replace(/[^/]*$/, "") : "";
  // La pantalla del equipo nombra al proveedor de pagos; la pagina publica no lo
  // nombra (regla de su README): ahi se muestra el texto neutro de `publico`.
  const pub = (real, publico) => (EMBED ? publico : real);

  // ------------------------------------------------------------- Constantes
  const SCREEN_W = 480, SCREEN_H = 320, HEADER_H = 36;
  const CONTENT_X = 8, CONTENT_Y = 42, CONTENT_W = 284, CONTENT_H = 274;
  const PANEL_X = 298, PANEL_Y = 42, PANEL_W = 176, PANEL_H = 274;
  const PET_X = 300, PET_Y = 82, PET_W = 172, PET_H = 150;
  const MID_X = CONTENT_X + CONTENT_W / 2;
  const ACTION_X = PANEL_X + 6, ACTION_Y = PET_Y + PET_H + 3;
  const ACTION_W = PANEL_W - 12, ACTION_H = PANEL_Y + PANEL_H - ACTION_Y - 5;
  const MAX_AMOUNT_CENTS = 99999999, PHONE_DIGITS = 10;
  const ROWS_PER_PAGE = 5, REPORT_PAGES = 3, SETTINGS_ROWS = 9;
  const SETTINGS_STEP = 52, SETTINGS_PAD = 4;
  const AUDIO_MAX_LEVEL = 5, BRIGHTNESS_LEVELS = 5;
  const FIRST_WEEKLY_GOAL = 3, MAX_WEEKLY_GOAL = 999, GOAL_HISTORY_WEEKS = 104;
  const SATIETY_STEP_MS = 20000, SATIETY_PER_PAYMENT = 35, HUNGRY_BELOW = 25;
  const CONFIRM_TIMEOUT_MS = 8000, CHATTER_MS = 8000, SLEEP_AFTER_MS = 60000;
  // En la pagina publica el pago de demostracion llega a los ~5 s (en el equipo, a ~16 s).
  const CHECK_EVERY_MS = 20000, DEMO_CHECK_MS = EMBED ? 4000 : 8000;
  const FINAL_CHECK_SECONDS = 60, LINK_WATCH_SECONDS = 600;
  const DEMO_DELAY_MS = 1800, DEMO_PAYS_AFTER_MS = EMBED ? 3000 : 9000;
  const PET_MAX_LEVEL = 10, CLIP_FRAME_MS = 160, CLIP_FRAMES = 12;

  const C = {
    BG: "#0a0e22", PANEL: "#161d3f", PANEL_HI: "#222c5c", EDGE: "#364286",
    TEXT: "#f4f6ff", MUTED: "#929ed0", DARK: "#080a18", MINT: "#3df2b0",
    CORAL: "#ff6b7a", GOLD: "#ffc83d", SKY: "#4cc9f0", VIOLET: "#9d7bff",
    PINK: "#ff8fd0", ORANGE: "#ff9642", WHITE: "#ffffff", BLACK: "#000000",
  };
  const FAMILY = '"Helvetica Neue", Helvetica, Arial, "Liberation Sans", sans-serif';
  const F = {
    small: `${17}px ${FAMILY}`, bold: `bold 17px ${FAMILY}`,
    title: `bold 23px ${FAMILY}`, big: `bold 35px ${FAMILY}`,
    huge: `bold 47px ${FAMILY}`, tiny: `13px ${FAMILY}`,
  };

  // ------------------------------------------------------------ Dibujo base
  const canvas = document.getElementById("pantalla");
  const ctx = canvas.getContext("2d");
  const DPR = 2;
  canvas.width = SCREEN_W * DPR;
  canvas.height = SCREEN_H * DPR;
  ctx.scale(DPR, DPR);
  ctx.lineJoin = "round";

  function rrPath(x, y, w, h, r) {
    r = Math.max(0, Math.min(r, w / 2, h / 2));
    ctx.beginPath();
    ctx.moveTo(x + r, y);
    ctx.arcTo(x + w, y, x + w, y + h, r);
    ctx.arcTo(x + w, y + h, x, y + h, r);
    ctx.arcTo(x, y + h, x, y, r);
    ctx.arcTo(x, y, x + w, y, r);
    ctx.closePath();
  }
  function fillRect(x, y, w, h, color) { ctx.fillStyle = color; ctx.fillRect(x, y, w, h); }
  function fillRoundRect(x, y, w, h, r, color) { rrPath(x, y, w, h, r); ctx.fillStyle = color; ctx.fill(); }
  function drawRoundRect(x, y, w, h, r, color) {
    rrPath(x + 0.5, y + 0.5, w - 1, h - 1, r);
    ctx.strokeStyle = color; ctx.lineWidth = 1; ctx.stroke();
  }
  function fillCircle(x, y, r, color) {
    ctx.beginPath(); ctx.arc(x, y, r, 0, Math.PI * 2); ctx.fillStyle = color; ctx.fill();
  }
  function fillTriangle(x0, y0, x1, y1, x2, y2, color) {
    ctx.beginPath(); ctx.moveTo(x0, y0); ctx.lineTo(x1, y1); ctx.lineTo(x2, y2);
    ctx.closePath(); ctx.fillStyle = color; ctx.fill();
  }
  function hLine(x, y, w, color) { fillRect(x, y, w, 1, color); }

  // Alineacion como en TFT_eSPI: ML (izquierda), MC (centro), MR (derecha).
  function textWidth(value, font) { ctx.font = font; return ctx.measureText(value).width; }
  function text(value, x, y, font, color, datum = "ML") {
    ctx.font = font;
    ctx.fillStyle = color;
    ctx.textBaseline = "middle";
    ctx.textAlign = datum === "MC" ? "center" : datum === "MR" ? "right" : "left";
    ctx.fillText(value, x, y);
  }
  const tiny = (value, x, y, color, datum = "ML") => text(value, x, y, F.tiny, color, datum);
  function fitted(value, x, y, width, color) {
    let chosen = F.bold;
    for (const font of [F.huge, F.big, F.title, F.bold]) {
      if (textWidth(value, font) <= width) { chosen = font; break; }
    }
    text(value, x, y, chosen, color, "MC");
  }
  function card(x, y, w, h, fill, edge) { fillRoundRect(x, y, w, h, 10, fill); drawRoundRect(x, y, w, h, 10, edge); }
  function chip(x, y, w, label, fill, color) {
    fillRoundRect(x, y - 10, w, 20, 10, fill);
    tiny(label, x + w / 2, y + 1, color, "MC");
  }
  function bar(x, y, w, h, ratio, color) {
    fillRoundRect(x, y, w, h, h / 2, C.DARK);
    const filled = w * Math.min(1, Math.max(0, ratio));
    if (filled >= h) fillRoundRect(x, y, filled, h, h / 2, color);
    else if (filled > 0) fillCircle(x + h / 2, y + h / 2, h / 2, color);
  }

  // -------------------------------------------------------------- Zonas tactiles
  let zones = [];
  function addZone(x, y, w, h, key) { zones.push({ x, y, w, h, key, scroll: false }); }
  function addScrollZone(x, y, w, h) { zones.push({ x, y, w, h, key: "", scroll: true }); }
  function uiTouchKey(x, y) {
    for (let i = zones.length - 1; i >= 0; i--) {
      const z = zones[i];
      if (x >= z.x && x < z.x + z.w && y >= z.y && y < z.y + z.h) {
        if (z.scroll) {
          const at = y - CONTENT_Y + settingsScroll;
          const row = Math.floor(at / SETTINGS_STEP);
          if (row >= SETTINGS_ROWS || at % SETTINGS_STEP >= SETTINGS_STEP - 4) return null;
          return String(row + 1);
        }
        return z.key;
      }
    }
    return null;
  }

  // -------------------------------------------------------------- Estado
  const STORE = "pagogotchi_sim_v1";
  const defaultSettings = () => ({ demo: EMBED, validMinutes: 10, volume: 1, brightness: 5 });
  let saved = {};
  if (!EMBED) { try { saved = JSON.parse(localStorage.getItem(STORE) || "{}"); } catch (e) { saved = {}; } }
  const db = {
    settings: Object.assign(defaultSettings(), saved.settings || {}),
    real: saved.real || [],
    demo: saved.demo || [],
  };
  function persist() { if (EMBED) return; try { localStorage.setItem(STORE, JSON.stringify(db)); } catch (e) { /* sin espacio */ } }
  const records = () => (db.settings.demo ? db.demo : db.real);

  const S = {
    screen: "HOME", kind: "QR", amount: 0, phone: "", page: 0, recordId: 0,
    confirm: "NONE", secondsLeft: 0, lastCents: 0, lastSaved: false,
    lastConfirmed: false, lastStatus: "PAID",
    syncBusy: false, syncOk: false, syncSettled: 0, syncAdded: 0,
    syncTodayCount: 0, syncTodayCents: 0, syncError: "",
    satiety: 60, summary: null, qr: null,
  };
  const sim = { gatewayDown: false, usb: false, battery: 85, serverPaid: new Set() };

  // ------------------------------------------------------- Registros (microSD)
  const nowEpoch = () => Math.floor(Date.now() / 1000);
  const localDay = (epoch) => {
    const d = new Date(epoch * 1000);
    return Math.floor((Date.UTC(d.getFullYear(), d.getMonth(), d.getDate())) / 86400000);
  };
  const localWeek = (epoch) => Math.floor((localDay(epoch) + 3) / 7);
  const recordCount = () => records().length;
  const recordNewest = (i) => records()[records().length - 1 - i];
  const recordById = (id) => records().find((r) => r.id === id) || null;
  const recordNextId = () => records().reduce((m, r) => Math.max(m, r.id), 0) + 1;
  function recordAdd(r) { r.id = recordNextId(); if (!r.epoch) r.epoch = nowEpoch(); records().push(r); persist(); return true; }
  function recordSetStatus(id, status) {
    const r = recordById(id); if (!r) return false;
    r.status = status;
    if (status === "PAID") r.epoch = nowEpoch();
    persist(); return true;
  }
  const payStatusName = (s) => ({ PAID: "PAGADO", PENDING: "PENDIENTE", EXPIRED: "VENCIDO" }[s] || "CANCELADO");
  const payTypeName = (t) => ({ PHONE: "TEL", LINK: "ENLACE" }[t] || "QR");

  function nextWeeklyGoal(goal, done) {
    if (!done) return goal;
    const step = Math.max(1, Math.floor(goal / 5));
    if (done >= goal) {
      let next = Math.max(done + 1, goal + step);
      next = Math.min(next, goal * 2);
      return Math.min(next, MAX_WEEKLY_GOAL);
    }
    if (done < Math.floor(goal / 2)) return Math.max(goal - step, FIRST_WEEKLY_GOAL);
    return goal;
  }

  function recordSummary() {
    const s = {
      paidCount: 0, paidCents: 0, todayCount: 0, todayCents: 0, pendingCount: 0,
      pendingCents: 0, dayCents: [0, 0, 0, 0, 0, 0, 0], qrPaid: 0, phonePaid: 0,
      linkPaid: 0, weekCount: 0, weekGoal: FIRST_WEEKLY_GOAL, goalRaised: false,
    };
    const today = localDay(nowEpoch()), week = localWeek(nowEpoch());
    const perWeek = new Array(GOAL_HISTORY_WEEKS + 1).fill(0);
    for (const r of records()) {
      if (r.status === "PENDING") { s.pendingCount++; s.pendingCents += r.cents; }
      if (r.status !== "PAID") continue;
      s.paidCount++; s.paidCents += r.cents;
      if (r.type === "PHONE") s.phonePaid++; else if (r.type === "LINK") s.linkPaid++; else s.qrPaid++;
      const age = today - localDay(r.epoch);
      if (age === 0) { s.todayCount++; s.todayCents += r.cents; }
      if (age >= 0 && age < 7) s.dayCents[age] += r.cents;
      const ago = week - localWeek(r.epoch);
      if (ago === 0) s.weekCount++;
      else if (ago > 0 && ago <= GOAL_HISTORY_WEEKS) perWeek[ago]++;
    }
    let goal = FIRST_WEEKLY_GOAL, previous = goal;
    for (let ago = GOAL_HISTORY_WEEKS; ago >= 1; ago--) { previous = goal; goal = nextWeeklyGoal(goal, perWeek[ago]); }
    s.weekGoal = goal; s.goalRaised = goal > previous;
    return s;
  }

  // ----------------------------------------------------------- Reglas de Gotchi
  const levelStartCharges = (level) => (level * (level - 1)) / 2;
  function petLevel(paid) {
    let level = 1;
    while (level < PET_MAX_LEVEL && paid >= levelStartCharges(level + 1)) level++;
    return level;
  }
  function levelProgress(paid) {
    const level = petLevel(paid), from = levelStartCharges(level);
    if (level >= PET_MAX_LEVEL) return ((paid - from) % 10) / 10;
    return (paid - from) / (levelStartCharges(level + 1) - from);
  }
  const goalMet = (sum) => sum.weekCount >= sum.weekGoal;
  const goalText = (sum) => {
    if (goalMet(sum)) return "Meta semanal cumplida!";
    const left = sum.weekGoal - sum.weekCount;
    return left === 1 ? "Falta 1 cobro" : "Faltan " + left + " cobros";
  };
  const goalRatio = () => (S.summary.weekGoal ? S.summary.weekCount / S.summary.weekGoal : 0);
  const isHungry = () => S.satiety < HUNGRY_BELOW;

  // ---------------------------------------------------------------- Formatos
  function uiMoney(cents) {
    const digits = String(Math.floor(cents / 100));
    let out = "$";
    for (let i = 0; i < digits.length; i++) {
      if (i && (digits.length - i) % 3 === 0) out += ",";
      out += digits[i];
    }
    return out + "." + String(cents % 100).padStart(2, "0");
  }
  function phoneText(digits, placeholders) {
    const shortArea = digits.length >= 2 && ["55", "56", "33", "81"].includes(digits.slice(0, 2));
    const firstSpace = shortArea ? 2 : 3;
    let out = "";
    for (let i = 0; i < PHONE_DIGITS; i++) {
      if (i === firstSpace || i === 6) out += " ";
      if (i < digits.length) out += digits[i]; else if (placeholders) out += "-";
    }
    return out;
  }
  function dateText(epoch) {
    if (!epoch) return "sin hora";
    const d = new Date(epoch * 1000), p = (n) => String(n).padStart(2, "0");
    return `${p(d.getDate())}/${p(d.getMonth() + 1)} ${p(d.getHours())}:${p(d.getMinutes())}`;
  }
  const statusColor = (s) => ({ PAID: C.MINT, PENDING: C.GOLD, EXPIRED: C.ORANGE }[s] || C.CORAL);
  const statusLabel = (s) => ({ PAID: "Pagado", PENDING: "Pendiente", EXPIRED: "Vencido" }[s] || "Cancelado");
  const typeLabel = (t) => ({ PHONE: "Por telefono", LINK: "Enlace de pago" }[t] || "Codigo QR");
  const clockText = (s) => Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
  const compactMoney = (cents) => {
    const pesos = Math.floor(cents / 100);
    return pesos >= 10000 ? Math.floor(pesos / 1000) + "k" : String(pesos);
  };

  // ------------------------------------------------------------------ Sonido
  const audio = (() => {
    let ac = null, master = null, quack = null, loading = false;
    function ensure() {
      if (ac) return true;
      const AC = window.AudioContext || window.webkitAudioContext;
      if (!AC) return false;
      ac = new AC(); master = ac.createGain(); master.connect(ac.destination);
      if (window.CUACK_PCM && !loading) {
        // El mismo cuac del equipo (SAMPLE_QUACK de quack_samples.h): PCM de 16 bits en base64.
        loading = true;
        const bin = atob(window.CUACK_PCM), n = bin.length >> 1;
        const b = ac.createBuffer(1, n, window.CUACK_RATE || 22050), ch = b.getChannelData(0);
        for (let i = 0; i < n; i++) {
          const v = bin.charCodeAt(2 * i) | (bin.charCodeAt(2 * i + 1) << 8);
          ch[i] = (v > 32767 ? v - 65536 : v) / 32768;
        }
        quack = b;
      }
      return true;
    }
    const gain = () => [0, 0.05, 0.1, 0.18, 0.3, 0.5][db.settings.volume] || 0;
    function tone(freq, start, dur, type = "sine", vol = 1) {
      const o = ac.createOscillator(), g = ac.createGain();
      o.type = type; o.frequency.value = freq;
      const t0 = ac.currentTime + start;
      g.gain.setValueAtTime(0.0001, t0);
      g.gain.exponentialRampToValueAtTime(gain() * vol, t0 + 0.01);
      g.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);
      o.connect(g); g.connect(master); o.start(t0); o.stop(t0 + dur + 0.02);
    }
    function bell(freq, start, dur = 0.35) { tone(freq, start, dur, "sine", 1); tone(freq * 2.01, start, dur * 0.6, "sine", 0.35); }
    function cuac(start, rate = 1, vol = 1) {
      if (!quack) { tone(420 * rate, start, 0.12, "sawtooth", 0.5); return; }
      const s = ac.createBufferSource(), g = ac.createGain();
      s.buffer = quack; s.playbackRate.value = rate;
      g.gain.value = Math.min(1, gain() * 3 * vol);
      s.connect(g); g.connect(master); s.start(ac.currentTime + start);
    }
    const N = { C5: 523, D5: 587, E5: 659, G5: 784, A5: 880, C6: 1047, E6: 1319, G4: 392, E4: 330, C4: 262 };
    const SFX = {
      HELLO: () => { cuac(0, 1.0); cuac(0.5, 1.25); bell(N.G5, 1.0); bell(N.C6, 1.15); },
      KEY: () => tone(1500, 0, 0.03, "square", 0.25),
      WAKE: () => cuac(0, 1.3, 0.8),
      SLEEP: () => { tone(500, 0, 0.18, "sine"); tone(380, 0.15, 0.25, "sine"); },
      HUNGRY: () => { cuac(0, 0.8); cuac(0.35, 0.7); },
      LOVE: () => { cuac(0, 1.4, 0.8); bell(N.E6, 0.25, 0.25); },
      ASK: () => { bell(N.E5, 0, 0.2); bell(N.A5, 0.15, 0.25); },
      SAVED: () => { bell(N.G5, 0, 0.25); bell(N.C6, 0.12, 0.3); },
      QR_READY: () => { bell(N.C5, 0, 0.25); bell(N.E5, 0.12, 0.25); bell(N.G5, 0.24, 0.4); },
      SENT: () => { bell(N.E5, 0, 0.2); bell(N.G5, 0.12, 0.3); },
      NOT_YET: () => { tone(330, 0, 0.15, "triangle"); tone(294, 0.14, 0.2, "triangle"); },
      PAID: () => { cuac(0, 1.1); [N.C6, N.E6, N.G5, N.C6].forEach((f, i) => bell(f, 0.3 + i * 0.12, 0.4)); },
      LEVEL: () => { cuac(0, 1.2); [N.C5, N.E5, N.G5, N.C6, N.E6].forEach((f, i) => bell(f, 0.3 + i * 0.13, 0.5)); },
      GOAL: () => { [N.G5, N.C6, N.E6, N.G5, N.E6].forEach((f, i) => bell(f, i * 0.14, 0.45)); },
      PENDING: () => { tone(392, 0, 0.18, "triangle"); tone(392, 0.2, 0.18, "triangle"); },
      CANCELED: () => { tone(440, 0, 0.2, "triangle"); tone(330, 0.18, 0.3, "triangle"); },
      EXPIRED: () => { tone(392, 0, 0.2, "triangle"); tone(311, 0.2, 0.2, "triangle"); tone(247, 0.4, 0.35, "triangle"); },
      ERROR: () => { tone(220, 0, 0.15, "sawtooth", 0.6); tone(165, 0.18, 0.3, "sawtooth", 0.6); },
    };
    return {
      resume() { if (ensure() && ac.state === "suspended") ac.resume(); },
      play(name) {
        if (!db.settings.volume || !ensure()) return;
        if (ac.state === "suspended") ac.resume();
        try { SFX[name](); } catch (e) { /* sin audio */ }
        log("♪ " + name.toLowerCase());
      },
    };
  })();
  const audioPlay = (name) => audio.play(name);

  // -------------------------------------------------------------- Mascota
  const CLIP_FILES = {
    IDLE: "01_reposo", SLEEP: "02_sueno", HELLO: "03_hola", LOVE: "04_caricia",
    HUNGRY: "05_hambre", PAY: "06_cobro", UNPAID: "07_sin_pago", ERROR: "08_error",
    LEVEL_UP: "09_evolucion", SEARCH: "10_buscando", READ: "11_leyendo",
    AMOUNT: "12_monto", SIGN: "13_codigo_qr", CHART: "14_reportes",
    TOOLS: "15_ajustes", PHONE: "16_telefono",
  };
  const sheets = {};
  for (const [clip, file] of Object.entries(CLIP_FILES)) {
    const img = new Image(); img.src = BASE + "mascota/" + file + ".png"; sheets[clip] = img;
  }
  const PRIORITY = { PAY: 2, LEVEL_UP: 3 };
  const pet = { activity: "IDLE", sleeping: false, once: null, levelPending: 0, banner: 0, bannerSound: false };

  function activityFor(screen) {
    switch (screen) {
      case "QR_AMOUNT": case "PHONE_AMOUNT": return "AMOUNT";
      case "QR_WAIT": case "SYNC": return "SEARCH";
      case "QR_SHOW": return "SIGN";
      case "PHONE_NUMBER": case "PHONE_CONFIRM": case "PHONE_WAIT": return "PHONE";
      case "HISTORY": case "RECORD": return "READ";
      case "REPORTS": return "CHART";
      case "SETTINGS": case "INFO": return "TOOLS";
      default: return "IDLE";
    }
  }
  function baseClip() {
    if (pet.sleeping) return "SLEEP";
    if (pet.activity === "IDLE") return isHungry() ? "HUNGRY" : "IDLE";
    return pet.activity;
  }
  // Reproduce un clip una vez; solo otro cobro interrumpe un cobro y nada
  // interrumpe una subida de nivel.
  function playClip(clip, banner = 0) {
    const now = performance.now();
    if (pet.once && now - pet.once.start < CLIP_FRAME_MS * CLIP_FRAMES &&
        (PRIORITY[clip] || 1) < (PRIORITY[pet.once.clip] || 1)) return;
    pet.once = { clip, start: now, banner };
  }
  function petReact(reaction) {
    if (reaction === "FEED") playClip("PAY");
    else if (reaction === "LOVE") playClip("LOVE");
    else if (reaction === "ERROR") playClip("ERROR");
    else if (reaction === "UNPAID") playClip("UNPAID");
  }
  function petSleeping() { return pet.sleeping; }
  function petSetSleeping(v) { if (pet.sleeping !== v) { pet.sleeping = v; audioPlay(v ? "SLEEP" : "WAKE"); } }

  function drawPet(now, x, y) {
    let clip = baseClip(), start = 0, banner = 0;
    if (pet.once) {
      const age = now - pet.once.start;
      if (age < CLIP_FRAME_MS * CLIP_FRAMES) { clip = pet.once.clip; start = pet.once.start; banner = pet.once.banner; }
      else {
        const was = pet.once.clip;
        pet.once = null;
        if (was === "PAY" && pet.levelPending) {
          const level = pet.levelPending; pet.levelPending = 0;
          pet.once = { clip: "LEVEL_UP", start: now, banner: level };
          pet.bannerSound = true;
          return drawPet(now, x, y);
        }
      }
    }
    const img = sheets[clip];
    const frame = Math.floor((now - start) / CLIP_FRAME_MS) % CLIP_FRAMES;
    if (img && img.complete && img.naturalWidth) {
      ctx.drawImage(img, frame * PET_W, 0, PET_W, PET_H, x, y, PET_W, PET_H);
    }
    if (clip === "LEVEL_UP" && banner) {
      if (frame >= 8 && pet.bannerSound) { pet.bannerSound = false; audioPlay("LEVEL"); say("Subi al nivel " + banner + "!", 4000); }
      if (frame >= 9 && banner !== 2) {
        fillRoundRect(x + 36, y + 126, 100, 23, 8, "rgba(14,18,48,0.95)");
        text("¡NIVEL " + banner + "!", x + 86, y + 138, `bold 14px ${FAMILY}`, C.GOLD, "MC");
      }
    }
  }

  // ----------------------------------------------------------- Gateway simulado
  const net = { lastReply: performance.now(), notice: null };
  const linkText = () => (sim.gatewayDown ? "Sin respuesta" : "Conectado");
  let qrMatrix = null;
  const qrSize = () => (qrMatrix ? qrMatrix.length : 0);
  const rnd = (n) => Math.floor(Math.random() * n);

  let task = null, demoRecord = 0, demoCreatedAt = 0;
  function startTask(t) { if (task) return false; task = Object.assign({ startedAt: performance.now() }, t); return true; }
  const chargesBusy = () => !!task;
  function chargesCancel() { task = null; }
  function qrProgress() {
    if (db.settings.demo || !task) return "";
    const a = performance.now() - task.startedAt;
    if (task.op === "create") {
      const parts = Math.min(3, 1 + Math.floor(a / 800));
      return a < 600 ? "Enviando por LoRa..." : "Recibiendo QR " + parts + "/3";
    }
    return a < 500 ? "Enviando por LoRa..." : "Esperando al servidor...";
  }
  function chargeCreate(type, cents, phone) {
    if (task) return "Equipo ocupado";
    const delay = sim.gatewayDown ? 5000 : db.settings.demo ? DEMO_DELAY_MS : 3200;
    startTask({ op: "create", type, cents, phone, delay });
    return null;
  }
  function chargeCheck(id) {
    if (task) return "Equipo ocupado";
    startTask({ op: "check", id, delay: sim.gatewayDown ? 5000 : db.settings.demo ? 900 : 1500 });
    return null;
  }
  function chargeSync() {
    if (task) return "Equipo ocupado";
    startTask({ op: "sync", delay: sim.gatewayDown ? 5000 : db.settings.demo ? DEMO_DELAY_MS : 2600 });
    return null;
  }
  function chargesPoll() {
    if (!task || performance.now() - task.startedAt < task.delay) return null;
    const t = task; task = null;
    if (sim.gatewayDown) return { type: "FAILED", error: "Sin respuesta del gateway", op: t.op };
    net.lastReply = performance.now();
    const demo = db.settings.demo, now = nowEpoch();
    if (t.op === "create") {
      const id = recordNextId();
      const peyId = (demo ? "DEMO-" : "SIM-") + id + "-" + rnd(100000);
      const rec = {
        id: 0, epoch: now, cents: t.cents, type: t.type, status: "PENDING", saved: true,
        contact: t.type === "PHONE" ? t.phone : "", peyId, txId: "",
        expires: t.type === "LINK" ? 0 : now + Math.max(t.type === "PHONE" ? 6 : 0, db.settings.validMinutes) * 60,
      };
      recordAdd(rec);
      // Ninguna direccion real: el QR solo dice que es una simulacion.
      const label = demo ? "PagoGotchi DEMO - NO ES UN COBRO REAL - " + peyId
        : t.type === "LINK" ? "PagoGotchi SIMULADO - ENLACE DE PAGO DE PRUEBA - NO ES REAL - " + peyId
        : "PagoGotchi SIMULADO - NO ES UN COBRO REAL - " + peyId + " - $" + (t.cents / 100).toFixed(2);
      try { qrMatrix = t.type === "PHONE" ? null : window.qrEncode(label, "M"); } catch (e) { qrMatrix = null; }
      if (demo) { demoRecord = rec.id; demoCreatedAt = performance.now(); }
      else if (EMBED) {
        // La pagina publica no tiene panel lateral con "El cliente paga": como el servidor
        // simulado de servidor_pagogotchi, este "paga solo" unos segundos despues y avisa al equipo.
        const rid = rec.id;
        setTimeout(() => {
          const r = recordById(rid);
          if (powered && r && r.status === "PENDING") { sim.serverPaid.add(rid); net.notice = rid; }
        }, 5000);
      }
      return { type: "CREATED", recordId: rec.id, saved: true };
    }
    if (t.op === "check") {
      const rec = recordById(t.id);
      if (!rec) return { type: "NOT_PAID", recordId: t.id };
      let paid;
      if (demo) paid = !(rec.id === demoRecord && performance.now() - demoCreatedAt < DEMO_PAYS_AFTER_MS);
      else paid = sim.serverPaid.has(rec.id);
      if (!paid) return { type: "NOT_PAID", recordId: rec.id, processing: false };
      return settlePaid(rec);
    }
    // Conciliar
    let settled = 0;
    if (!demo) {
      for (const r of records()) {
        if (r.status !== "PAID" && sim.serverPaid.has(r.id) && r.cents) { settlePaid(r); settled++; }
      }
    }
    const sum = recordSummary();
    return { type: "SYNCED", settled, added: 0, todayCount: demo ? 0 : sum.todayCount, todayCents: demo ? 0 : sum.todayCents };
  }
  function settlePaid(rec) {
    if (!rec.cents) rec.cents = db.settings.demo ? 5000 : 1000 + rnd(9000);
    rec.status = "PAID"; rec.epoch = nowEpoch();
    rec.txId = (db.settings.demo ? "DEMOTX-" : "SIMTX-") + rec.id + "-" + rnd(100000);
    sim.serverPaid.delete(rec.id);
    persist();
    return { type: "PAID", recordId: rec.id, cents: rec.cents, saved: true };
  }

  // -------------------------------------------------------- Pantalla / burbuja
  let bubbleText = "", bubbleUntil = 0, lastChatter = 0, chatterIndex = 0;
  let screenSince = performance.now(), lastKeyAt = performance.now(), confirmSince = 0;
  let settingsScroll = 0, shownGoalWeek = -1;
  const watch = { startedAt: 0, seconds: 0, nextCheck: 0, finalCheck: false };
  const watching = () => S.screen === "QR_SHOW" || S.screen === "PHONE_WAIT";

  function clockLine() {
    return !watch.seconds ? "Esperando el pago" : "Esperando pago " + clockText(S.secondsLeft);
  }
  function defaultLine() {
    switch (S.screen) {
      case "QR_AMOUNT": return "Cuanto vamos a cobrar?";
      case "QR_WAIT": return "Un momento...";
      case "QR_SHOW": return clockLine();
      case "SUCCESS":
        if (S.lastStatus === "PAID") return "Nam nam! Rico cobro";
        if (S.lastStatus === "EXPIRED") return "Se acabo el tiempo";
        return S.lastStatus === "PENDING" ? "Lo apunto como pendiente" : "Sera la proxima";
      case "PHONE_NUMBER": return "Dime el numero";
      case "PHONE_AMOUNT": return "Y cuanto es?";
      case "PHONE_CONFIRM": return "Esta todo bien?";
      case "PHONE_WAIT": return "Esperando su respuesta";
      case "HISTORY": case "RECORD": return "Aqui lo tengo anotado";
      case "REPORTS": return "Mira como vamos!";
      case "SETTINGS": case "INFO": return "Ajustemos tuercas";
      case "SYNC": return "Cuadrando cuentas";
      default: return isHungry() ? "Tengo hambre, cobramos?" : "Hola! Que cobramos?";
    }
  }
  function say(line, duration = 3000) {
    bubbleText = line; bubbleUntil = performance.now() + duration; lastChatter = performance.now();
  }
  function setBubble(line) { bubbleText = line; }

  function refreshSummary(paid = false) {
    const previous = petLevel(S.summary ? S.summary.paidCount : 0);
    S.summary = recordSummary();
    const level = petLevel(S.summary.paidCount);
    if (paid && level > previous) pet.levelPending = level;
    return level;
  }

  function go(screen) {
    if (screen === "SETTINGS" && S.screen !== "SETTINGS") settingsScroll = 0;
    S.screen = screen; S.confirm = "NONE";
    pet.activity = activityFor(screen);
    setBubble(defaultLine()); bubbleUntil = 0; lastChatter = performance.now();
    screenSince = performance.now();
    log("Pantalla: " + screen);
  }
  function fail(message) { audioPlay("ERROR"); petReact("ERROR"); say(message, 3500); }

  function feed(beforeGoalMet) {
    S.satiety = Math.min(100, S.satiety + SATIETY_PER_PAYMENT);
    petReact("FEED");
    let sound = "PAID";
    if (goalMet(S.summary) && !beforeGoalMet) { sound = "GOAL"; say("Meta semanal cumplida!", 6000); }
    audioPlay(sound);
  }

  // ----------------------------------------------------------------- Cobros
  function startAmount(kind) { S.kind = kind; S.amount = 0; go("QR_AMOUNT"); }
  function createCharge() {
    const error = chargeCreate(S.kind, S.amount, S.phone);
    if (error) { fail(error); return; }
    log("Solicitud de cobro " + S.kind + " " + uiMoney(S.amount) + (db.settings.demo ? " (demo)" : " por LoRa"));
    go("QR_WAIT");
  }
  const backFromWait = () => go(S.kind === "PHONE" ? "PHONE_CONFIRM" : "QR_AMOUNT");

  function showResult(status, cents, savedOk, confirmed, beforeGoalMet) {
    chargesCancel();
    S.lastStatus = status; S.lastCents = cents; S.lastSaved = savedOk; S.lastConfirmed = confirmed;
    refreshSummary(status === "PAID");
    go("SUCCESS");
    if (status === "PAID") feed(beforeGoalMet);
    else if (status === "EXPIRED") { petReact("UNPAID"); audioPlay("EXPIRED"); }
    else if (status === "CANCELED") { petReact("UNPAID"); audioPlay("CANCELED"); }
    else audioPlay("PENDING");
    log("Cobro " + statusLabel(status).toLowerCase() + " " + uiMoney(cents));
  }
  function finishCharge(status) {
    const before = goalMet(S.summary);
    let ok = true;
    if (status === "PENDING") { const r = recordById(S.recordId); ok = !!(r && r.saved); }
    else ok = recordSetStatus(S.recordId, status);
    showResult(status, S.amount, ok, false, before);
  }
  const checkEvery = () => (db.settings.demo ? DEMO_CHECK_MS : CHECK_EVERY_MS);
  function startWatching() {
    const r = recordById(S.recordId);
    Object.assign(watch, { startedAt: performance.now(), seconds: 0, finalCheck: false });
    if (r && r.type !== "LINK") {
      let minutes = db.settings.validMinutes;
      if (r.type === "PHONE") minutes = Math.max(minutes, 6);
      watch.seconds = minutes * 60;
    }
    watch.nextCheck = performance.now() + checkEvery();
    S.secondsLeft = watch.seconds;
  }
  function settleFromRecord(status) {
    const r = recordById(S.recordId);
    if (!r || r.status !== "PENDING") return;
    const before = goalMet(S.summary);
    chargesCancel();
    const ok = recordSetStatus(S.recordId, status);
    refreshSummary(status === "PAID");
    if (status === "PAID") { say("Anotado como pagado"); feed(before); }
    else { petReact("UNPAID"); audioPlay("CANCELED"); say("Cobro cancelado"); }
    if (!ok) fail("No pude guardar");
  }
  function startSync() {
    S.syncBusy = true; S.syncOk = false;
    const error = chargeSync();
    if (error) { S.syncBusy = false; S.syncError = error; audioPlay("ERROR"); }
    go("SYNC");
  }

  // ----------------------------------------------------------------- Teclas
  function editAmount(key) {
    if (key >= "0" && key <= "9") {
      const next = S.amount * 10 + Number(key);
      if (next <= MAX_AMOUNT_CENTS) S.amount = next;
    } else if (key === "*" && S.amount > 0) S.amount = Math.floor(S.amount / 10);
    else return false;
    if (S.confirm === "FREE_AMOUNT") { S.confirm = "NONE"; setBubble(defaultLine()); }
    return true;
  }
  function editPhone(key) {
    if (key >= "0" && key <= "9") { if (S.phone.length < PHONE_DIGITS) S.phone += key; }
    else if (key === "*" && S.phone.length) S.phone = S.phone.slice(0, -1);
    else return false;
    return true;
  }
  function ask(confirm, line) {
    S.confirm = confirm; confirmSince = performance.now();
    audioPlay("ASK"); say(line, CONFIRM_TIMEOUT_MS);
  }
  function closeQuestion() { S.confirm = "NONE"; setBubble(defaultLine()); bubbleUntil = 0; }

  function keyHome(key) {
    switch (key) {
      case "1": startAmount("QR"); break;
      case "2": S.kind = "PHONE"; S.phone = ""; go("PHONE_NUMBER"); break;
      case "3": startAmount("LINK"); break;
      case "4": S.page = 0; go("HISTORY"); break;
      case "5": S.page = 0; go("REPORTS"); break;
      case "6": startSync(); break;
      case "7": go("SETTINGS"); break;
      case "0":
        audioPlay("LOVE"); petReact("LOVE");
        say(isHungry() ? "Gracias... y un cobrito?" : "Jiji! Te quiero");
        break;
      default: say("Toca una opcion");
    }
  }
  function keyAmount(key) {
    if (editAmount(key)) return;
    if (key === "*") return; // con tactil, Borrar sin nada no sale de la pantalla
    if (key !== "#") return;
    if (S.amount === 0) {
      if (S.kind === "LINK") { fail("Pon un monto primero"); return; }
      if (S.confirm !== "FREE_AMOUNT") {
        S.confirm = "FREE_AMOUNT"; confirmSince = performance.now();
        audioPlay("ASK"); say("Monto libre? Toca OK otra vez", CONFIRM_TIMEOUT_MS);
        return;
      }
    }
    createCharge();
  }
  function keyQrShow(key) {
    if (S.confirm === "PAID") {
      if (key === "#") finishCharge("PAID");
      if (key === "*") closeQuestion();
    } else if (S.confirm === "CANCEL") {
      if (key === "*") finishCharge("CANCELED");
      if (key === "#") closeQuestion();
    } else if (key === "#") {
      if (S.amount === 0) { say(pub("Pey dira el monto pagado", "El banco dira el monto")); return; }
      ask("PAID", "Revisa tu banco antes");
    } else if (key === "*") ask("CANCEL", "Seguro?");
    else if (key === "0") finishCharge("PENDING");
  }
  function keyPhoneWait(key) {
    if (S.confirm === "CANCEL") {
      if (key === "0") finishCharge("CANCELED");
      if (key === "*") closeQuestion();
    } else if (key === "#") { watch.nextCheck = performance.now(); say("Preguntando..."); }
    else if (key === "*") finishCharge("PENDING");
    else if (key === "0") ask("CANCEL", "Seguro?");
  }
  function keySettings(key) {
    if (key !== "5") S.confirm = "NONE";
    const st = db.settings;
    switch (key) {
      case "1":
        chargesCancel(); st.demo = !st.demo; persist(); refreshSummary();
        say(st.demo ? "Modo demo: jugamos" : "Cobros reales activos");
        break;
      case "2": say("Llamando al servidor"); net.lastReply = performance.now(); break;
      case "3": audioPlay("SAVED"); refreshSummary(); say("microSD lista!"); break;
      case "4": go("INFO"); break;
      case "5":
        if (S.confirm !== "CLEAR_DEMO") {
          S.confirm = "CLEAR_DEMO"; confirmSince = performance.now(); audioPlay("ASK"); say("Toca otra vez para borrar");
        } else {
          S.confirm = "NONE"; db.demo = []; persist(); refreshSummary();
          audioPlay("SAVED"); say("Demo borrada");
        }
        break;
      case "6": st.validMinutes = st.validMinutes === 10 ? 30 : st.validMinutes === 30 ? 60 : 10; persist(); break;
      case "7": st.volume = (st.volume + 1) % (AUDIO_MAX_LEVEL + 1); persist(); audioPlay("SAVED"); break;
      case "8": st.brightness = (st.brightness % BRIGHTNESS_LEVELS) + 1; persist(); applyBrightness(); break;
      case "9": say("Tactil calibrado!", 3500); break;
      case "*": go("HOME"); break;
    }
  }

  function handleKey(key) {
    switch (S.screen) {
      case "HOME": keyHome(key); break;
      case "QR_AMOUNT": keyAmount(key); break;
      case "QR_WAIT":
        if (key === "*") {
          chargesCancel(); backFromWait();
          if (S.kind === "PHONE" && !db.settings.demo) say("Quiza ya se envio", 4000);
        }
        break;
      case "QR_SHOW": keyQrShow(key); break;
      case "PHONE_WAIT": keyPhoneWait(key); break;
      case "SUCCESS":
        if (key === "#") startAmount("QR");
        if (key === "*") go("HOME");
        break;
      case "PHONE_NUMBER":
        if (editPhone(key)) break;
        if (key === "#") {
          if (S.phone.length !== PHONE_DIGITS) { fail("Faltan digitos"); break; }
          S.amount = 0; go("PHONE_AMOUNT");
        }
        break;
      case "PHONE_AMOUNT":
        if (editAmount(key)) break;
        if (key === "#") { if (S.amount === 0) fail("Pon un monto primero"); else go("PHONE_CONFIRM"); }
        break;
      case "PHONE_CONFIRM":
        if (key === "#") createCharge();
        if (key === "*") go("PHONE_AMOUNT");
        break;
      case "HISTORY": {
        if (key >= "1" && key < String(1 + ROWS_PER_PAGE)) {
          const index = S.page * ROWS_PER_PAGE + (Number(key) - 1);
          if (index < recordCount()) { S.recordId = recordNewest(index).id; go("RECORD"); }
        } else if (key === "#") {
          const pages = Math.max(1, Math.ceil(recordCount() / ROWS_PER_PAGE));
          S.page = (S.page + 1) % pages; go("HISTORY");
        } else if (key === "*") go("HOME");
        break;
      }
      case "RECORD": {
        const r = recordById(S.recordId);
        if (key === "#" && r && r.status !== "PAID" && r.peyId) {
          const error = chargeCheck(S.recordId);
          if (error) fail(error); else say(pub("Preguntando a Pey...", "Preguntando al servidor..."), 30000);
        }
        if (key === "1" && r) { if (r.cents === 0) say(pub("Consulta Pey: monto libre", "Monto libre: lo dice el banco")); else settleFromRecord("PAID"); }
        if (key === "0") settleFromRecord("CANCELED");
        if (key === "*") { chargesCancel(); go("HISTORY"); }
        break;
      }
      case "REPORTS":
        if (key === "#") { S.page = (S.page + 1) % REPORT_PAGES; go("REPORTS"); }
        if (key === "*") go("HOME");
        break;
      case "SETTINGS": keySettings(key); break;
      case "INFO": if (key === "*") go("SETTINGS"); break;
      case "SYNC":
        if (key === "#" && !S.syncBusy) startSync();
        if (key === "*") { chargesCancel(); S.syncBusy = false; go("HOME"); }
        break;
    }
  }
  function onKey(key) {
    lastKeyAt = performance.now();
    if (petSleeping()) { pet.sleeping = false; audioPlay("WAKE"); petReact("WAKE"); say("Ya desperte!"); }
    else audioPlay("KEY");
    handleKey(key);
  }
  // "Inicio" de las pantallas de captura: en el equipo equivale a mantener * (onKey con longPress)
  // y regresa al inicio, salvo con un cobro en curso. No suena ni despierta a Gotchi.
  function holdHome() {
    lastKeyAt = performance.now();
    if (S.screen === "HOME" || watching() || S.screen === "QR_WAIT") return;
    chargesCancel(); S.syncBusy = false; go("HOME");
  }
  function maxSettingsScroll() { return Math.max(0, SETTINGS_ROWS * SETTINGS_STEP + SETTINGS_PAD - CONTENT_H); }
  function touchAction(x, y) {
    const key = uiTouchKey(x, y);
    if (key === null) {
      lastKeyAt = performance.now();
      if (petSleeping()) { pet.sleeping = false; audioPlay("WAKE"); petReact("WAKE"); say("Ya desperte!"); }
      return;
    }
    if (key === "H") holdHome();
    else if (key === "N") {
      audioPlay("KEY");
      settingsScroll = settingsScroll < maxSettingsScroll() ? Math.min(maxSettingsScroll(), settingsScroll + 5 * SETTINGS_STEP) : 0;
    } else if (key === "G") {
      lastKeyAt = performance.now();
      if (watching() || S.screen === "QR_WAIT" || S.syncBusy) say("Termina o cancela primero");
      else { audioPlay("KEY"); chargesCancel(); go("SETTINGS"); }
    } else onKey(key);
  }

  // -------------------------------------------------- Resultados del gateway
  function onCreated(o) {
    S.recordId = o.recordId;
    S.kind = recordById(o.recordId).type;
    startWatching(); refreshSummary();
    go(S.kind === "PHONE" ? "PHONE_WAIT" : "QR_SHOW");
    audioPlay(S.kind === "PHONE" ? "SENT" : "QR_READY");
    petReact("WAKE");
  }
  function onFailed(o) {
    const message = o.error;
    if (S.screen === "QR_WAIT") { backFromWait(); fail(message); }
    else if (S.screen === "SYNC") { S.syncBusy = false; S.syncError = message; audioPlay("ERROR"); petReact("ERROR"); }
    else if (watching()) {
      if (watch.finalCheck) { finishCharge("PENDING"); say("No pude verificarlo", 6000); return; }
      watch.nextCheck = performance.now() + checkEvery();
      if (S.confirm === "NONE") say(message, 3000);
    } else if (S.screen === "RECORD") fail(message);
  }
  function onChecked(o) {
    const before = goalMet(S.summary);
    const current = o.recordId === S.recordId;
    if (o.type === "PAID") {
      refreshSummary(true);
      if (watching() && current) { showResult("PAID", o.cents, o.saved, true, before); return; }
      say(pub("Pey confirmo el pago!", "Se confirmo el pago!"), 5000); feed(before);
      return;
    }
    if (watching() && current) {
      if (watch.finalCheck && !o.processing) {
        const ok = recordSetStatus(S.recordId, "EXPIRED");
        showResult("EXPIRED", S.amount, ok, false, before);
      }
      return;
    }
    if (S.screen === "RECORD" && current) {
      const r = recordById(S.recordId);
      if (o.processing) { audioPlay("NOT_YET"); say(pub("Pey lo esta procesando", "Lo esta procesando")); }
      else if (r && r.status === "PENDING" && r.expires && nowEpoch() > r.expires) {
        recordSetStatus(S.recordId, "EXPIRED"); refreshSummary();
        petReact("UNPAID"); audioPlay("EXPIRED"); say("Vencio sin pago");
      } else { audioPlay("NOT_YET"); say("Aun no hay pago"); }
    }
  }
  function onSynced(o) {
    const before = goalMet(S.summary);
    S.syncBusy = false; S.syncOk = true;
    S.syncSettled = o.settled; S.syncAdded = o.added;
    S.syncTodayCount = o.todayCount; S.syncTodayCents = o.todayCents;
    refreshSummary(true);
    if (o.settled || o.added) { say("Encontre dinero!", 5000); feed(before); }
    else { audioPlay("SAVED"); say("Todo cuadra!", 4000); }
  }
  function updateCharges() {
    const o = chargesPoll();
    if (!o) return;
    lastKeyAt = performance.now();
    switch (o.type) {
      case "CREATED": if (S.screen === "QR_WAIT") onCreated(o); break;
      case "PAID": case "NOT_PAID": onChecked(o); break;
      case "SYNCED": if (S.screen === "SYNC") onSynced(o); else refreshSummary(true); break;
      case "FAILED": onFailed(o); break;
    }
  }
  // Aviso del servidor (solo cobros reales): llega sin que el equipo pregunte.
  function updateNotices() {
    if (S.screen === "QR_WAIT" || db.settings.demo || !net.notice) return;
    const id = net.notice; net.notice = null;
    const r = recordById(id);
    if (!r || r.status === "PAID") return;
    const o = settlePaid(r);
    log("AVISO: pago " + r.peyId + ", confirmado");
    lastKeyAt = performance.now();
    if (petSleeping()) pet.sleeping = false;
    onChecked(o);
  }
  function updateWatch(now) {
    if (!watching()) return;
    const elapsed = Math.floor((now - watch.startedAt) / 1000);
    const left = watch.seconds > elapsed ? watch.seconds - elapsed : 0;
    if (watch.seconds && left !== S.secondsLeft) {
      S.secondsLeft = left;
      if (S.screen === "QR_SHOW" && !bubbleUntil) setBubble(defaultLine());
    }
    if (S.confirm !== "NONE" || chargesBusy()) return;
    const expired = watch.seconds && left === 0;
    if (!watch.seconds && elapsed >= LINK_WATCH_SECONDS) { finishCharge("PENDING"); return; }
    if (watch.seconds && elapsed >= watch.seconds + FINAL_CHECK_SECONDS) { finishCharge("PENDING"); return; }
    const firstFinal = expired && !watch.finalCheck;
    if (!firstFinal && now - watch.nextCheck < 0) return;
    watch.finalCheck = !!expired;
    watch.nextCheck = now + checkEvery();
    if (chargeCheck(S.recordId) && expired) finishCharge("PENDING");
  }
  function updateBubble(now) {
    if (petSleeping()) return;
    if (bubbleUntil && now - bubbleUntil >= 0) { bubbleUntil = 0; lastChatter = now; setBubble(defaultLine()); return; }
    if (S.screen !== "HOME" || bubbleUntil || now - lastChatter < CHATTER_MS) return;
    lastChatter = now;
    let line;
    switch (chatterIndex++ % 5) {
      case 0: line = goalText(S.summary); break;
      case 1: line = S.summary.pendingCount ? S.summary.pendingCount + " cobros pendientes" : "Nada pendiente!"; break;
      case 2: line = "Tocame y te acaricio"; break;
      case 3: line = "Hoy: " + S.summary.todayCount + " cobros"; break;
      default: line = defaultLine();
    }
    setBubble(line);
  }
  let lastSatiety = performance.now();
  function updateSatiety(now) {
    if (now - lastSatiety < SATIETY_STEP_MS) return;
    lastSatiety = now;
    const was = isHungry();
    if (S.satiety > 0) S.satiety--;
    if (!was && isHungry()) { audioPlay("HUNGRY"); say("Tengo hambre, cobramos?", 4000); }
  }
  function updateConfirm(now) {
    if (S.confirm !== "NONE" && now - confirmSince > CONFIRM_TIMEOUT_MS) {
      if (S.screen === "QR_SHOW" || S.screen === "PHONE_WAIT") closeQuestion();
      else { S.confirm = "NONE"; setBubble(defaultLine()); }
    }
  }
  function updateSleep(now) {
    const busy = watching() || S.screen === "QR_WAIT" || S.syncBusy;
    if (!petSleeping() && !busy && now - lastKeyAt > SLEEP_AFTER_MS) petSetSleeping(true);
  }

  // ------------------------------------------------------------- Encabezado
  function accentFor(s) {
    switch (s) {
      case "PHONE_NUMBER": case "PHONE_AMOUNT": case "PHONE_CONFIRM": case "PHONE_WAIT": case "SYNC": return C.SKY;
      case "HISTORY": case "RECORD": return C.GOLD;
      case "REPORTS": return C.ORANGE;
      case "SETTINGS": case "INFO": return C.PINK;
      default: return C.MINT;
    }
  }
  function titleFor() {
    const pages = Math.max(1, Math.ceil(recordCount() / ROWS_PER_PAGE));
    switch (S.screen) {
      case "QR_AMOUNT": return S.kind === "LINK" ? "Enlace de pago" : "Cobro QR";
      case "QR_WAIT": return "Generando";
      case "PHONE_WAIT": return "Esperando pago";
      case "SYNC": return "Conciliar";
      case "SUCCESS": return "Listo";
      case "PHONE_NUMBER": case "PHONE_AMOUNT": case "PHONE_CONFIRM": return "Por telefono";
      case "HISTORY": return "Historial " + (S.page + 1) + "/" + pages;
      case "RECORD": return "Cobro #" + S.recordId;
      case "REPORTS": return "Reportes " + (S.page + 1) + "/" + REPORT_PAGES;
      case "SETTINGS": return "Ajustes";
      case "INFO": return "Informacion";
      default: return "";
    }
  }
  function drawBattery() {
    const X = 360, Y = 8, W = 40, H = 19;
    const usb = sim.usb, percent = sim.battery;
    const color = usb ? C.GOLD : percent <= 15 ? C.CORAL : C.MINT;
    drawRoundRect(X, Y, W, H, 4, color);
    fillRect(X + W, Y + 5, 3, H - 10, color);
    if (!usb) fillRect(X + 2, Y + H - 4, ((W - 4) * percent) / 100, 2, color);
    tiny(usb ? "USB" : percent + "%", X + W / 2, Y + 8, C.TEXT, "MC");
  }
  function renderHeader() {
    fillRect(0, 0, SCREEN_W, HEADER_H, C.PANEL);
    fillRect(0, HEADER_H - 2, SCREEN_W, 2, accentFor(S.screen));
    if (S.screen === "HOME") {
      text("Pago", 12, 17, F.title, C.MINT);
      text("Gotchi", 12 + textWidth("Pago", F.title), 17, F.title, C.TEXT);
    } else text(titleFor(), 12, 17, F.title, C.TEXT);

    if (db.settings.demo) chip(250, 17, 52, "DEMO", C.CORAL, C.DARK);
    else chip(250, 17, 52, "SIMUL", C.GOLD, C.DARK);
    chip(308, 17, 44, "Nv " + petLevel(S.summary.paidCount), C.VIOLET, C.DARK);
    drawBattery();

    const sdX = 414;
    fillRoundRect(sdX, 7, 18, 21, 3, C.MINT);
    fillTriangle(sdX, 7, sdX + 5, 7, sdX, 12, C.PANEL);
    tiny("SD", sdX + 9, 20, C.DARK, "MC");

    const GX = 442, GY = 3, GS = 32, cx = GX + GS / 2, cy = GY + GS / 2;
    for (let i = 0; i < 8; i++) {
      const a = (i * Math.PI) / 4;
      fillCircle(cx + Math.cos(a) * 9, cy + Math.sin(a) * 9, 2, C.PINK);
    }
    fillCircle(cx, cy, 8, C.PINK);
    fillCircle(cx, cy, 3, C.PANEL);
    if (S.screen !== "SETTINGS") addZone(GX - 4, 0, GS + 8, HEADER_H, "G");
  }

  // ---------------------------------------------------------------- Botones
  function actionsFor() {
    const a = [];
    const A = (label, key, look) => a.push({ label, key, look });
    switch (S.screen) {
      case "HOME": break;
      case "QR_AMOUNT": case "PHONE_NUMBER": case "PHONE_AMOUNT": {
        const qr = S.screen === "QR_AMOUNT";
        const enabled = S.screen === "PHONE_NUMBER" ? S.phone.length === PHONE_DIGITS : S.amount > 0 || (qr && S.kind === "QR");
        const label = S.screen === "PHONE_NUMBER" ? "Siguiente" : !qr ? "Siguiente"
          : S.kind === "LINK" ? "Crear enlace" : !S.amount ? "Monto libre" : "Generar QR";
        A(label, "#", enabled ? "MAIN" : "OFF"); A("Inicio", "H", "PLAIN");
        break;
      }
      case "QR_WAIT": A("Cancelar", "*", "DANGER"); break;
      case "QR_SHOW":
        if (S.confirm === "PAID") { A("Si, pagaron", "#", "MAIN"); A("No, volver", "*", "PLAIN"); }
        else if (S.confirm === "CANCEL") { A("Si, cancelar", "*", "DANGER"); A("No, volver", "#", "PLAIN"); }
        else { A("Ya pagado", "#", "MAIN"); A("Pendiente", "0", "PLAIN"); A("Cancelar", "*", "DANGER"); }
        break;
      case "PHONE_WAIT":
        if (S.confirm === "CANCEL") { A("Si, cancelar", "0", "DANGER"); A("No, volver", "*", "PLAIN"); }
        else { A("Pendiente", "*", "PLAIN"); A("Cancelar", "0", "DANGER"); }
        break;
      case "SYNC":
        if (S.syncBusy) A("Cancelar", "*", "DANGER");
        else if (!S.syncOk) { A("Repetir", "#", "MAIN"); A("Inicio", "*", "PLAIN"); }
        else A("Inicio", "*", "PLAIN");
        break;
      case "SUCCESS": A("Otro cobro", "#", "MAIN"); A("Inicio", "*", "PLAIN"); break;
      case "PHONE_CONFIRM": A("Enviar", "#", "MAIN"); A("Volver", "*", "PLAIN"); break;
      case "HISTORY":
        if (recordCount() > ROWS_PER_PAGE) A("Mas", "#", "MAIN");
        A("Inicio", "*", "PLAIN");
        break;
      case "RECORD": {
        const r = recordById(S.recordId);
        if (r && r.status !== "PAID" && r.peyId) A("Consultar", "#", "MAIN");
        if (r && r.status === "PENDING") { A("Pagado", "1", "PLAIN"); A("Cancelar", "0", "DANGER"); }
        A("Volver", "*", "PLAIN");
        break;
      }
      case "REPORTS": A("Siguiente", "#", "MAIN"); A("Inicio", "*", "PLAIN"); break;
      case "SETTINGS": A("Mas", "N", "MAIN"); A("Inicio", "*", "PLAIN"); break;
      case "INFO": A("Volver", "*", "PLAIN"); break;
    }
    return a;
  }
  function renderActions(x, y, w, h) {
    const actions = actionsFor(), count = actions.length;
    if (!count) return;
    const GAP = 4, rows = count <= 2 ? 1 : 2, rowH = Math.floor((h - (rows - 1) * GAP) / rows);
    actions.forEach((action, i) => {
      const row = count <= 2 ? 0 : Math.floor(i / 2);
      const full = count === 1 || (count === 3 && i === 2);
      let bx = x, bw = w;
      if (!full) {
        const first = i & ~1;
        const need0 = textWidth(actions[first].label, F.small) + 18;
        const need1 = textWidth(actions[first + 1].label, F.small) + 18;
        const firstW = Math.min(w - GAP - 56, Math.max(56, Math.floor(((w - GAP) * need0) / (need0 + need1))));
        bx = i % 2 === 0 ? x : x + firstW + GAP;
        bw = i % 2 === 0 ? firstW : w - firstW - GAP;
      }
      const by = y + row * (rowH + GAP);
      const main = action.look === "MAIN", danger = action.look === "DANGER";
      const fill = main ? C.GOLD : C.PANEL_HI;
      const edge = main ? C.GOLD : danger ? C.CORAL : C.EDGE;
      const ink = main ? C.DARK : danger ? C.CORAL : action.look === "OFF" ? C.MUTED : C.TEXT;
      card(bx, by, bw, rowH, fill, edge);
      const cx = bx + bw / 2, cy = by + rowH / 2;
      let drawn = false;
      for (const font of [F.bold, F.small]) {
        if (textWidth(action.label, font) <= bw - 10) { text(action.label, cx, cy, font, ink, "MC"); drawn = true; break; }
      }
      if (!drawn) {
        const sp = action.label.indexOf(" ");
        if (rowH >= 40 && sp > 0) {
          text(action.label.slice(0, sp), cx, cy - 11, F.small, ink, "MC");
          text(action.label.slice(sp + 1), cx, cy + 11, F.small, ink, "MC");
        } else tiny(action.label, cx, cy + 1, ink, "MC");
      }
      addZone(bx, by, bw, rowH, action.key);
    });
  }

  // ----------------------------------------------------------- Panel mascota
  function renderBubble() {
    const x = PANEL_X + 6, y = PANEL_Y + 3, w = PANEL_W - 12, h = 36;
    fillRect(PANEL_X + 2, PANEL_Y + 2, PANEL_W - 4, PET_Y - PANEL_Y - 2, C.PANEL);
    if (!bubbleText) return;
    fillRoundRect(x, y, w, h, 12, C.TEXT);
    fillTriangle(x + w / 2 - 7, y + h - 1, x + w / 2 + 7, y + h - 1, x + w / 2 + 2, y + h + 4, C.TEXT);
    if (textWidth(bubbleText, F.small) <= w - 10) { text(bubbleText, x + w / 2, y + h / 2, F.small, C.DARK, "MC"); return; }
    let split = -1;
    for (let i = bubbleText.indexOf(" "); i >= 0; i = bubbleText.indexOf(" ", i + 1)) {
      if (textWidth(bubbleText.slice(0, i), F.small) > w - 10) break;
      split = i;
    }
    const first = split < 0 ? bubbleText : bubbleText.slice(0, split);
    const second = split < 0 ? "" : bubbleText.slice(split + 1);
    text(first, x + w / 2, y + 10, F.small, C.DARK, "MC");
    text(second, x + w / 2, y + 26, F.small, C.DARK, "MC");
  }
  function renderStats() {
    const x = PANEL_X + 8, y = PET_Y + PET_H + 3;
    const energy = S.satiety >= 50 ? C.MINT : S.satiety >= 25 ? C.GOLD : C.CORAL;
    tiny("Energia", x, y + 9, C.MUTED);
    bar(x + 58, y + 5, 102, 9, S.satiety / 100, energy);
    const paid = S.summary.paidCount;
    tiny("Nivel " + petLevel(paid), x, y + 27, C.MUTED);
    bar(x + 58, y + 23, 102, 9, levelProgress(paid), C.VIOLET);
  }
  const NUMPAD = { X: CONTENT_X + 8, Y: 108, W: 86, GAP: 5, H: 47, STEP: 51 };
  function renderNumpad() {
    const keys = "123456789*0";
    for (let i = 0; i < 11; i++) {
      const key = keys[i];
      const x = NUMPAD.X + (i % 3) * (NUMPAD.W + NUMPAD.GAP), y = NUMPAD.Y + Math.floor(i / 3) * NUMPAD.STEP;
      const w = key === "0" ? NUMPAD.W * 2 + NUMPAD.GAP : NUMPAD.W;
      card(x, y, w, NUMPAD.H, key === "*" ? C.PANEL_HI : C.DARK, C.EDGE);
      if (key === "*") text("Borrar", x + w / 2, y + NUMPAD.H / 2, F.bold, C.CORAL, "MC");
      else text(key, x + w / 2, y + NUMPAD.H / 2, F.big, C.TEXT, "MC");
      addZone(x, y, w, NUMPAD.H, key);
    }
  }
  function renderPanel() {
    card(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, C.PANEL, C.EDGE);
    renderBubble();
    if (S.screen === "HOME") { renderStats(); addZone(PET_X, PET_Y, PET_W, PET_H, "0"); }
    else renderActions(ACTION_X, ACTION_Y, ACTION_W, ACTION_H);
  }

  // --------------------------------------------------------------- QR en pantalla
  function renderQrScreen() {
    const AREA_W = PANEL_X - 2, SIDE_X = PANEL_X + PANEL_W / 2, AREA_MID = AREA_W / 2;
    fillRect(0, 0, AREA_W, SCREEN_H, C.WHITE);
    const size = qrSize();
    if (size) {
      const scale = Math.max(1, Math.floor(Math.min(AREA_W, SCREEN_H) / size));
      const dim = size * scale, x0 = Math.floor((AREA_W - dim) / 2), y0 = Math.floor((SCREEN_H - dim) / 2);
      ctx.fillStyle = C.BLACK;
      for (let r = 0; r < size; r++) for (let c = 0; c < size; c++) if (qrMatrix[r][c]) ctx.fillRect(x0 + c * scale, y0 + r * scale, scale, scale);
    } else text("QR no disponible", AREA_MID, 160, F.bold, C.CORAL, "MC");

    const amount = S.amount ? uiMoney(S.amount) : "Monto libre";
    if (db.settings.demo) { fitted(amount, SIDE_X - 28, 21, PANEL_W - 62, C.GOLD); chip(SCREEN_W - 58, 21, 52, "DEMO", C.CORAL, C.DARK); }
    // 24 y no 21: la tipografia del navegador es mas alta que FreeSansBold24pt y se cortaba arriba.
    else fitted(amount, SIDE_X, 24, PANEL_W - 6, C.GOLD);
    card(PANEL_X, PANEL_Y, PANEL_W, 194, C.PANEL, C.EDGE);
    renderBubble();
    renderActions(PANEL_X + 6, 240, PANEL_W - 12, 74);
    if (S.confirm === "PAID") {
      card(10, 106, AREA_W - 20, 108, C.PANEL, C.MINT);
      text("Revisa tu banco", AREA_MID, 129, F.title, C.MINT, "MC");
      tiny(pub("Pey aun no lo ha confirmado.", "El banco aun no lo ha confirmado."), AREA_MID, 156, C.TEXT, "MC");
      text('Toca "Si, pagaron"', AREA_MID, 186, F.bold, C.GOLD, "MC");
    } else if (S.confirm === "CANCEL") {
      card(10, 106, AREA_W - 20, 108, C.PANEL, C.CORAL);
      text("Cancelar cobro?", AREA_MID, 129, F.title, C.CORAL, "MC");
      tiny(S.secondsLeft && S.kind === "QR" ? "El QR sigue pagable hasta vencer." : pub("Pey no permite anularlo.", "No se puede anular el cobro."), AREA_MID, 156, C.TEXT, "MC");
      text('Toca "Si, cancelar"', AREA_MID, 188, F.bold, C.GOLD, "MC");
    }
  }

  // ------------------------------------------------------------------ Iconos
  function drawIcon(index, x, y, color) {
    switch (index) {
      case 0:
        for (const [dx, dy] of [[-17, -17], [3, -17], [-17, 3]]) {
          fillRect(x + dx, y + dy, 14, 14, color);
          fillRect(x + dx + 3, y + dy + 3, 8, 8, C.PANEL);
          fillRect(x + dx + 5, y + dy + 5, 4, 4, color);
        }
        fillRect(x + 3, y + 3, 5, 5, color); fillRect(x + 12, y + 3, 5, 5, color);
        fillRect(x + 8, y + 8, 4, 4, color); fillRect(x + 3, y + 12, 5, 5, color); fillRect(x + 12, y + 12, 5, 5, color);
        break;
      case 1:
        fillRoundRect(x - 12, y - 19, 24, 38, 5, color);
        fillRect(x - 9, y - 14, 18, 25, C.PANEL);
        text("$", x, y - 2, F.bold, color, "MC");
        fillCircle(x, y + 15, 2, C.PANEL);
        break;
      case 2:
        fillCircle(x, y, 18, color); fillCircle(x, y, 14, C.PANEL);
        fillRect(x - 1, y - 10, 3, 12, C.TEXT); fillRect(x, y, 10, 3, C.TEXT);
        break;
      case 4:
        fillRoundRect(x - 17, y + 2, 9, 15, 2, color);
        fillRoundRect(x - 4, y - 8, 9, 25, 2, C.TEXT);
        fillRoundRect(x + 9, y - 18, 9, 35, 2, color);
        break;
      case 6:
        for (const [ox, col] of [[-18, color], [-4, C.TEXT]]) {
          rrPath(x + ox + 1.5, y - 8 + 1.5, 19, 13, 6.5);
          ctx.strokeStyle = col; ctx.lineWidth = 3; ctx.stroke();
        }
        break;
      case 7:
        fillRect(x - 14, y - 9, 22, 5, color); fillTriangle(x + 7, y - 15, x + 7, y + 1, x + 18, y - 7, color);
        fillRect(x - 8, y + 6, 22, 5, C.TEXT); fillTriangle(x - 7, y, x - 7, y + 16, x - 18, y + 8, C.TEXT);
        break;
      default:
        for (let i = 0; i < 8; i++) { const a = (i * Math.PI) / 4; fillCircle(x + Math.cos(a) * 15, y + Math.sin(a) * 15, 4, color); }
        fillCircle(x, y, 14, color); fillCircle(x, y, 6, C.PANEL);
    }
  }

  // ---------------------------------------------------------------- Pantallas
  function renderHome() {
    const first = ["Cobro", "Por", "Enlace", "Historial", "Reportes", "Conciliar"];
    const second = ["QR", "telefono", "de pago", "", "", ""];
    const icons = [0, 1, 6, 2, 4, 7];
    const colors = [C.MINT, C.SKY, C.CORAL, C.GOLD, C.ORANGE, C.SKY];
    const CARD_H = 85, STEP = 91;
    for (let i = 0; i < 6; i++) {
      const x = CONTENT_X + (i % 2) * 145, y = CONTENT_Y + Math.floor(i / 2) * STEP, mid = y + CARD_H / 2;
      card(x, y, 139, CARD_H, C.PANEL, C.EDGE);
      addZone(x, y, 139, CARD_H, String(i + 1));
      fillRoundRect(x + 2, mid - 14, 4, 28, 2, colors[i]);
      drawIcon(icons[i], x + 36, mid, colors[i]);
      if (second[i]) { text(first[i], x + 59, mid - 10, F.bold, C.TEXT); text(second[i], x + 59, mid + 10, F.bold, C.TEXT); }
      else text(first[i], x + 59, mid, F.bold, C.TEXT);
    }
  }
  function renderEntryBox() {
    card(CONTENT_X + 8, 48, CONTENT_W - 16, 54, C.DARK, accentFor(S.screen));
    let hint, hintColor = C.MUTED, value, color;
    if (S.screen === "PHONE_NUMBER") {
      value = phoneText(S.phone, true); color = S.phone ? C.TEXT : C.MUTED;
      hint = S.phone.length + " de " + PHONE_DIGITS + " digitos";
    } else {
      value = uiMoney(S.amount); color = S.amount ? C.GOLD : C.MUTED;
      if (S.screen === "PHONE_AMOUNT") hint = "A: " + phoneText(S.phone, false);
      else if (db.settings.demo) { hint = "MODO DEMO: no es un cobro real"; hintColor = C.CORAL; }
      else { hint = "SERVIDOR SIMULADO: no es real"; hintColor = C.CORAL; }
    }
    let chosen = F.bold;
    for (const font of [F.big, F.title, F.bold]) if (textWidth(value, font) <= CONTENT_W - 36) { chosen = font; break; }
    text(value, MID_X, 68, chosen, color, "MC");
    tiny(hint, MID_X, 91, hintColor, "MC");
  }
  function renderSuccessAmount(progress) {
    fillRect(CONTENT_X + 10, 100, CONTENT_W - 20, 52, C.PANEL);
    const shown = Math.floor(S.lastCents * Math.min(1, Math.max(0, progress)));
    fitted(S.lastCents ? uiMoney(shown) : "Monto libre", MID_X, 126, CONTENT_W - 30, C.GOLD);
  }
  function renderSuccess(now) {
    const title = { PAID: "COBRADO!", PENDING: "PENDIENTE", EXPIRED: "VENCIDO" }[S.lastStatus] || "CANCELADO";
    fitted(title, MID_X, 74, CONTENT_W - 30, statusColor(S.lastStatus));
    const age = now - screenSince;
    renderSuccessAmount(S.lastStatus === "PAID" && age < 900 ? age / 700 : 1);
    tiny(S.lastSaved ? "Guardado en la microSD" : "NO se guardo: revisa la microSD", MID_X, 166, S.lastSaved ? C.MUTED : C.CORAL, "MC");
    let note = "";
    if (S.lastStatus === "PAID") note = S.lastConfirmed ? pub("Confirmado por Pey", "Confirmado por el banco") : "Marcado a mano";
    else if (S.lastStatus === "PENDING") note = "Revisalo en Historial o Conciliar";
    else if (S.lastStatus === "CANCELED") note = pub("En Pey aun puede pagarse", "Aun puede pagarse");
    if (db.settings.demo) note = "Cobro de demostracion";
    tiny(note, MID_X, 186, S.lastConfirmed && !db.settings.demo ? C.MINT : C.GOLD, "MC");
    tiny("Meta de la semana", CONTENT_X + 18, 220, C.MUTED);
    tiny(Math.floor(goalRatio() * 100) + "%", CONTENT_X + CONTENT_W - 18, 220, C.TEXT, "MR");
    bar(CONTENT_X + 18, 234, CONTENT_W - 36, 18, goalRatio(), C.MINT);
    tiny(S.summary.weekCount + " de " + S.summary.weekGoal + " cobros", MID_X, 270, C.MUTED, "MC");
  }
  function renderPhoneConfirm() {
    text("Solicitud de cobro", MID_X, 66, F.bold, C.MUTED, "MC");
    fitted(uiMoney(S.amount), MID_X, 112, CONTENT_W - 30, C.GOLD);
    text(phoneText(S.phone, false), MID_X, 154, F.title, C.TEXT, "MC");
    tiny("Llegara al celular por CoDi.", MID_X, 214, C.TEXT, "MC");
    tiny("Vigencia: " + Math.max(6, db.settings.validMinutes) + " min", MID_X, 240, C.MUTED, "MC");
  }
  function renderCountdown() {
    fillRect(CONTENT_X + 10, 244, CONTENT_W - 20, 44, C.PANEL);
    tiny(S.secondsLeft ? "Vence en " + clockText(S.secondsLeft) : "Revisando...", MID_X, 255, C.TEXT, "MC");
    tiny("Se consulta sola cada pocos segundos", MID_X, 276, C.MUTED, "MC");
  }
  function renderPhoneWait() {
    text("Solicitud enviada", MID_X, 66, F.title, C.SKY, "MC");
    fitted(uiMoney(S.amount), MID_X, 108, CONTENT_W - 30, C.GOLD);
    text(phoneText(S.phone, false), MID_X, 146, F.bold, C.TEXT, "MC");
    tiny("Pide al cliente aprobarla", MID_X, 172, C.MUTED, "MC");
    renderCountdown();
    if (S.confirm === "CANCEL") {
      card(CONTENT_X + 10, 184, CONTENT_W - 20, 56, C.DARK, C.CORAL);
      tiny(pub("Pey no permite retirarla.", "No se puede retirar la solicitud."), MID_X, 199, C.TEXT, "MC");
      text('Toca "Si, cancelar"', MID_X, 222, F.bold, C.GOLD, "MC");
    }
  }
  function renderSync() {
    text(pub("Datos de Pey", "Datos del servidor"), MID_X, 66, F.title, C.SKY, "MC");
    if (db.settings.demo) tiny("MODO DEMO: sin datos reales", MID_X, 92, C.CORAL, "MC");
    if (S.syncBusy) { tiny(qrProgress(), MID_X, 262, C.MUTED, "MC"); return; }
    if (!S.syncOk) {
      text("No se pudo", MID_X, 140, F.title, C.CORAL, "MC");
      tiny(S.syncError, MID_X, 172, C.TEXT, "MC");
      tiny("Toca Repetir para intentar de nuevo", MID_X, 200, C.MUTED, "MC");
      return;
    }
    const labels = ["Pendientes ya pagados", "Pagos nuevos", pub("Cobros de hoy en Pey", "Cobros de hoy (servidor)")];
    const values = [S.syncSettled, S.syncAdded, S.syncTodayCount];
    for (let i = 0; i < 3; i++) {
      const y = 118 + i * 32;
      tiny(labels[i], CONTENT_X + 20, y, C.MUTED);
      tiny(String(values[i]), CONTENT_X + CONTENT_W - 20, y, C.TEXT, "MR");
      hLine(CONTENT_X + 20, y + 15, CONTENT_W - 40, C.EDGE);
    }
    card(CONTENT_X + 18, 216, CONTENT_W - 36, 56, C.DARK, C.GOLD);
    tiny(pub("Hoy segun Pey", "Hoy segun el servidor"), MID_X, 231, C.MUTED, "MC");
    text(uiMoney(S.syncTodayCents), MID_X, 255, F.title, C.GOLD, "MC");
  }
  function emptyList(title, detail) {
    card(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, C.PANEL, C.EDGE);
    text(title, MID_X, 150, F.title, C.TEXT, "MC");
    tiny(detail, MID_X, 184, C.MUTED, "MC");
  }
  function renderHistory() {
    if (!recordCount()) { emptyList("Sin cobros todavia", "Haz el primero desde el inicio"); return; }
    for (let i = 0; i < ROWS_PER_PAGE; i++) {
      const index = S.page * ROWS_PER_PAGE + i;
      if (index >= recordCount()) break;
      const r = recordNewest(index), y = CONTENT_Y + i * 50;
      card(CONTENT_X, y, CONTENT_W, 47, C.PANEL, C.EDGE);
      addZone(CONTENT_X, y, CONTENT_W, 47, String(i + 1));
      fillRoundRect(CONTENT_X + 2, y + 8, 4, 31, 2, statusColor(r.status));
      text(r.cents ? uiMoney(r.cents) : "Libre", CONTENT_X + 16, y + 15, F.bold, C.TEXT);
      tiny(payTypeName(r.type) + "  " + dateText(r.epoch), CONTENT_X + 16, y + 34, C.MUTED);
      chip(CONTENT_X + CONTENT_W - 82, y + 15, 74, statusLabel(r.status), statusColor(r.status), C.DARK);
      if (!r.saved) tiny("sin guardar", CONTENT_X + CONTENT_W - 10, y + 34, C.CORAL, "MR");
    }
  }
  function renderRecord() {
    const r = recordById(S.recordId);
    if (!r) { text("No encontrado", MID_X, 166, F.title, C.CORAL, "MC"); return; }
    fitted(r.cents ? uiMoney(r.cents) : "Monto libre", MID_X, 84, CONTENT_W - 30, C.GOLD);
    chip(MID_X - 55, 124, 110, payStatusName(r.status), statusColor(r.status), C.DARK);
    const labels = ["Tipo", "Fecha", "Telefono", pub("Pey", "Pago"), "Guardado"];
    const values = [
      typeLabel(r.type), dateText(r.epoch),
      r.type === "PHONE" && r.contact ? phoneText(r.contact, false) : "-",
      r.txId ? "Pago confirmado" : r.peyId ? "Sin confirmar" : "Sin identificador",
      r.saved ? "En microSD" : "Solo en memoria",
    ];
    for (let i = 0; i < 5; i++) {
      const y = 152 + i * 28;
      tiny(labels[i], CONTENT_X + 20, y, C.MUTED);
      tiny(values[i], CONTENT_X + CONTENT_W - 20, y, C.TEXT, "MR");
      hLine(CONTENT_X + 20, y + 13, CONTENT_W - 40, C.EDGE);
    }
  }
  function renderWeek(growth) {
    fillRoundRect(CONTENT_X + 1, CONTENT_Y + 1, CONTENT_W - 2, CONTENT_H - 2, 10, C.PANEL);
    text("Ultimos 7 dias (pesos)", MID_X, 62, F.bold, C.MUTED, "MC");
    const highest = Math.max(1, ...S.summary.dayCents);
    const names = ["Dom", "Lun", "Mar", "Mie", "Jue", "Vie", "Sab"], wday = new Date().getDay();
    const BASE = 264;
    hLine(CONTENT_X + 12, BASE, CONTENT_W - 24, C.EDGE);
    for (let slot = 0; slot < 7; slot++) {
      const age = 6 - slot, x = CONTENT_X + 18 + slot * 37, value = S.summary.dayCents[age];
      const height = value ? Math.max(4, Math.floor(((150 * value) / highest) * growth)) : 0;
      const color = age === 0 ? C.MINT : C.ORANGE;
      if (height) {
        fillRoundRect(x, BASE - height, 26, height, 4, color);
        tiny(compactMoney(value), x + 13, BASE - height - 10, C.TEXT, "MC");
      }
      const label = age === 0 ? "Hoy" : names[(wday + 7 - age) % 7];
      tiny(label, x + 13, BASE + 14, age === 0 ? C.MINT : C.MUTED, "MC");
    }
  }
  function renderReports(now) {
    const s = S.summary;
    if (S.page === 1) { renderWeek(Math.min(1, (now - screenSince) / 700)); return; }
    if (S.page === 0) {
      text("Hoy llevas", MID_X, 64, F.bold, C.MUTED, "MC");
      fitted(uiMoney(s.todayCents), MID_X, 106, CONTENT_W - 30, C.GOLD);
      const average = s.todayCount ? Math.floor(s.todayCents / s.todayCount) : 0;
      tiny(s.todayCount + " cobros    promedio " + uiMoney(average), MID_X, 144, C.TEXT, "MC");
      tiny("Meta semanal", CONTENT_X + 18, 182, C.MUTED);
      tiny(s.weekCount + " de " + s.weekGoal, CONTENT_X + CONTENT_W - 18, 182, C.TEXT, "MR");
      bar(CONTENT_X + 18, 196, CONTENT_W - 36, 22, goalRatio(), C.MINT);
      text(goalText(s), MID_X, 246, F.bold, goalMet(s) ? C.MINT : C.ORANGE, "MC");
      tiny("La propongo cada lunes", MID_X, 274, C.MUTED, "MC");
      return;
    }
    text("Total cobrado", MID_X, 64, F.bold, C.MUTED, "MC");
    fitted(uiMoney(s.paidCents), MID_X, 104, CONTENT_W - 30, C.GOLD);
    tiny(s.paidCount + " cobros pagados", MID_X, 138, C.TEXT, "MC");
    const paid = s.qrPaid + s.phonePaid + s.linkPaid;
    bar(CONTENT_X + 18, 164, CONTENT_W - 36, 18, paid ? 1 : 0, C.CORAL);
    if (paid) {
      bar(CONTENT_X + 18, 164, CONTENT_W - 36, 18, (s.qrPaid + s.phonePaid) / paid, C.SKY);
      bar(CONTENT_X + 18, 164, CONTENT_W - 36, 18, s.qrPaid / paid, C.MINT);
    }
    tiny("QR " + s.qrPaid, CONTENT_X + 18, 198, C.MINT);
    tiny("Tel " + s.phonePaid, MID_X, 198, C.SKY, "MC");
    tiny("Enlace " + s.linkPaid, CONTENT_X + CONTENT_W - 18, 198, C.CORAL, "MR");
    card(CONTENT_X + 18, 218, CONTENT_W - 36, 56, C.DARK, C.GOLD);
    tiny(s.pendingCount + " pendientes", MID_X, 234, C.MUTED, "MC");
    text(uiMoney(s.pendingCents), MID_X, 258, F.bold, C.GOLD, "MC");
  }
  function renderSettings() {
    const st = db.settings;
    const labels = ["Modo demo", "Probar gateway", "Revisar microSD", "Informacion", "Borrar datos demo",
      "Vigencia cobros", "Volumen", "Brillo", "Calibrar tactil"];
    const values = [
      st.demo ? "SI" : "NO", linkText(), "OK", ">", S.confirm === "CLEAR_DEMO" ? "Toca otra vez" : "",
      st.validMinutes + " min", st.volume ? st.volume + " de " + AUDIO_MAX_LEVEL : "Silencio",
      st.brightness + " de " + BRIGHTNESS_LEVELS, "OK",
    ];
    addScrollZone(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H);
    ctx.save();
    ctx.beginPath(); ctx.rect(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H); ctx.clip();
    for (let i = 0; i < SETTINGS_ROWS; i++) {
      const y = CONTENT_Y - settingsScroll + i * SETTINGS_STEP;
      if (y + SETTINGS_STEP < CONTENT_Y || y > CONTENT_Y + CONTENT_H) continue;
      const asking = i === 4 && S.confirm === "CLEAR_DEMO", h = SETTINGS_STEP - 4;
      card(CONTENT_X, y, CONTENT_W, h, C.PANEL, asking ? C.CORAL : C.EDGE);
      const middle = y + h / 2;
      fillRoundRect(CONTENT_X + 2, y + 9, 4, h - 18, 2, C.PINK);
      text(labels[i], CONTENT_X + 16, middle, F.bold, C.TEXT);
      tiny(values[i], CONTENT_X + CONTENT_W - 10, middle + 1, asking ? C.CORAL : C.GOLD, "MR");
    }
    ctx.restore();
  }
  function renderInfo() {
    const labels = ["Gateway", "Senal", "Contacto", "microSD", "Hora", "RAM", "PSRAM"];
    const secs = Math.floor((performance.now() - net.lastReply) / 1000);
    const values = [
      linkText(), sim.gatewayDown ? "-" : "-93 dBm / 6 dB", sim.gatewayDown ? "Nunca" : "hace " + secs + " s",
      "29820 MB", dateText(nowEpoch()), "214 KB libres", "7752 KB libres",
    ];
    for (let i = 0; i < 7; i++) {
      const y = 62 + i * 32;
      tiny(labels[i], CONTENT_X + 16, y, C.MUTED);
      tiny(values[i], CONTENT_X + CONTENT_W - 16, y, C.TEXT, "MR");
      hLine(CONTENT_X + 16, y + 15, CONTENT_W - 32, C.EDGE);
    }
  }
  function renderWait(now) {
    const title = S.kind === "PHONE" ? "Enviando solicitud" : S.kind === "LINK" ? "Creando enlace" : "Preparando tu QR";
    text(title, MID_X, 72, F.title, C.TEXT, "MC");
    fitted(S.amount ? uiMoney(S.amount) : "Monto libre", MID_X, 238, CONTENT_W - 30, C.GOLD);
    tiny(db.settings.demo ? "Cobro de demostracion" : qrProgress(), MID_X, 276, C.MUTED, "MC");
    renderSpinner(now);
  }
  function renderSpinner(now) {
    const active = Math.floor(now / 110) % 10;
    for (let i = 0; i < 10; i++) {
      const a = (i * 2 * Math.PI) / 10, distance = (active - i + 10) % 10, radius = Math.max(3, 12 - distance);
      fillCircle(MID_X + Math.cos(a) * 45, 160 + Math.sin(a) * 45, radius, distance < 3 ? C.GOLD : C.EDGE);
    }
    text("$", MID_X, 161, F.big, C.GOLD, "MC");
  }
  function renderContent(now) {
    fillRect(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, C.BG);
    if (S.screen === "HOME") return renderHome();
    if (S.screen === "HISTORY") return renderHistory();
    if (S.screen === "SETTINGS") return renderSettings();
    card(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, C.PANEL, C.EDGE);
    switch (S.screen) {
      case "QR_AMOUNT": case "PHONE_NUMBER": case "PHONE_AMOUNT": renderEntryBox(); renderNumpad(); break;
      case "QR_WAIT": renderWait(now); break;
      case "SUCCESS": renderSuccess(now); break;
      case "PHONE_CONFIRM": renderPhoneConfirm(); break;
      case "RECORD": renderRecord(); break;
      case "REPORTS": renderReports(now); break;
      case "INFO": renderInfo(); break;
      case "PHONE_WAIT": renderPhoneWait(); break;
      case "SYNC":
        renderSync();
        if (S.syncBusy) renderSpinner(now);
        break;
    }
  }

  // --------------------------------------------------------- Encendido (splash)
  const BOOT_MS = 3600;
  let booting = false, bootStart = 0, powered = false;
  function renderSplash(now) {
    const t = now - bootStart;
    fillRect(0, 0, SCREEN_W, SCREEN_H, C.PANEL);
    const img = sheets.HELLO;
    if (img.complete && img.naturalWidth) {
      const frame = Math.min(CLIP_FRAMES - 1, Math.floor(t / CLIP_FRAME_MS));
      const scale = 1.3, w = PET_W * scale, h = PET_H * scale;
      ctx.drawImage(img, frame * PET_W, 0, PET_W, PET_H, (SCREEN_W - w) / 2, 24, w, h);
    }
    const title = ["P", "a", "g", "o", "G", "o", "t", "c", "h", "i"];
    ctx.font = F.big;
    const total = textWidth("PagoGotchi", F.big);
    let x = (SCREEN_W - total) / 2;
    title.forEach((ch, i) => {
      const start = 1000 + i * 90, w = textWidth(ch, F.big);
      const p = Math.min(1, Math.max(0, (t - start) / 360));
      if (p > 0) {
        const y = 258 - Math.abs(Math.cos(p * Math.PI * 2.5)) * (1 - p) * 278;
        text(ch, x, y, F.big, i < 4 ? C.MINT : C.TEXT);
      }
      x += w;
    });
    bar(120, 292, 240, 8, t / BOOT_MS, C.MINT);
    // La pantalla se enciende poco a poco.
    const fade = 1 - Math.min(1, t / 500);
    if (fade > 0) fillRect(0, 0, SCREEN_W, SCREEN_H, `rgba(0,0,0,${fade})`);
  }
  let helloPlayed = false;
  function powerOn() {
    audio.resume();
    powered = true; booting = true; bootStart = performance.now(); helloPlayed = false;
    S.satiety = 60; S.screen = "HOME"; pet.once = null; pet.sleeping = false; pet.levelPending = 0;
    refreshSummary();
    log("Encendiendo PagoGotchi");
    syncPowerButton();
  }
  // Boton de encendido del equipo (solo en la pagina publica).
  function powerOff() {
    powered = false; booting = false;
    chargesCancel(); S.syncBusy = false; S.confirm = "NONE"; S.amount = 0; S.phone = "";
    pet.once = null; pet.levelPending = 0; bubbleText = ""; bubbleUntil = 0;
    syncPowerButton();
  }
  function syncPowerButton() {
    const btn = document.getElementById("pgPower");
    if (!btn) return;
    btn.setAttribute("aria-checked", String(powered));
    btn.classList.toggle("on", powered);
  }
  function finishBoot() {
    booting = false;
    go("HOME");
    lastKeyAt = performance.now();
    audioPlay("SAVED");
    say("Meta de la semana: " + S.summary.weekGoal + " cobros", 5000);
  }

  // ----------------------------------------------------------- Bucle principal
  const log = (msg) => {
    const el = document.getElementById("registro");
    if (!el) return;
    const time = new Date().toLocaleTimeString("es-MX", { hour12: false });
    const line = document.createElement("div");
    line.textContent = time + "  " + msg;
    el.prepend(line);
    while (el.childElementCount > 60) el.lastChild.remove();
  };

  const flash = { active: false, x: 0, y: 0, start: 0 };
  function drawFlash(now) {
    if (!flash.active) return;
    const age = now - flash.start;
    if (age >= 200) { flash.active = false; return; }
    const frame = Math.min(3, Math.max(0, Math.floor((age * 4) / 200))), alpha = [0.6, 0.43, 0.27, 0.14][frame];
    ctx.strokeStyle = `rgba(244,246,255,${alpha})`; ctx.lineWidth = 2;
    ctx.beginPath(); ctx.arc(flash.x, flash.y, 6 + frame * 7, 0, Math.PI * 2); ctx.stroke();
  }

  function render(now) {
    zones = [];
    if (!powered) {
      fillRect(0, 0, SCREEN_W, SCREEN_H, "#000");
      return;
    }
    if (booting) {
      renderSplash(now);
      return;
    }
    fillRect(0, 0, SCREEN_W, SCREEN_H, C.BG);
    if (S.screen === "QR_SHOW") renderQrScreen();
    else { renderHeader(); renderContent(now); renderPanel(); }
    drawPet(now, PET_X, PET_Y);
    drawFlash(now);
  }

  function tick() {
    // Todo el reloj sale de performance.now(): la marca de requestAnimationFrame
    // puede ser anterior a un toque y daria edades negativas.
    const now = performance.now();
    try {
      if (booting) {
        if (!helloPlayed && now - bootStart > 700) { helloPlayed = true; audioPlay("HELLO"); }
        if (now - bootStart >= BOOT_MS) finishBoot();
      } else if (powered) {
        updateCharges(); updateNotices(); updateWatch(now); updateBubble(now);
        updateSatiety(now); updateConfirm(now); updateSleep(now);
      }
      render(now);
      updateNarration();
    } catch (e) {
      console.error(e); // un error no debe detener la pantalla
    }
    requestAnimationFrame(tick);
  }

  // Comentario en vivo bajo el equipo (pagina publica): que esta haciendo o
  // esperando PagoGotchi en este momento.
  const noteEl = document.getElementById("pgNota");
  let noteShown = "";
  function narration() {
    if (!powered) return ["off", "Apagado. Pulsa el botón de encendido para prenderlo."];
    if (booting) return ["busy", "Encendiendo: arranca el equipo mientras Gotchi saluda."];
    if (petSleeping()) return ["wait", "En reposo: Gotchi se durmió por inactividad. Toca la pantalla para despertarlo."];
    const demo = db.settings.demo;
    if (task) {
      if (task.op === "create") {
        const what = S.kind === "PHONE" ? "la solicitud de cobro al teléfono" : S.kind === "LINK" ? "el enlace de pago" : "el código QR";
        return ["busy", demo ? "Creando " + what + " (modo demostración: el servidor se simula, sin radio ni banco real)."
          : "Pidiendo " + what + " por radio LoRa al gateway…"];
      }
      if (task.op === "check") return ["busy", "Consultando al servidor si el cliente ya pagó…"];
      return ["busy", "Conciliando: comparando tus cobros con los pagos del servidor…"];
    }
    const wait = watch.seconds ? " Vence en " + clockText(S.secondsLeft) + "." : "";
    switch (S.screen) {
      case "HOME": return ["wait", isHungry() ? "En espera: Gotchi tiene hambre. Elige cómo cobrar para darle de comer." : "En espera: elige cómo quieres cobrar (QR, teléfono o enlace)."];
      case "QR_AMOUNT": return ["wait", S.confirm === "FREE_AMOUNT" ? "Esperando tu confirmación: toca otra vez para crear un QR de monto libre."
        : "En espera: escribe el monto" + (S.kind === "LINK" ? " del enlace" : " del cobro") + " en el teclado."];
      case "PHONE_NUMBER": return ["wait", "En espera: escribe el número de celular de 10 dígitos (" + S.phone.length + " de " + PHONE_DIGITS + ")."];
      case "PHONE_AMOUNT": return ["wait", "En espera: escribe el monto que le vas a cobrar a ese celular."];
      case "PHONE_CONFIRM": return ["wait", "Esperando tu confirmación antes de enviar la solicitud al celular."];
      case "QR_SHOW":
        if (S.confirm === "PAID") return ["wait", "Esperando tu respuesta: ¿ya revisaste tu banco y confirmas que pagaron?"];
        if (S.confirm === "CANCEL") return ["wait", "Esperando tu respuesta: ¿seguro que quieres cancelar el cobro?"];
        return ["wait", "En espera del pago: el cliente debe escanear el QR con la app de su banco." + wait + " Se consulta solo cada pocos segundos."];
      case "PHONE_WAIT":
        if (S.confirm === "CANCEL") return ["wait", "Esperando tu respuesta: ¿seguro que quieres cancelar la solicitud?"];
        return ["wait", "En espera del pago: el cliente debe aprobar la solicitud en su celular." + wait];
      case "SUCCESS":
        return [S.lastStatus === "PAID" ? "ok" : "wait", S.lastStatus === "PAID" ? "Pago confirmado y guardado en el historial. Gotchi lo celebra y se come la moneda."
          : S.lastStatus === "PENDING" ? "Cobro guardado como pendiente: se puede revisar después en Historial o Conciliar."
          : S.lastStatus === "EXPIRED" ? "El cobro venció sin pago y quedó registrado como vencido."
          : "Cobro cancelado y anotado en el historial."];
      case "HISTORY": return ["wait", "Mostrando el historial de cobros guardados. Toca uno para ver su detalle."];
      case "RECORD": return ["wait", "Mostrando el detalle de un cobro. Puedes consultarlo, marcarlo pagado o cancelarlo."];
      case "REPORTS": return ["wait", "Mostrando reportes: lo cobrado hoy, los últimos 7 días y los totales."];
      case "SETTINGS": return ["wait", S.confirm === "CLEAR_DEMO" ? "Esperando tu confirmación: toca otra vez para borrar los datos demo." : "En ajustes: modo demo, vigencia, volumen y brillo."];
      case "INFO": return ["wait", "Mostrando la información del equipo: gateway, señal, hora y memoria."];
      case "SYNC":
        return S.syncOk ? ["ok", "Conciliación terminada: los cobros ya coinciden con el servidor."]
          : ["wait", "La conciliación no se pudo completar. Puedes repetirla."];
    }
    return ["wait", ""];
  }
  function updateNarration() {
    if (!noteEl) return;
    const [kind, msg] = narration();
    const key = kind + msg;
    if (key === noteShown) return;
    noteShown = key;
    noteEl.dataset.kind = kind;
    noteEl.querySelector(".txt").textContent = msg;
  }

  function applyBrightness() {
    const levels = [0.3, 0.5, 0.7, 0.85, 1];
    canvas.style.filter = `brightness(${levels[db.settings.brightness - 1]})`;
  }

  // ------------------------------------------------------------------ Entradas
  function pointFromEvent(ev) {
    const rect = canvas.getBoundingClientRect();
    return { x: ((ev.clientX - rect.left) * SCREEN_W) / rect.width, y: ((ev.clientY - rect.top) * SCREEN_H) / rect.height };
  }
  canvas.addEventListener("pointerdown", (ev) => {
    ev.preventDefault();
    audio.resume();
    if (!powered || booting) return;
    const p = pointFromEvent(ev);
    lastKeyAt = performance.now();
    flash.active = true; flash.x = p.x; flash.y = p.y; flash.start = performance.now();
    touchAction(p.x, p.y);
  });
  const KEYMAP = { Backspace: "*", Delete: "*", Enter: "#", Escape: "H", h: "H", H: "H", "*": "*", "#": "#" };
  (EMBED ? canvas : window).addEventListener("keydown", (ev) => {
    if (!powered || booting || ev.ctrlKey || ev.metaKey || ev.altKey) return;
    if (/^(INPUT|TEXTAREA|SELECT|BUTTON)$/.test(ev.target.tagName) && ev.key === "Enter") return;
    let key = null;
    if (/^[0-9]$/.test(ev.key)) key = ev.key; else if (KEYMAP[ev.key]) key = KEYMAP[ev.key];
    if (key === null) return;
    ev.preventDefault();
    audio.resume();
    if (key === "H") holdHome(); else onKey(key);
  });

  // Controles de la pagina (lo que no existe en el equipo real).
  if (!EMBED) {
  const $ = (id) => document.getElementById(id);
  function currentRecord() { return watching() ? recordById(S.recordId) : null; }
  $("encender").addEventListener("click", () => { powerOn(); });
  $("pagar").addEventListener("click", () => {
    audio.resume();
    const r = currentRecord() || (S.screen === "RECORD" ? recordById(S.recordId) : null);
    if (!r || r.status === "PAID") { log("No hay un cobro pendiente a la vista que pagar"); return; }
    if (db.settings.demo) { demoCreatedAt = 0; watch.nextCheck = performance.now(); log("Demo: el cliente paga (se vera en la siguiente consulta)"); }
    else { sim.serverPaid.add(r.id); net.notice = r.id; log("El cliente pago: el servidor avisa al equipo"); }
  });
  $("vencer").addEventListener("click", () => {
    if (!watching() || !watch.seconds) { log("Solo vence un QR o solicitud en pantalla"); return; }
    watch.startedAt -= watch.seconds * 1000;
    log("El cobro se vence");
  });
  $("caido").addEventListener("change", (ev) => { sim.gatewayDown = ev.target.checked; log(sim.gatewayDown ? "Gateway sin respuesta" : "Gateway de nuevo en linea"); });
  $("usb").addEventListener("change", (ev) => { sim.usb = ev.target.checked; });
  $("borrar").addEventListener("click", () => {
    if (!confirm("Borrar todos los cobros guardados en este simulador?")) return;
    db.real = []; db.demo = []; persist(); sim.serverPaid.clear(); refreshSummary(); go("HOME"); log("Datos borrados");
  });
  $("ejemplo").addEventListener("click", () => {
    const now = nowEpoch(), types = ["QR", "QR", "PHONE", "LINK", "QR"];
    for (let d = 0; d < 9; d++) {
      const n = 1 + (d % 3);
      for (let k = 0; k < n; k++) {
        const t = types[(d + k) % types.length];
        recordAdd({ id: 0, epoch: now - d * 86400 - k * 3600 - 600, cents: (3 + ((d * 7 + k * 11) % 40)) * 1000 + 50 * (k % 2),
          type: t, status: "PAID", saved: true, contact: t === "PHONE" ? "5512345678" : "", peyId: "SIM-" + d + k, txId: "SIMTX-" + d + k, expires: 0 });
      }
    }
    recordAdd({ id: 0, epoch: now - 300, cents: 12500, type: "QR", status: "PENDING", saved: true, contact: "", peyId: "SIM-P1", txId: "", expires: now + 300 });
    refreshSummary(); log("Se agregaron cobros de ejemplo"); if (S.screen === "HOME") say("Cuantos cobros!");
  });

  }

  window.pagogotchi = { S, db, sim, onKey, go, powerOn, zones: () => zones.map((z) => ({ ...z })) }; // para depurar desde la consola
  applyBrightness();
  S.summary = recordSummary();
  requestAnimationFrame(tick);
  if (EMBED) {
    canvas.tabIndex = 0;
    const power = document.getElementById("pgPower");
    if (power) power.addEventListener("click", () => { audio.resume(); if (powered) powerOff(); else powerOn(); });
    const start = () => { if (!powered) powerOn(); };
    if ("IntersectionObserver" in window) {
      const watcher = new IntersectionObserver((entries) => {
        if (entries.some((e) => e.isIntersecting)) { start(); watcher.disconnect(); }
      }, { threshold: 0.5 });
      watcher.observe(canvas);
    } else start();
  } else log("Pulsa Encender para arrancar el equipo");
})();
