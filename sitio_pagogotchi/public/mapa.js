// Mapa navegable en un <canvas>: arrastrar para moverse, rueda o botones para
// acercar. Las medidas del mundo estan en metros.
(function () {
  'use strict';
  const { formatMoney } = window.PagoGotchiSim;

  const COLORS = {
    ground: '#101a33', street: '#3a4d7c', text: '#e8ecff', muted: '#8d9ac4',
    mint: '#3df2b4', blue: '#4cc9f9', yellow: '#ffc93c', red: '#ff6b81',
    purple: '#9d7bff', off: '#6b7290',
  };
  const PACKET_COLORS = {
    SOLICITUD: COLORS.mint, FALTAN: COLORS.mint, CONSULTA: COLORS.purple,
    CONFIRMA: COLORS.purple, PARTE: COLORS.blue, AVISO: COLORS.yellow,
    ERROR: COLORS.red,
  };
  const EARTH = 6378137;
  const MAX_SCALE = 1.6;        // pixeles por metro
  const MAX_TILES = 350;
  // Nivel de detalle segun cuantos pixeles ocupa un kilometro.
  const MID_DETAIL = 75;
  const NEAR_DETAIL = 190;

  function circle(ctx, x, y, radius, fill, stroke, width = 1) {
    ctx.beginPath();
    ctx.arc(x, y, radius, 0, Math.PI * 2);
    if (fill) { ctx.fillStyle = fill; ctx.fill(); }
    if (stroke) { ctx.strokeStyle = stroke; ctx.lineWidth = width; ctx.stroke(); }
  }

  function line(ctx, a, b, color, width = 1, dash = []) {
    ctx.beginPath();
    ctx.setLineDash(dash);
    ctx.moveTo(a.x, a.y);
    ctx.lineTo(b.x, b.y);
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.stroke();
    ctx.setLineDash([]);
  }

  // Texto de tamano fijo en pantalla. unit: metros por pixel.
  function label(ctx, text, x, y, color, unit, size = 12, bold = false) {
    ctx.font = `${bold ? '700 ' : ''}${size * unit}px system-ui, sans-serif`;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.lineWidth = 3 * unit;
    ctx.strokeStyle = COLORS.ground;
    ctx.strokeText(text, x, y);
    ctx.fillStyle = color;
    ctx.fillText(text, x, y);
  }

  // Gotchi, el pato blanco: una pose segun lo que esta haciendo el equipo.
  // Las imagenes son las poses de la mascota (239 x 312, fondo transparente).
  const POSES = {
    waiting: 'espera', requesting: 'pide', paid: 'pagado', failed: 'falla',
  };
  const POSE_RATIO = 239 / 312;
  const poses = {};
  const loaded = new Set();
  const onLoaded = [];
  for (const [state, name] of Object.entries(POSES)) {
    const image = new Image();
    image.onload = () => {
      loaded.add(state);
      onLoaded.forEach((repaint) => repaint());
    };
    image.src = `gotchi/${name}.png`;
    poses[state] = image;
  }

  // Marca sobre la cabeza, como en las animaciones: moneda al cobrar, cruz roja
  // si falla y ondas de radio mientras pide.
  function drawBadge(ctx, x, y, height, state) {
    const r = height * 0.125;
    const bx = x + height * 0.3;
    const by = y - height * 0.5;
    if (state === 'paid') {
      circle(ctx, bx, by, r, COLORS.yellow, '#b8860b', r * 0.18);
      ctx.font = `800 ${r * 1.3}px system-ui, sans-serif`;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillStyle = '#7a5600';
      ctx.fillText('$', bx, by + r * 0.06);
    } else if (state === 'failed') {
      circle(ctx, bx, by, r, COLORS.red, '#ffffff', r * 0.14);
      const k = r * 0.42;
      line(ctx, { x: bx - k, y: by - k }, { x: bx + k, y: by + k }, '#ffffff', r * 0.3);
      line(ctx, { x: bx + k, y: by - k }, { x: bx - k, y: by + k }, '#ffffff', r * 0.3);
    } else if (state === 'requesting') {
      ctx.lineCap = 'round';
      for (const k of [0.45, 0.9, 1.35]) {
        ctx.beginPath();
        ctx.arc(bx, by + r * 0.9, r * k, Math.PI * 1.22, Math.PI * 1.78);
        ctx.strokeStyle = COLORS.blue;
        ctx.lineWidth = r * 0.26;
        ctx.stroke();
      }
    }
  }

  // (x, y) es el centro del cuerpo; size es una cuarta parte, mas o menos, de
  // la altura del pato.
  function drawPet(ctx, x, y, size, state) {
    const image = poses[state] || poses.waiting;
    if (!loaded.has(state in poses ? state : 'waiting')) {
      circle(ctx, x, y, size, state === 'failed' ? COLORS.red : '#ffffff',
        '#0b1226', size * 0.12);
      return;
    }
    const height = size * 3.4;
    ctx.drawImage(image, x - height * POSE_RATIO / 2, y - height * 0.58,
      height * POSE_RATIO, height);
    drawBadge(ctx, x, y, height, state);
  }

  function box(ctx, x, y, w, h, radius, fill, stroke, width) {
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, radius);
    if (fill) { ctx.fillStyle = fill; ctx.fill(); }
    if (stroke) { ctx.strokeStyle = stroke; ctx.lineWidth = width; ctx.stroke(); }
  }

  // Iconos dibujados en una cuadricula de -1 a 1 y escalados a r.
  const ICONS = {
    // Router: caja con dos antenas, luces y ondas.
    repeater(ctx, color, fine) {
      circle(ctx, 0, 0, 1.3, '#0b1226', color, 0.13);
      ctx.lineCap = 'round';
      for (const side of [-1, 1]) {
        line(ctx, { x: side * 0.5, y: 0.2 }, { x: side * 0.72, y: -0.55 },
          color, 0.17);
        circle(ctx, side * 0.72, -0.58, 0.13, color);
      }
      box(ctx, -0.82, 0.12, 1.64, 0.6, 0.18, color);
      if (!fine) return;
      for (const x of [-0.48, -0.16, 0.16]) circle(ctx, x, 0.42, 0.09, '#0b1226');
      for (const radius of [0.26, 0.52]) {
        ctx.beginPath();
        ctx.arc(0, -0.2, radius, Math.PI * 1.22, Math.PI * 1.78);
        ctx.strokeStyle = color;
        ctx.lineWidth = 0.13;
        ctx.stroke();
      }
    },
    // Servidor: gabinete con tres equipos.
    server(ctx, color, fine) {
      box(ctx, -1.15, -1.3, 2.3, 2.6, 0.3, '#0b1226', color, 0.14);
      for (const y of [-1.02, -0.32, 0.38]) {
        box(ctx, -0.84, y, 1.68, 0.54, 0.13, color);
        circle(ctx, -0.56, y + 0.27, 0.12, '#3df2b4');
        if (!fine) continue;
        for (const x of [0.02, 0.26, 0.5]) {
          line(ctx, { x, y: y + 0.15 }, { x, y: y + 0.39 }, '#0b1226', 0.1);
        }
      }
    },
    // Gateway: torre de antena sobre un fondo solido.
    gateway(ctx, color, fine) {
      const dark = '#0b1226';
      box(ctx, -1.15, -1.15, 2.3, 2.3, 0.42, color, dark, 0.1);
      ctx.lineCap = 'round';
      const top = { x: 0, y: -0.42 };
      for (const side of [-1, 1]) {
        line(ctx, top, { x: side * 0.56, y: 0.86 }, dark, 0.18);
      }
      line(ctx, { x: -0.37, y: 0.44 }, { x: 0.37, y: 0.44 }, dark, 0.15);
      circle(ctx, top.x, top.y, 0.21, dark);
      ctx.strokeStyle = dark;
      ctx.lineWidth = 0.14;
      for (const radius of fine ? [0.45, 0.76] : [0.56]) {
        for (const middle of [0, Math.PI]) {
          ctx.beginPath();
          ctx.arc(top.x, top.y, radius, middle - Math.PI * 0.23,
            middle + Math.PI * 0.23);
          ctx.stroke();
        }
      }
    },
  };

  function drawIcon(ctx, type, x, y, r, color, fine = true) {
    ctx.save();
    ctx.translate(x, y);
    ctx.scale(r, r);
    ICONS[type](ctx, color, fine);
    ctx.restore();
  }

  // Icono para las casillas de la barra de controles.
  function paintIcon(canvas, type) {
    const ratio = window.devicePixelRatio || 1;
    const size = 24;
    canvas.width = canvas.height = size * ratio;
    const ctx = canvas.getContext('2d');
    ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
    if (type === 'device') {
      // La imagen puede tardar en cargar: se dibuja otra vez al terminar.
      const paintPet = () => {
        ctx.clearRect(0, 0, size, size);
        drawPet(ctx, size / 2, size * 0.57, size * 0.27, 'waiting');
      };
      paintPet();
      onLoaded.push(paintPet);
    } else {
      const color = { repeater: COLORS.blue, gateway: COLORS.mint,
        server: COLORS.purple }[type];
      drawIcon(ctx, type, size / 2, size / 2, 8.5, color);
    }
  }

  function bubble(ctx, node, unit) {
    const texts = {
      requesting: ['…', COLORS.blue],
      waiting: [`${{ QR: 'QR', TEL: 'Tel', ENLACE: 'Enlace' }[node.charge?.kind]
      } ${formatMoney(node.charge?.cents || 0)}`, COLORS.text],
      paid: ['¡Pagado!', COLORS.yellow],
      failed: ['!', COLORS.red],
    };
    if (!texts[node.state]) return;
    const [text, color] = texts[node.state];
    ctx.font = `700 ${12 * unit}px system-ui, sans-serif`;
    const width = Math.max(26 * unit, ctx.measureText(text).width + 12 * unit);
    const y = node.y - 38 * unit;
    ctx.fillStyle = '#0b1226';
    ctx.strokeStyle = color;
    ctx.lineWidth = 1.5 * unit;
    ctx.beginPath();
    ctx.roundRect(node.x - width / 2, y - 10 * unit, width, 20 * unit, 8 * unit);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = color;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(text, node.x, y);
  }

  function createMap(canvas, sim, onSelect) {
    const view = { x: 0, y: 0, scale: 0.1 };
    // Que se muestra. El nodo elegido se ve aunque su tipo este oculto.
    let layers = { device: true, repeater: true, gateway: true, server: true };
    let chosen = null;
    const visible = (node) => Boolean(node) &&
      (layers[node.type] || node.id === chosen);
    const tiles = new Map();
    const base = document.createElement('canvas');
    let tilesChanged = 0;
    let baseKey = '';
    let projection = null;

    const width = () => canvas.clientWidth;
    const height = () => canvas.clientHeight;

    function minScale() {
      return Math.min(width() / sim.world.width, height() / sim.world.height) * 0.95;
    }

    function clamp() {
      view.scale = Math.max(minScale(), Math.min(MAX_SCALE, view.scale));
      view.x = Math.max(0, Math.min(sim.world.width, view.x));
      view.y = Math.max(0, Math.min(sim.world.height, view.y));
    }

    const toWorld = (sx, sy) => ({
      x: view.x + (sx - width() / 2) / view.scale,
      y: view.y + (sy - height() / 2) / view.scale,
    });

    // Acerca o aleja sin mover el punto que esta bajo el puntero.
    function zoom(factor, sx = width() / 2, sy = height() / 2) {
      const before = toWorld(sx, sy);
      view.scale *= factor;
      clamp();
      const after = toWorld(sx, sy);
      view.x += before.x - after.x;
      view.y += before.y - after.y;
      clamp();
    }

    function pan(dx, dy) {
      view.x -= dx / view.scale;
      view.y -= dy / view.scale;
      clamp();
    }

    function home() {
      view.x = sim.world.width / 2;
      view.y = sim.world.height / 2;
      view.scale = Math.max(width(), 600) / 5500;
      clamp();
    }

    function showAll() {
      view.x = sim.world.width / 2;
      view.y = sim.world.height / 2;
      view.scale = minScale();
    }

    function centerOn(node) {
      view.x = node.x;
      view.y = node.y;
      view.scale = Math.max(view.scale, NEAR_DETAIL / 1000 * 1.2);
      clamp();
    }

    function bounds(margin = 0) {
      const a = toWorld(-margin, -margin);
      const b = toWorld(width() + margin, height() + margin);
      return { left: a.x, top: a.y, right: b.x, bottom: b.y };
    }

    const inside = (point, box) => point.x >= box.left && point.x <= box.right &&
      point.y >= box.top && point.y <= box.bottom;

    // ---------------------------------------------------- Fondo del mapa

    // Los mosaicos de OpenStreetMap usan la proyeccion Web Mercator.
    function project() {
      const k = Math.cos(sim.world.lat * Math.PI / 180);
      const cx = EARTH * sim.world.lon * Math.PI / 180;
      const cy = EARTH *
        Math.log(Math.tan(Math.PI / 4 + sim.world.lat * Math.PI / 360));
      return {
        k, west: cx - sim.world.width / 2 / k, north: cy + sim.world.height / 2 / k,
      };
    }

    function tile(z, x, y) {
      const key = `${z}/${x}/${y}`;
      let item = tiles.get(key);
      if (!item) {
        item = { ready: false, surface: null };
        const image = new Image();
        image.onload = () => {
          // Colores invertidos una sola vez, para un fondo oscuro.
          const surface = document.createElement('canvas');
          surface.width = surface.height = 256;
          const ctx = surface.getContext('2d');
          ctx.filter = 'invert(1) hue-rotate(180deg) saturate(0.55) brightness(0.85)';
          ctx.drawImage(image, 0, 0, 256, 256);
          item.surface = surface;
          item.ready = true;
          tilesChanged++;
        };
        image.referrerPolicy = 'strict-origin-when-cross-origin';
        image.src = `https://tile.openstreetmap.org/${key}.png`;
        tiles.set(key, item);
        if (tiles.size > MAX_TILES) tiles.delete(tiles.keys().next().value);
      }
      return item;
    }

    function drawBase(pixelWidth, pixelHeight, ratio) {
      const key = [pixelWidth, pixelHeight, view.x.toFixed(1), view.y.toFixed(1),
        view.scale.toFixed(5), tilesChanged].join(':');
      if (key === baseKey) return;
      baseKey = key;
      projection ||= project();
      base.width = pixelWidth;
      base.height = pixelHeight;
      const ctx = base.getContext('2d');
      ctx.fillStyle = COLORS.ground;
      ctx.fillRect(0, 0, pixelWidth, pixelHeight);
      const scale = view.scale * ratio;
      ctx.setTransform(scale, 0, 0, scale, pixelWidth / 2 - view.x * scale,
        pixelHeight / 2 - view.y * scale);

      const { k, west, north } = projection;
      const half = Math.PI * EARTH;
      const z = Math.max(11, Math.min(17,
        Math.round(Math.log2(2 * half * k * scale / 256))));
      const size = 2 * half / 2 ** z;  // metros Mercator por mosaico
      const box = bounds();
      const visible = [];
      let missing = false;
      for (let tx = Math.floor((west + box.left / k + half) / size);
        tx <= Math.floor((west + box.right / k + half) / size); tx++) {
        for (let ty = Math.floor((half - north + box.top / k) / size);
          ty <= Math.floor((half - north + box.bottom / k) / size); ty++) {
          const item = tile(z, tx, ty);
          if (!item.ready) missing = true;
          visible.push({
            item, x: (tx * size - half - west) * k,
            y: (north - half + ty * size) * k, side: size * k,
          });
        }
      }
      // Mientras faltan mosaicos (o sin internet) se ven las calles guardadas.
      if (missing) {
        ctx.beginPath();
        for (const point of sim.streets) {
          if (!inside(point, box)) continue;
          for (const next of point.next) {
            ctx.moveTo(point.x, point.y);
            ctx.lineTo(next.x, next.y);
          }
        }
        ctx.strokeStyle = COLORS.street;
        ctx.lineWidth = 1.5 / view.scale;
        ctx.stroke();
      }
      for (const { item, x, y, side } of visible) {
        if (item.ready) {
          ctx.drawImage(item.surface, x, y, side + 1 / scale, side + 1 / scale);
        }
      }
    }

    // ---------------------------------------------------------- Dibujo

    function drawCoverage(ctx, selected, unit, box, detail) {
      const radius = sim.options.handheldRange;
      for (const node of sim.antennas) {
        if (!node.on || node.id === selected || !visible(node) ||
            node.x + radius < box.left || node.x - radius > box.right ||
            node.y + radius < box.top || node.y - radius > box.bottom) continue;
        const color = node.type === 'gateway' ? COLORS.mint : COLORS.blue;
        ctx.globalAlpha = 0.035;
        circle(ctx, node.x, node.y, radius, color);
        if (detail > 0) {
          ctx.globalAlpha = 0.25;
          circle(ctx, node.x, node.y, radius, null, color, unit);
        }
      }
      const node = sim.nodes.get(selected);
      if (node && node.type !== 'server' && node.on &&
          (node.type !== 'device' || node.state !== 'idle')) {
        const color = node.type === 'gateway' ? COLORS.mint : COLORS.blue;
        ctx.globalAlpha = 0.12;
        circle(ctx, node.x, node.y, radius, color);
        ctx.globalAlpha = 0.9;
        circle(ctx, node.x, node.y, radius, null, color, 3 * unit);
        if (node.type !== 'device') {
          // Alcance hacia otras antenas.
          ctx.setLineDash([8 * unit, 8 * unit]);
          circle(ctx, node.x, node.y, sim.options.range, null, color, 2 * unit);
          ctx.setLineDash([]);
        }
      }
      ctx.globalAlpha = 1;
    }

    function drawLinks(ctx, selected, unit, box, detail) {
      if (detail > 0) {
        ctx.globalAlpha = 0.45;
        for (const a of sim.antennas) {
          if (!a.on || !visible(a)) continue;
          for (const b of sim.antennasWithin(a, sim.options.range)) {
            if (a.id < b.id && visible(b) && (inside(a, box) || inside(b, box))) {
              line(ctx, a, b, '#8aa4e8', unit, [5 * unit, 7 * unit]);
            }
          }
        }
        ctx.globalAlpha = 1;
      }
      for (const gateway of sim.antennas) {
        const server = gateway.on && sim.nodes.get(gateway.serverId);
        if (server && visible(gateway) && visible(server) &&
            (inside(gateway, box) || inside(server, box))) {
          line(ctx, gateway, server, '#49a995', 1.5 * unit, [2 * unit, 5 * unit]);
        }
      }
      const node = sim.nodes.get(selected);
      if (node?.type === 'device' && node.state !== 'idle') {
        const route = sim.routeToGateway(node.id);
        if (!route) return;
        for (let i = 1; i < route.length; i++) {
          const from = sim.nodes.get(route[i - 1]);
          const to = sim.nodes.get(route[i]);
          if (visible(from) && visible(to)) line(ctx, from, to, COLORS.mint, 3 * unit);
        }
        const gateway = sim.nodes.get(route.at(-1));
        const server = sim.nodes.get(gateway.serverId);
        if (visible(gateway) && visible(server)) {
          line(ctx, gateway, server, COLORS.mint, 3 * unit, [8 * unit, 6 * unit]);
        }
      }
    }

    function drawRadio(ctx, unit, box, detail) {
      for (const tx of sim.transmissions) {
        const from = sim.nodes.get(tx.from);
        if (!visible(from)) continue;
        const reach = from.type === 'device'
          ? sim.options.handheldRange : sim.options.range;
        if (from.x + reach < box.left || from.x - reach > box.right ||
            from.y + reach < box.top || from.y - reach > box.bottom) continue;
        const progress = Math.min(1, (sim.time - tx.start) / (tx.end - tx.start));
        const color = PACKET_COLORS[tx.packet.type];
        ctx.globalAlpha = (0.5 * (1 - progress) + 0.08) * (detail ? 1 : 0.5);
        circle(ctx, from.x, from.y, reach * progress, null, color, 2 * unit);
        ctx.globalAlpha = 1;
        for (const id of tx.receivers) {
          const to = sim.nodes.get(id);
          if (!visible(to) || !sim.interested(to, tx.packet)) continue;
          circle(ctx, from.x + (to.x - from.x) * progress,
            from.y + (to.y - from.y) * progress, (detail ? 5 : 3) * unit, color);
        }
      }
      for (const effect of sim.effects) {
        const age = (sim.time - effect.time) / 900;
        ctx.globalAlpha = Math.max(0, 1 - age);
        if (effect.kind === 'link') {
          const a = sim.nodes.get(effect.from);
          const b = sim.nodes.get(effect.to);
          if (visible(a) && visible(b) && (inside(a, box) || inside(b, box))) {
            line(ctx, a, b, PACKET_COLORS[effect.type], (detail ? 2.5 : 1.5) * unit);
          }
        } else if (detail) {
          const at = sim.nodes.get(effect.at);
          if (visible(at) && inside(at, box)) {
            const color = effect.kind === 'collision' ? COLORS.red : COLORS.muted;
            const size = 8 * unit;
            line(ctx, { x: at.x - size, y: at.y - size },
              { x: at.x + size, y: at.y + size }, color, 3 * unit);
            line(ctx, { x: at.x + size, y: at.y - size },
              { x: at.x - size, y: at.y + size }, color, 3 * unit);
          }
        }
        ctx.globalAlpha = 1;
      }
    }

    function drawStation(ctx, node, unit, detail) {
      const gateway = node.type === 'gateway';
      const color = !node.on ? COLORS.off : gateway ? COLORS.mint : COLORS.blue;
      const r = [7, 12, 17][detail] * unit;
      drawIcon(ctx, node.type, node.x, node.y, r, color, detail > 0);
      if (detail > 0) {
        label(ctx, node.on ? node.id : `${node.id} apagado`, node.x,
          node.y + r * 1.3 + 9 * unit, color, unit, 11, true);
      }
      if (node.sending && detail) {
        circle(ctx, node.x + r, node.y - r, 4 * unit, '#ffffff');
      }
    }

    function drawServer(ctx, node, unit, detail, isSelected) {
      const r = [8, 13, 17][detail] * unit;
      drawIcon(ctx, 'server', node.x, node.y, r,
        isSelected ? COLORS.yellow : COLORS.purple, detail > 0);
      if (detail > 0) {
        label(ctx, node.id, node.x, node.y + r * 1.3 + 9 * unit, COLORS.text,
          unit, 11, true);
      }
    }

    // Un PagoGotchi solo aparece mientras hace una transaccion.
    function drawDevices(ctx, selected, unit, box, detail) {
      let count = 0;
      for (const device of sim.devices()) {
        if (device.state === 'idle' || !visible(device) || !inside(device, box)) {
          continue;
        }
        count++;
        const color = { paid: COLORS.yellow, failed: COLORS.red,
          requesting: COLORS.blue, waiting: COLORS.mint }[device.state];
        ctx.globalAlpha = 0.28;
        circle(ctx, device.x, device.y, (detail === 0 ? 10 : 22) * unit, color);
        ctx.globalAlpha = 1;
        if (detail === 0) {
          circle(ctx, device.x, device.y, 4.5 * unit, color, '#ffffff', unit);
        } else {
          drawPet(ctx, device.x, device.y, (detail === 1 ? 9 : 13) * unit,
            device.state);
          label(ctx, device.name, device.x, device.y + 23 * unit,
            COLORS.text, unit, 10, true);
          bubble(ctx, device, unit);
        }
        if (device.id === selected) {
          circle(ctx, device.x, device.y, 24 * unit, null, COLORS.yellow, 3 * unit);
        }
        if (detail === 2 && !sim.bestAntenna(device)) {
          label(ctx, 'sin señal', device.x, device.y + 34 * unit,
            COLORS.red, unit, 10, true);
        }
      }
      // Si el equipo elegido esta en espera, solo se marca su ubicacion.
      const waiting = sim.nodes.get(selected);
      if (waiting?.type === 'device' && waiting.state === 'idle') {
        ctx.setLineDash([5 * unit, 4 * unit]);
        circle(ctx, waiting.x, waiting.y, 14 * unit, null, COLORS.yellow, 2 * unit);
        ctx.setLineDash([]);
        label(ctx, `${waiting.name} en espera`, waiting.x, waiting.y + 26 * unit,
          COLORS.yellow, unit, 11, true);
      }
      return count;
    }

    // Regla de distancia y credito del mapa, en coordenadas de pantalla.
    function drawOverlay(ctx, ratio) {
      ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
      const meters = [5000, 2000, 1000, 500, 200, 100, 50]
        .find((value) => value * view.scale <= 150) || 50;
      const x = 14;
      const y = height() - 16;
      const end = x + meters * view.scale;
      line(ctx, { x, y }, { x: end, y }, COLORS.text, 3);
      for (const px of [x, end]) {
        line(ctx, { x: px, y: y - 6 }, { x: px, y: y + 6 }, COLORS.text, 2);
      }
      label(ctx, meters >= 1000 ? `${meters / 1000} km` : `${meters} m`,
        (x + end) / 2, y - 12, COLORS.text, 1, 12, true);
      label(ctx, '© OpenStreetMap', width() - 62, y, COLORS.muted, 1, 11);
    }

    let visibleDevices = 0;

    function draw({ selected, coverage, show }) {
      chosen = selected;
      layers = show || layers;
      if (!sim.world || !width()) return;
      const ratio = window.devicePixelRatio || 1;
      const pixelWidth = Math.round(width() * ratio);
      const pixelHeight = Math.round(height() * ratio);
      if (canvas.width !== pixelWidth || canvas.height !== pixelHeight) {
        canvas.width = pixelWidth;
        canvas.height = pixelHeight;
        clamp();
      }
      const ctx = canvas.getContext('2d');
      drawBase(pixelWidth, pixelHeight, ratio);
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      ctx.drawImage(base, 0, 0);
      const scale = view.scale * ratio;
      ctx.setTransform(scale, 0, 0, scale, pixelWidth / 2 - view.x * scale,
        pixelHeight / 2 - view.y * scale);
      const unit = 1 / view.scale;
      const perKm = view.scale * 1000;
      const detail = perKm >= NEAR_DETAIL ? 2 : perKm >= MID_DETAIL ? 1 : 0;
      const box = bounds(60);

      if (coverage) drawCoverage(ctx, selected, unit, box, detail);
      drawLinks(ctx, selected, unit, box, detail);
      drawRadio(ctx, unit, box, detail);
      for (const node of sim.antennas) {
        if (!visible(node) || !inside(node, box)) continue;
        drawStation(ctx, node, unit, detail);
        if (node.id === selected) {
          circle(ctx, node.x, node.y, 24 * unit, null, COLORS.yellow, 3 * unit);
        }
      }
      for (const node of sim.servers) {
        if (visible(node) && inside(node, box)) {
          drawServer(ctx, node, unit, detail, node.id === selected);
        }
      }
      visibleDevices = drawDevices(ctx, selected, unit, bounds(0), detail);
      drawOverlay(ctx, ratio);
    }

    // Nodo bajo el puntero.
    function pick(sx, sy) {
      const point = toWorld(sx, sy);
      let best = null;
      let bestDistance = 20 / view.scale;
      for (const node of sim.nodes.values()) {
        // Solo se puede tocar lo que se ve.
        if (!visible(node) || (node.type === 'device' && node.state === 'idle' &&
            node.id !== chosen)) continue;
        let d = Math.hypot(node.x - point.x, node.y - point.y);
        // Un equipo cobrando tiene preferencia sobre las antenas.
        if (node.type === 'device') d *= 0.6;
        if (d < bestDistance) {
          best = node.id;
          bestDistance = d;
        }
      }
      return best;
    }

    // ------------------------------------------------ Raton, dedos y teclado

    const pointers = new Map();
    let moved = 0;
    const position = (event) => {
      const r = canvas.getBoundingClientRect();
      return { x: event.clientX - r.left, y: event.clientY - r.top };
    };

    canvas.addEventListener('pointerdown', (event) => {
      canvas.setPointerCapture(event.pointerId);
      pointers.set(event.pointerId, position(event));
      if (pointers.size === 1) moved = 0;
    });
    canvas.addEventListener('pointermove', (event) => {
      const previous = pointers.get(event.pointerId);
      if (!previous) return;
      const current = position(event);
      const others = [...pointers].filter(([id]) => id !== event.pointerId);
      if (others.length) {
        // Dos dedos: acercar o alejar.
        const [, other] = others[0];
        const before = Math.hypot(previous.x - other.x, previous.y - other.y);
        const after = Math.hypot(current.x - other.x, current.y - other.y);
        if (before > 10) {
          zoom(after / before, (current.x + other.x) / 2, (current.y + other.y) / 2);
        }
        moved += 100;
      } else {
        pan(current.x - previous.x, current.y - previous.y);
        moved += Math.hypot(current.x - previous.x, current.y - previous.y);
      }
      pointers.set(event.pointerId, current);
    });
    const release = (event) => {
      if (!pointers.delete(event.pointerId)) return;
      if (event.type === 'pointerup' && !pointers.size && moved < 6) {
        const { x, y } = position(event);
        onSelect(pick(x, y));
      }
    };
    canvas.addEventListener('pointerup', release);
    canvas.addEventListener('pointercancel', release);
    canvas.addEventListener('wheel', (event) => {
      event.preventDefault();
      const { x, y } = position(event);
      zoom(Math.exp(-event.deltaY * 0.0015), x, y);
    }, { passive: false });
    canvas.addEventListener('keydown', (event) => {
      const actions = {
        ArrowLeft: () => pan(80, 0), ArrowRight: () => pan(-80, 0),
        ArrowUp: () => pan(0, 80), ArrowDown: () => pan(0, -80),
        '+': () => zoom(1.4), '-': () => zoom(1 / 1.4),
      };
      if (actions[event.key]) {
        event.preventDefault();
        actions[event.key]();
      }
    });

    return {
      draw, pick, zoom, home, showAll, centerOn, view,
      visibleDevices: () => visibleDevices,
    };
  }

  window.PagoGotchiMap = { createMap, paintIcon };
})();
