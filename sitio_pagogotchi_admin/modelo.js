// Corre la simulacion de la red sin navegador y muestra cuantos cobros se
// entregan y en cuanto tiempo. Son 20 minutos simulados, promedio de tres
// corridas con semillas distintas. No usa Pey ni el servidor: el servidor es un
// sustituto que acepta todo.
//
//   node sitio_pagogotchi_admin/modelo.js [equipos] [ancho de banda en Hz] [canales] [actividad]
//   node sitio_pagogotchi_admin/modelo.js 600 500000 8 normal
const fs = require('fs');
const path = require('path');
const { Simulation } = require('./public/sim.js');

const [devices = '600', bandwidth = '500000', channels = '8', activity = 'normal'] =
  process.argv.slice(2);
const streets = JSON.parse(fs.readFileSync(
  path.join(__dirname, 'public', 'calles.json'), 'utf8'));

// Numeros al azar repetibles: con la misma semilla sale lo mismo.
function seeded(seed) {
  let state = seed | 0;
  return () => {
    state = state + 0x6D2B79F5 | 0;
    let t = Math.imul(state ^ state >>> 15, 1 | state);
    t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t;
    return ((t ^ t >>> 14) >>> 0) / 4294967296;
  };
}

const seen = new Set();
const backend = {
  request: async (payload) => {
    const id = `${payload.deviceId}:${payload.requestId}`;
    const duplicate = seen.has(id);
    seen.add(id);
    return { ok: true, duplicate, charge: { id: `C-${id}`, accountId: 'CTA-X' } };
  },
  pay: async () => {},
};

(async () => {
  const runs = [];
  for (const seed of [1, 2, 3]) {
    seen.clear();
    const sim = new Simulation({
      backend, random: seeded(seed),
      options: { bandwidth: Number(bandwidth), channels: Number(channels), activity },
    });
    sim.setStreets(streets);
    sim.setDevices(Array.from({ length: Number(devices) }, (_, i) => ({
      id: `PG-S${String(i).padStart(4, '0')}`, name: `E${i}`,
      accountId: 'CTA-X', canLink: false,
    })));
    for (let step = 0; step < 24000; step++) {  // 24000 pasos de 50 ms = 20 min
      sim.step(50);
      // Deja correr las respuestas del servidor (promesas) entre pasos.
      if (step % 4 === 0) await new Promise((resolve) => setImmediate(resolve));
    }
    const { requested, delivered, deliveryMs } = sim.stats;
    runs.push({
      requested, delivered: requested ? delivered / requested : 0,
      seconds: delivered ? deliveryMs / delivered / 1000 : 0,
    });
  }
  const mean = (key) => runs.reduce((sum, run) => sum + run[key], 0) / runs.length;
  console.log(`${devices} equipos, ${Number(bandwidth) / 1000} kHz, ${channels} canales, ` +
    `actividad ${activity}: entregados ${(mean('delivered') * 100).toFixed(0)} %, ` +
    `tiempo medio ${mean('seconds').toFixed(1)} s (${mean('requested').toFixed(0)} cobros)`);
})();
