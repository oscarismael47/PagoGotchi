// Motor de la simulacion de la red LoRa de PagoGotchi. No usa el DOM.
//
// Modelo: la solicitud avanza solo por los repetidores que la acercan a un
// gateway (cada antena conoce su distancia en saltos). La respuesta regresa por
// la misma ruta. Hay tiempo en el aire real (SF9, 125 kHz), canales, escucha
// antes de transmitir, choques, perdidas y reintentos. El alcance y la
// ubicacion de las antenas son supuestos.
(function (root) {
  'use strict';

  // Bytes de datos de cada mensaje, mas lo que agrega el protocolo v3: 12 de
  // cabecera, 5 del mensaje (tipo y referencia) y 8 de etiqueta de AES-CCM. Las
  // tramas de las placas miden 25 (sin datos) a 219 bytes (parte de resultado).
  // SOLICITUD, FALTAN, AVISO, CONFIRMA y CONSULTA salen de tramas medidas con las
  // placas; ERROR es un supuesto.
  const HEADER_BYTES = 25;
  const DATA_BYTES = {
    SOLICITUD: 32, FALTAN: 1, AVISO: 47, CONFIRMA: 0, CONSULTA: 26, ERROR: 8,
  };
  // Gotchi, la mascota (un pato blanco), sube de nivel con los cobros pagados de
  // su equipo: el nivel n se alcanza con GOTCHI_LEVELS[n - 1] cobros. No cambia de
  // forma; los umbrales son los del firmware (petLevel en pagogotchi_app/app.h).
  const GOTCHI_LEVELS = [0, 1, 3, 6, 10, 15, 21, 28, 36, 45];
  // Tipos de cobro: bytes de la respuesta y conducta del cliente (supuestos;
  // los 520 bytes del QR se midieron en las placas).
  const OPERATIONS = {
    QR: {
      label: 'con QR', bytes: 520, chance: 0.85, delay: [4000, 14000],
      showing: 'Mostrando QR', ready: 'QR completo', expired: 'QR sin pago',
    },
    TEL: {
      label: 'por teléfono', bytes: 40, chance: 0.75, delay: [6000, 25000],
      showing: 'Esperando que el cliente apruebe', ready: 'Solicitud enviada',
      expired: 'El cliente no aprobó',
    },
    ENLACE: {
      label: 'con enlace', bytes: 90, chance: 0.7, delay: [8000, 30000],
      showing: 'Mostrando el enlace', ready: 'Enlace completo',
      expired: 'Enlace sin pagar',
    },
  };
  // Cada parte lleva hasta 192 bytes del resultado mas 2 (numero y total).
  const PART_BYTES = 192;
  const PART_INDEX_BYTES = 2;

  const REQUEST_TIMEOUT_MS = 12000;
  const MAX_ATTEMPTS = 4;
  const WAIT_MS = 90000;           // espera del pago, acortada
  const QUERY_EVERY_MS = 25000;
  const RESULT_SHOWN_MS = 8000;
  const INTERNET_MS = 150;
  const LOG_SIZE = 40;
  // Separacion de las antenas, bloque que atiende cada gateway y cada servidor.
  const SPACING = 2000;
  const GATEWAY_BLOCK = 2;
  const SERVER_ZONE = { width: 7400, height: 8500 };
  const MIN_STREET_POINTS = 8;
  // Tiempo medio entre cobros de cada equipo.
  const ACTIVITY = { baja: 900000, normal: 420000, alta: 180000 };
  // Los equipos de ejemplo empiezan cerca del centro (metros desde el centro).
  const HOME = {
    'PG-0001': [-300, -200], 'PG-0002': [900, -700], 'PG-0003': [-1500, 500],
    'PG-0004': [1500, 900], 'PG-0005': [200, 1400], 'PG-0006': [-800, -1300],
  };

  const REJECTIONS = {
    SIN_CUENTA: 'Sin cuenta enlazada',
    CUENTA_NO_ACTIVA: 'La cuenta aún no está activa',
    EQUIPO_DESCONOCIDO: 'Equipo no registrado',
    MONTO_INVALIDO: 'Monto inválido',
    ENLACE_SOLO_PRINCIPAL: 'El enlace solo cobra a la cuenta principal',
    TELEFONO_INVALIDO: 'Teléfono inválido',
  };

  function airtimeMs(bytes, bandwidth = 125000) {
    const sf = 9;
    const symbol = (2 ** sf) / bandwidth * 1000;
    const payload = 8 + Math.max(
      Math.ceil((8 * bytes - 4 * sf + 28 + 16) / (4 * sf)) * 5, 0);
    return (8 + 4.25 + payload) * symbol;
  }

  const distance = (a, b) => Math.hypot(a.x - b.x, a.y - b.y);

  // Convierte el archivo de calles en puntos con sus vecinos.
  function buildStreets({ nodos, tramos }) {
    const points = nodos.map(([x, y]) => ({ x, y, next: [] }));
    for (const [a, b] of tramos) {
      points[a].next.push(points[b]);
      points[b].next.push(points[a]);
    }
    return points;
  }

  function hash(value) {
    let result = 2166136261;
    for (let i = 0; i < value.length; i++) {
      result = Math.imul(result ^ value.charCodeAt(i), 16777619) >>> 0;
    }
    return result;
  }

  function nearest(items, x, y) {
    let best = null;
    let bestDistance = Infinity;
    for (const item of items) {
      const d = (item.x - x) ** 2 + (item.y - y) ** 2;
      if (d < bestDistance) {
        best = item;
        bestDistance = d;
      }
    }
    return best;
  }

  function zoneName(point, world) {
    const dx = point.x - world.width / 2;
    const dy = point.y - world.height / 2;
    if (Math.hypot(dx, dy) < 3000) return 'Centro';
    if (Math.abs(dx) > Math.abs(dy)) return dx > 0 ? 'Oriente' : 'Poniente';
    return dy > 0 ? 'Sur' : 'Norte';
  }

  // Propone antenas, gateways y servidores sobre las calles de la ciudad.
  function planNetwork(streets, world, range) {
    const cells = new Map();
    for (const point of streets) {
      const column = Math.floor(point.x / SPACING);
      const row = Math.floor(point.y / SPACING);
      const key = `${column},${row}`;
      if (!cells.has(key)) cells.set(key, { column, row, points: [] });
      cells.get(key).points.push(point);
    }
    const antennas = [...cells.values()]
      .filter((cell) => cell.points.length >= MIN_STREET_POINTS)
      .sort((a, b) => a.row - b.row || a.column - b.column)
      .map((cell) => {
        const spot = nearest(cell.points, (cell.column + 0.5) * SPACING,
          (cell.row + 0.5) * SPACING);
        return { x: spot.x, y: spot.y, column: cell.column, row: cell.row };
      });

    const blocks = new Map();
    for (const antenna of antennas) {
      const key = `${Math.floor(antenna.column / GATEWAY_BLOCK)},` +
        `${Math.floor(antenna.row / GATEWAY_BLOCK)}`;
      if (!blocks.has(key)) blocks.set(key, []);
      blocks.get(key).push(antenna);
    }
    for (const group of blocks.values()) {
      const center = (axis) => group.reduce((sum, a) => sum + a[axis], 0) / group.length;
      nearest(group, center('x'), center('y')).gateway = true;
    }
    // Ninguna antena debe quedar a mas de dos saltos de un gateway.
    for (;;) {
      const hops = new Map(antennas.filter((a) => a.gateway).map((a) => [a, 0]));
      const queue = [...hops.keys()];
      while (queue.length) {
        const current = queue.shift();
        for (const other of antennas) {
          if (!hops.has(other) && distance(current, other) <= range) {
            hops.set(other, hops.get(current) + 1);
            queue.push(other);
          }
        }
      }
      const far = antennas.find((a) => !hops.has(a)) ||
        antennas.find((a) => hops.get(a) > 2);
      if (!far) break;
      far.gateway = true;
    }

    const zones = new Map();
    for (const antenna of antennas.filter((a) => a.gateway)) {
      const key = `${Math.floor(antenna.x / SERVER_ZONE.width)},` +
        `${Math.floor(antenna.y / SERVER_ZONE.height)}`;
      if (!zones.has(key)) zones.set(key, []);
      zones.get(key).push(antenna);
    }
    const nodes = [];
    const number = { gateway: 0, repeater: 0 };
    for (const antenna of antennas) {
      const type = antenna.gateway ? 'gateway' : 'repeater';
      const count = String(++number[type]).padStart(2, '0');
      antenna.node = {
        id: `${antenna.gateway ? 'GW' : 'R'}-${count}`, type,
        name: `${antenna.gateway ? 'Gateway' : 'Repetidor'} ${count} ` +
          `(${zoneName(antenna, world)})`,
        x: antenna.x, y: antenna.y,
      };
      nodes.push(antenna.node);
    }
    [...zones.values()].forEach((group, index) => {
      const mean = (axis) => group.reduce((sum, a) => sum + a[axis], 0) / group.length;
      const server = {
        id: `SRV-${index + 1}`, type: 'server', x: mean('x') + 450, y: mean('y') + 450,
      };
      server.name = `Servidor ${index + 1} (${zoneName(server, world)})`;
      for (const antenna of group) antenna.node.serverId = server.id;
      nodes.push(server);
    });
    return nodes;
  }

  class Simulation {
    constructor({ backend, random = Math.random, options = {} }) {
      this.backend = backend;
      this.random = random;
      this.options = {
        // Supuestos: entre antenas altas y hasta un PagoGotchi en la mano.
        range: 3000, handheldRange: 1500, loss: 0.03, maxHops: 4,
        autoCharges: true, activity: 'normal', channels: 8,
        bandwidth: 500000,
        ...options,
      };
      this.time = 0;
      this.nodes = new Map();
      this.deviceList = [];
      this.antennas = [];
      this.servers = [];
      this.grid = new Map();
      this.world = null;
      this.streets = [];
      this.transmissions = [];
      this.queued = new Set();
      this.effects = [];
      this.timers = [];
      this.sessions = new Map();
      this.serverLog = [];
      this.packetCounter = 0;
      this.stale = true;  // hay que recalcular los saltos
      this.stats = {
        requested: 0, delivered: 0, paid: 0, failed: 0, rejected: 0,
        frames: 0, collisions: 0, duplicates: 0, deliveryMs: 0,
        kinds: { QR: 0, TEL: 0, ENLACE: 0 },
      };
    }

    setStreets(data) {
      this.world = {
        width: data.tamano[0], height: data.tamano[1],
        lat: data.centro[0], lon: data.centro[1],
      };
      this.streets = buildStreets(data);
      for (const spot of planNetwork(this.streets, this.world, this.options.range)) {
        const node = this.newNode(spot);
        this.nodes.set(node.id, node);
        if (node.type === 'server') {
          this.servers.push(node);
          continue;
        }
        this.antennas.push(node);
        const key = `${Math.floor(node.x / SPACING)},${Math.floor(node.y / SPACING)}`;
        if (!this.grid.has(key)) this.grid.set(key, []);
        this.grid.get(key).push(node);
      }
    }

    newNode(data) {
      return {
        on: true, queue: [], sending: null, seen: new Set(), log: [],
        counters: { sent: 0, received: 0, relayed: 0, collisions: 0 }, ...data,
      };
    }

    between(low, high) {
      return low + this.random() * (high - low);
    }

    devices() {
      return this.deviceList;
    }

    nextCharge() {
      return this.time + ACTIVITY[this.options.activity] * this.between(0.5, 1.5);
    }

    setOption(name, value) {
      this.options[name] = value;
      this.stale = true;
      if (name === 'activity') {
        for (const device of this.deviceList) {
          device.nextAuto = this.time + this.random() * ACTIVITY[value];
        }
      }
    }

    // Sincroniza los PagoGotchi con los equipos registrados en el servidor.
    setDevices(list) {
      if (!this.streets.length) return;
      const ids = new Set(list.map((item) => item.id));
      for (const device of this.deviceList) {
        if (!ids.has(device.id)) this.removeNode(device.id);
      }
      this.deviceList = list.map((item) => {
        let device = this.nodes.get(item.id);
        if (!device) {
          // El mismo ID aparece siempre en el mismo lugar.
          const home = HOME[item.id];
          const corner = home
            ? nearest(this.streets, this.world.width / 2 + home[0],
              this.world.height / 2 + home[1])
            : this.streets[hash(item.id) % this.streets.length];
          device = this.newNode({
            id: item.id, type: 'device', x: corner.x, y: corner.y,
            state: 'idle',
            charge: null, message: '', until: 0,
            nextAuto: this.time + this.random() * ACTIVITY[this.options.activity],
          });
          this.nodes.set(item.id, device);
        }
        device.name = item.name;
        device.accountId = item.accountId;
        device.canLink = Boolean(item.canLink);
        return device;
      });
    }

    removeNode(id) {
      const node = this.nodes.get(id);
      this.queued.delete(node);
      this.nodes.delete(id);
      this.transmissions = this.transmissions.filter((tx) => tx.from !== id);
    }

    toggle(id) {
      const node = this.nodes.get(id);
      if (!node || (node.type !== 'gateway' && node.type !== 'repeater')) return;
      node.on = !node.on;
      node.queue = [];
      node.sending = null;
      this.stale = true;
      this.transmissions = this.transmissions.filter((tx) => tx.from !== id);
      this.note(node, node.on ? 'Encendido' : 'Apagado');
    }

    note(node, text) {
      node.log.unshift({ time: this.time, text });
      node.log.length = Math.min(node.log.length, LOG_SIZE);
    }

    noteServer(server, text) {
      if (server) this.note(server, text);
      this.serverLog.unshift({
        time: this.time, text: server ? `${server.id}: ${text}` : text,
      });
      this.serverLog.length = Math.min(this.serverLog.length, LOG_SIZE);
    }

    after(delay, action) {
      this.timers.push({ at: this.time + delay, action });
    }

    // --------------------------------------------------------------- Radio

    rangeBetween(a, b) {
      return a.type === 'device' || b.type === 'device'
        ? this.options.handheldRange : this.options.range;
    }

    linked(a, b) {
      return a !== b && a.on && b.on && a.type !== 'server' && b.type !== 'server' &&
        distance(a, b) <= this.rangeBetween(a, b);
    }

    // Antenas encendidas a no mas de cierta distancia.
    antennasWithin(point, radius) {
      const found = [];
      const reach = Math.ceil(radius / SPACING);
      const column = Math.floor(point.x / SPACING);
      const row = Math.floor(point.y / SPACING);
      for (let x = column - reach; x <= column + reach; x++) {
        for (let y = row - reach; y <= row + reach; y++) {
          for (const node of this.grid.get(`${x},${y}`) || []) {
            if (node !== point && node.on && distance(point, node) <= radius) {
              found.push(node);
            }
          }
        }
      }
      return found;
    }

    // Saltos de cada antena hasta el gateway mas cercano.
    updateHops() {
      if (!this.stale) return;
      this.stale = false;
      const queue = [];
      for (const node of this.antennas) {
        node.hops = node.on && node.type === 'gateway' ? 0 : Infinity;
        if (node.hops === 0) queue.push(node);
      }
      while (queue.length) {
        const current = queue.shift();
        if (current.hops + 1 >= this.options.maxHops) continue;
        for (const other of this.antennasWithin(current, this.options.range)) {
          if (other.hops === Infinity) {
            other.hops = current.hops + 1;
            queue.push(other);
          }
        }
      }
    }

    // Antena que un equipo alcanza y que esta mas cerca de un gateway.
    bestAntenna(device) {
      this.updateHops();
      let best = null;
      for (const node of this.antennasWithin(device, this.options.handheldRange)) {
        if (node.hops !== Infinity && (!best || node.hops < best.hops ||
            (node.hops === best.hops &&
             distance(device, node) < distance(device, best)))) best = node;
      }
      return best;
    }

    routeToGateway(id) {
      const start = this.nodes.get(id);
      if (!start || !start.on || start.type === 'server') return null;
      this.updateHops();
      let current = start.type === 'device' ? this.bestAntenna(start) : start;
      if (!current || current.hops === Infinity) return null;
      const path = start === current ? [current.id] : [start.id, current.id];
      while (current.hops > 0) {
        current = this.antennasWithin(current, this.options.range)
          .find((node) => node.hops === current.hops - 1);
        path.push(current.id);
      }
      return path;
    }

    packet(type, src, dst, extra = {}) {
      const bytes = HEADER_BYTES + (extra.dataBytes ?? DATA_BYTES[type]);
      return {
        pid: ++this.packetCounter, type, src, dst, bytes,
        ttl: this.options.maxHops, path: [], route: null, channel: 0, ...extra,
      };
    }

    send(node, packet, delay = 0) {
      node.seen.add(packet.pid);
      this.enqueue(node, packet, delay);
    }

    enqueue(node, packet, delay) {
      node.queue.push({ packet, notBefore: this.time + delay });
      this.queued.add(node);
    }

    startTransmissions() {
      for (const node of this.queued) {
        if (!node.on || !node.queue.length) {
          this.queued.delete(node);
          continue;
        }
        if (node.sending || node.queue[0].notBefore > this.time) continue;
        const { channel, dst } = node.queue[0].packet;
        const busy = this.transmissions.some((tx) => tx.channel === channel &&
          this.linked(this.nodes.get(tx.from), node));
        if (busy) {
          node.queue[0].notBefore = this.time + this.between(100, 600);
          continue;
        }
        const { packet } = node.queue.shift();
        const reach = node.type === 'device'
          ? this.options.handheldRange : this.options.range;
        const receivers = new Set(
          this.antennasWithin(node, reach).map((other) => other.id));
        const target = this.nodes.get(dst);
        if (target && this.linked(node, target)) receivers.add(dst);
        const tx = {
          from: node.id, packet, channel, start: this.time,
          end: this.time + airtimeMs(packet.bytes, this.options.bandwidth),
          receivers, collided: new Set(),
        };
        for (const other of this.transmissions) {
          for (const id of receivers) {
            if (id === other.from) {
              tx.collided.add(id);  // el receptor esta transmitiendo
            } else if (other.channel === channel && other.receivers.has(id)) {
              tx.collided.add(id);
              other.collided.add(id);
            }
          }
          if (other.receivers.has(node.id)) other.collided.add(node.id);
        }
        node.sending = tx;
        node.counters.sent++;
        this.stats.frames++;
        this.transmissions.push(tx);
      }
    }

    // Quien necesita este paquete (para no contar choques sin importancia).
    interested(node, packet) {
      if (node.type === 'device') return packet.dst === node.id;
      if (packet.route) {
        return node.type === 'repeater' && !node.seen.has(packet.pid) &&
          packet.route.includes(node.id);
      }
      if (packet.dst !== 'SERVIDOR') return false;
      if (node.type === 'gateway') return true;
      this.updateHops();
      // Solo reenvian los repetidores que acercan el mensaje a un gateway.
      return !node.seen.has(packet.pid) && node.hops <= packet.gradient;
    }

    finishTransmissions() {
      const finished = this.transmissions.filter((tx) => tx.end <= this.time);
      if (!finished.length) return;
      this.transmissions = this.transmissions.filter((tx) => tx.end > this.time);
      for (const tx of finished) {
        const sender = this.nodes.get(tx.from);
        if (!sender) continue;
        sender.sending = null;
        for (const id of tx.receivers) {
          const node = this.nodes.get(id);
          if (!node || !this.linked(sender, node) ||
              !this.interested(node, tx.packet)) continue;
          if (tx.collided.has(id)) {
            node.counters.collisions++;
            this.stats.collisions++;
            this.effects.push({ kind: 'collision', at: id, time: this.time });
            this.note(node, `Choque: se perdió ${tx.packet.type}`);
            continue;
          }
          // Las antenas fijas van en alto; un PagoGotchi lejano falla mas.
          const mobile = sender.type === 'device' || node.type === 'device';
          // Al limite del alcance se pierde cerca de 1 de cada 3.
          const edge = distance(sender, node) / this.rangeBetween(sender, node);
          const loss = this.options.loss +
            (mobile ? Math.max(0, edge - 0.6) * 0.75 : 0);
          if (this.random() < loss) {
            this.effects.push({ kind: 'lost', at: id, time: this.time });
            continue;
          }
          this.receive(node, tx.packet, sender);
        }
      }
    }

    receive(node, packet, sender) {
      if (node.seen.has(packet.pid)) return;
      node.seen.add(packet.pid);
      if (node.seen.size > 500) node.seen.delete(node.seen.values().next().value);
      node.counters.received++;
      this.effects.push({
        kind: 'link', from: sender.id, to: node.id, type: packet.type, time: this.time,
      });
      if (node.type === 'device') {
        this.deviceReceive(node, packet);
      } else if (node.type === 'gateway') {
        this.note(node, `Recibió ${packet.type} de ${packet.src}, lo pasa al servidor`);
        this.after(INTERNET_MS, () => this.serverReceive(node.id, packet));
      } else if (packet.ttl > 1) {
        node.counters.relayed++;
        this.note(node, `Reenvia ${packet.type} ${packet.src} → ${packet.dst}`);
        const copy = {
          ...packet, ttl: packet.ttl - 1, path: [...packet.path, node.id],
          gradient: node.hops - 1,
        };
        this.enqueue(node, copy,
          packet.route ? this.between(50, 250) : this.between(50, 900));
      } else {
        this.note(node, `Límite de saltos: descarta ${packet.type}`);
      }
    }

    // ------------------------------------------------------------ PagoGotchi

    // Numero ficticio para las solicitudes por telefono.
    samplePhone() {
      return `477000${String(Math.floor(this.random() * 10000)).padStart(4, '0')}`;
    }

    charge(id, cents, kind = 'QR') {
      const device = this.nodes.get(id);
      if (!device || device.type !== 'device' ||
          device.state === 'requesting' || device.state === 'waiting') return false;
      const operation = OPERATIONS[kind];
      device.state = 'requesting';
      device.message = `Pidiendo cobro ${operation.label}`;
      device.charge = {
        requestId: Math.floor(this.random() * 0xFFFFFFFF), cents, attempt: 1,
        parts: new Set(), total: 0, id: null, started: this.time,
        lastProgress: this.time,
        channel: Math.floor(this.random() * this.options.channels),
        kind, phone: kind === 'TEL' ? this.samplePhone() : '',
      };
      this.stats.kinds[kind]++;
      this.stats.requested++;
      this.note(device,
        `Pide un cobro ${operation.label} de ${formatMoney(cents)}`);
      this.sendRequest(device);
      return true;
    }

    uplink(device, type, extra = {}) {
      const { requestId, cents, attempt, channel, kind, phone } = device.charge;
      const best = this.bestAntenna(device);
      // Cada reintento permite un camino un salto mas largo.
      const gradient = (best ? best.hops : this.options.maxHops) + attempt - 1;
      this.send(device, this.packet(type, device.id, 'SERVIDOR',
        { requestId, cents, attempt, channel, gradient, kind, phone, ...extra }));
    }

    sendRequest(device) {
      const charge = device.charge;
      if (charge.parts.size) {
        const missing = [];
        for (let seq = 0; seq < charge.total; seq++) {
          if (!charge.parts.has(seq)) missing.push(seq);
        }
        this.note(device, `Pide las partes que faltan (${missing.map((s) => s + 1)})`);
        this.uplink(device, 'FALTAN', { missing });
      } else {
        this.uplink(device, 'SOLICITUD');
      }
    }

    finish(device, state, message) {
      device.state = state;
      device.message = message;
      device.until = this.time + RESULT_SHOWN_MS;
      this.note(device, message);
    }

    deviceReceive(device, packet) {
      const charge = device.charge;
      if (!charge || packet.requestId !== charge.requestId) return;
      if (packet.type === 'PARTE' && device.state === 'requesting') {
        charge.parts.add(packet.seq);
        charge.total = packet.total;
        charge.id = packet.chargeId;
        charge.lastProgress = this.time;
        this.note(device, `Recibió la parte ${packet.seq + 1} de ${packet.total}`);
        if (charge.parts.size === packet.total) this.showResult(device);
      } else if (packet.type === 'ERROR' && device.state === 'requesting') {
        this.stats.rejected++;
        this.finish(device, 'failed', REJECTIONS[packet.code] || 'Cobro rechazado');
      } else if (packet.type === 'AVISO') {
        if (device.state === 'waiting' || device.state === 'requesting') {
          this.stats.paid++;
          this.finish(device, 'paid', `Pagado: ${formatMoney(charge.cents)}`);
        }
        if (device.state === 'paid') this.uplink(device, 'CONFIRMA');
      }
    }

    showResult(device) {
      const charge = device.charge;
      const operation = OPERATIONS[charge.kind];
      device.state = 'waiting';
      device.message = operation.showing;
      charge.nextQuery = this.time + QUERY_EVERY_MS;
      charge.expires = this.time + WAIT_MS;
      this.stats.delivered++;
      this.stats.deliveryMs += this.time - charge.started;
      this.note(device, `${operation.ready} en ` +
        `${((this.time - charge.started) / 1000).toFixed(1)} s`);
      if (this.random() < operation.chance) {
        this.after(this.between(...operation.delay),
          () => this.customerPays(device.id, charge));
      }
    }

    updateDevice(device) {
      const charge = device.charge;
      if (device.state === 'requesting') {
        if (this.time - charge.lastProgress < REQUEST_TIMEOUT_MS) return;
        if (charge.attempt >= MAX_ATTEMPTS) {
          this.stats.failed++;
          this.finish(device, 'failed', 'Sin respuesta de la red');
          return;
        }
        charge.attempt++;
        charge.lastProgress = this.time;
        this.note(device, `Reintento ${charge.attempt} de ${MAX_ATTEMPTS}`);
        this.sendRequest(device);
      } else if (device.state === 'waiting') {
        if (this.time >= charge.expires) {
          this.finish(device, 'failed', OPERATIONS[charge.kind].expired);
        } else if (this.time >= charge.nextQuery) {
          charge.nextQuery += QUERY_EVERY_MS;
          this.note(device, 'Consulta si ya se pagó');
          this.uplink(device, 'CONSULTA');
        }
      } else {
        if (device.state !== 'idle' && this.time >= device.until) {
          device.state = 'idle';
          device.message = '';
          device.nextAuto = this.nextCharge();
        }
        if (device.state === 'idle' && this.options.autoCharges &&
            this.time >= device.nextAuto) {
          // Los cobros automaticos esperan a que haya senal.
          if (this.bestAntenna(device)) {
            // El enlace solo se usa en puestos de la cuenta principal.
            const choice = this.random();
            const kind = device.canLink && choice < 0.2 ? 'ENLACE'
              : choice > 0.75 ? 'TEL' : 'QR';
            this.charge(device.id, Math.round(this.between(15, 450)) * 100, kind);
          } else {
            device.nextAuto = this.time + this.between(5000, 15000);
          }
        }
      }
    }

    // ------------------------------------------------------------ Servidor

    async serverReceive(gatewayId, packet) {
      const key = `${packet.src}:${packet.requestId}`;
      let session = this.sessions.get(key);
      if (!session) {
        session = {
          deviceId: packet.src, requestId: packet.requestId, handled: new Set(),
          routes: new Map(),
        };
        this.sessions.set(key, session);
        if (this.sessions.size > 2000) {
          this.sessions.delete(this.sessions.keys().next().value);
        }
      }
      // Ruta de regreso: los repetidores por los que llego.
      const route = { gatewayId, relays: [...packet.path], channel: packet.channel };
      session.routes.set(gatewayId, route);
      const server = this.nodes.get(this.nodes.get(gatewayId)?.serverId);
      if (server) server.counters.received++;
      // Un reintento es un paquete nuevo; el mismo paquete por otro gateway no.
      const repeated = session.handled.has(packet.pid);
      session.handled.add(packet.pid);
      if (repeated) {
        this.stats.duplicates++;
        this.noteServer(server,
          `${gatewayId} repite ${packet.type} de ${packet.src}: descartado`);
        // El servidor tambien lo recibe para comprobar que no cree otro cobro.
        if (packet.type !== 'SOLICITUD') return;
      } else {
        session.route = route;
      }

      if (packet.type === 'SOLICITUD') {
        let answer;
        try {
          answer = await this.backend.request({
            gatewayId, deviceId: packet.src, requestId: packet.requestId,
            cents: packet.cents, kind: packet.kind, phone: packet.phone,
          });
        } catch (error) {
          this.noteServer(server, `Falló la solicitud: ${error.message}`);
          return;
        }
        if (repeated) return;
        if (!answer.ok) {
          this.noteServer(server,
            `Rechaza a ${packet.src}: ${REJECTIONS[answer.error]}`);
          this.downlink(route, this.packet('ERROR', 'SERVIDOR', packet.src,
            { requestId: packet.requestId, code: answer.error }));
          return;
        }
        session.chargeId = answer.charge.id;
        session.kind = packet.kind;
        session.server = server;
        this.noteServer(server,
          `${answer.duplicate ? 'Reenvia' : 'Crea'} ${session.chargeId} ` +
          `para ${packet.src} (${answer.charge.accountId})`);
        this.sendParts(session, route);
      } else if (packet.type === 'FALTAN' && session.chargeId) {
        this.sendParts(session, route, packet.missing);
      } else if (packet.type === 'CONSULTA' && session.paid) {
        this.sendNotice(session, route);
      } else if (packet.type === 'CONFIRMA') {
        session.confirmed = true;
        this.noteServer(server, `${packet.src} confirma que recibió el aviso`);
      }
    }

    downlink(route, packet, delay = 0) {
      const gateway = this.nodes.get(route.gatewayId);
      if (!gateway || !gateway.on) return;
      packet.route = route.relays;
      packet.channel = route.channel;
      // Espera a que los repetidores terminen de pasar la solicitud.
      const settle = 4 * airtimeMs(70, this.options.bandwidth) + 200;
      this.send(gateway, packet, settle + delay);
    }

    sendParts(session, route, only = null) {
      const { bytes } = OPERATIONS[session.kind];
      const total = Math.ceil(bytes / PART_BYTES);
      const sequence = only || [...Array(total).keys()];
      // Deja tiempo a los repetidores antes de mandar la siguiente parte.
      const gap = airtimeMs(HEADER_BYTES + PART_INDEX_BYTES + PART_BYTES,
        this.options.bandwidth) * (1 + route.relays.length) + 300;
      sequence.forEach((seq, index) => {
        const size = Math.min(PART_BYTES, bytes - seq * PART_BYTES);
        this.downlink(route, this.packet('PARTE', 'SERVIDOR', session.deviceId, {
          requestId: session.requestId, chargeId: session.chargeId,
          seq, total, dataBytes: size + PART_INDEX_BYTES,
        }), index * gap);
      });
    }

    sendNotice(session, route) {
      this.downlink(route, this.packet('AVISO', 'SERVIDOR', session.deviceId,
        { requestId: session.requestId }));
    }

    async customerPays(deviceId, charge) {
      const session = this.sessions.get(`${deviceId}:${charge.requestId}`);
      if (!session || !session.chargeId || session.paying) return;
      session.paying = true;
      try {
        await this.backend.pay(session.chargeId);
      } catch (error) {
        session.paying = false;
        this.noteServer(session.server, `No se registró el pago: ${error.message}`);
        return;
      }
      session.paid = true;
      this.noteServer(session.server,
        `El proveedor de pagos avisa (simulado): ${session.chargeId} pagado`);
      this.sendNotice(session, session.route);
      // Sin confirmacion, repite el aviso por las rutas que se conocen.
      for (const delay of [8000, 18000]) {
        this.after(delay, () => {
          if (session.confirmed) return;
          this.noteServer(session.server,
            `Repite el aviso de ${session.chargeId}`);
          [...session.routes.values()].slice(-2).forEach((route, index) => {
            this.downlink(route, this.packet('AVISO', 'SERVIDOR', session.deviceId,
              { requestId: session.requestId }), index * 900);
          });
        });
      }
    }

    // --------------------------------------------------------------- Avance

    step(dt) {
      this.time += dt;
      const due = this.timers.filter((timer) => timer.at <= this.time);
      if (due.length) {
        this.timers = this.timers.filter((timer) => timer.at > this.time);
        due.forEach((timer) => timer.action());
      }
      this.finishTransmissions();
      for (const device of this.deviceList) this.updateDevice(device);
      this.startTransmissions();
      this.effects = this.effects.filter((effect) => this.time - effect.time < 900);
    }

    counts() {
      const count = (type) => this.antennas.filter((a) => a.type === type).length;
      return {
        devices: this.deviceList.length,
        active: this.deviceList.filter((d) => d.state !== 'idle').length,
        repeaters: count('repeater'), gateways: count('gateway'),
        servers: this.servers.length,
      };
    }
  }

  // Nivel (1 a 10) de un Gotchi segun sus cobros pagados, y cuantos faltan para
  // el siguiente (null en el nivel maximo).
  function gotchiLevel(paid) {
    let level = 1;
    GOTCHI_LEVELS.forEach((needed, index) => { if (paid >= needed) level = index + 1; });
    const next = level < GOTCHI_LEVELS.length ? GOTCHI_LEVELS[level] - paid : null;
    return { level, max: GOTCHI_LEVELS.length, next };
  }

  function formatMoney(cents) {
    return '$' + (cents / 100).toLocaleString('es-MX',
      { minimumFractionDigits: 2, maximumFractionDigits: 2 });
  }

  const api = {
    Simulation, airtimeMs, formatMoney, gotchiLevel, ACTIVITY, OPERATIONS,
  };
  if (typeof module !== 'undefined') module.exports = api;
  else root.PagoGotchiSim = api;
})(typeof window !== 'undefined' ? window : globalThis);
