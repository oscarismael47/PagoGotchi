// Interfaz del sitio: administracion y vista de la red. Los datos viven en el
// servidor del sitio (servidor.py) o, si no lo hay (el sitio publicado como
// archivos), en un respaldo dentro del navegador (respaldo.js).
(function () {
  'use strict';
  const { Simulation, formatMoney, gotchiLevel } = window.PagoGotchiSim;
  const $ = (selector) => document.querySelector(selector);

  const ACCOUNT_STATES = {
    PENDING: 'Pendiente', PROCESSING: 'En proceso', ACTIVE: 'Activa', ERROR: 'Rechazada',
  };
  const CHARGE_STATES = { PENDIENTE: 'Pendiente', PAGADO: 'Pagado', VENCIDO: 'Vencido' };
  const TYPES = { gateway: 'Gateway con internet', repeater: 'Repetidor fijo' };
  const ROWS = 100;  // filas visibles por tabla
  const KINDS = { QR: 'Código QR', TEL: 'Por teléfono', ENLACE: 'Enlace de pago' };

  let data = { accounts: [], devices: [], charges: [], totals: {}, population: 0 };
  let accounts = new Map();
  let map = null;
  let selected = null;
  let running = true;
  let panel = null;
  const drawn = {};

  // Crea un elemento. Los textos se insertan como texto, nunca como HTML.
  function el(tag, properties = {}, ...children) {
    const node = Object.assign(document.createElement(tag), properties);
    node.append(...children.filter((child) => child !== null && child !== undefined));
    return node;
  }

  function showMessage(text) {
    const box = $('#message');
    box.textContent = text;
    box.hidden = false;
    clearTimeout(showMessage.timer);
    showMessage.timer = setTimeout(() => { box.hidden = true; }, 5000);
  }

  // Respaldo en el navegador cuando no hay servidor del sitio.
  let local = null;

  async function chooseBackend() {
    try {
      const response = await fetch('api/estado', { cache: 'no-store' });
      const type = response.headers.get('content-type') || '';
      if (response.ok && type.includes('json')) return;
    } catch { /* sin servidor: archivos estaticos o abierto desde un archivo */ }
    local = new window.PagoGotchiLocal.LocalStore();
    $('#mode-tag').textContent = 'Demostración en tu navegador · no se guarda nada ni hay pagos reales';
    $('#local-note').hidden = false;
  }

  async function api(path, method = 'GET', body = undefined) {
    if (local) return local.handle(method, path, body || {});
    let response;
    try {
      response = await fetch(path, {
        method,
        headers: method === 'GET' ? {} : { 'Content-Type': 'application/json' },
        body: method === 'GET' ? undefined : JSON.stringify(body || {}),
      });
    } catch {
      throw new Error('Sin conexión con el servidor del sitio.');
    }
    const result = await response.json();
    if (!response.ok) throw new Error(result.error || 'Error del servidor.');
    return result;
  }

  const sim = new Simulation({
    backend: {
      request: (payload) => api('/api/gateway/solicitud', 'POST', payload),
      pay: (chargeId) => api('/api/sim/pago', 'POST', { chargeId }),
    },
  });

  // ----------------------------------------------------------------- Datos

  // Cobros pagados por equipo, para el nivel de su Gotchi.
  let paidByDevice = new Map();

  // "Nivel 3 de 10 · 4 cobros pagados" (y cuantos faltan para el siguiente).
  function gotchiText(deviceId, withNext = false) {
    const paid = paidByDevice.get(deviceId) || 0;
    const { level, max, next } = gotchiLevel(paid);
    const count = `${paid} ${paid === 1 ? 'cobro pagado' : 'cobros pagados'}`;
    const rest = withNext && next !== null
      ? ` · faltan ${next} para el nivel ${level + 1}` : '';
    return `Nivel ${level} de ${max} · ${count}${rest}`;
  }

  async function refresh() {
    try {
      data = await api('/api/estado');
    } catch (error) {
      showMessage(error.message);
      return;
    }
    accounts = new Map(data.accounts.map((account) => [account.id, account]));
    paidByDevice = new Map(data.devices.map((device) => [device.id, device.paid || 0]));
    sim.setDevices(data.devices);
    if (selected && !sim.nodes.has(selected)) select(null);
    redraw('accounts', [data.accounts, data.devices], renderAccounts);
    redraw('devices', [data.accounts, data.devices], renderDevices);
    redraw('charges', [data.charges, data.totals], renderCharges);
    redraw('picker', data.devices, renderPicker);
  }

  // Solo vuelve a pintar lo que cambio, para no cerrar listas abiertas.
  function redraw(key, source, render) {
    const signature = JSON.stringify(source);
    if (drawn[key] === signature) return;
    drawn[key] = signature;
    render();
  }

  async function change(path, method, body) {
    try {
      const result = await api(path, method, body);
      await refresh();
      return result;
    } catch (error) {
      showMessage(error.message);
      drawn.devices = null;  // regresa las listas a su valor guardado
      await refresh();
      return null;
    }
  }

  const accountById = (id) => accounts.get(id);

  function badge(status, labels) {
    return el('span', { className: `badge ${status}` }, labels[status]);
  }

  function button(text, action, className = 'secondary') {
    return el('button', { type: 'button', className, onclick: action }, text);
  }

  function emptyRow(columns, text) {
    return el('tr', {}, el('td', { colSpan: columns }, text));
  }

  // Filtra por el texto del buscador y limita las filas.
  function filtered(search, items, text) {
    const query = $(`#${search}-search`).value.trim().toLowerCase();
    const found = query
      ? items.filter((item) => text(item).toLowerCase().includes(query)) : items;
    $(`#${search}-count`).textContent = found.length > ROWS
      ? `Se muestran ${ROWS} de ${found.length}` : `${found.length} en la lista`;
    return found.slice(0, ROWS);
  }

  function renderAccounts() {
    const linked = new Map();
    for (const device of data.devices) {
      if (!linked.has(device.accountId)) linked.set(device.accountId, []);
      linked.get(device.accountId).push(device.name);
    }
    // La cuenta principal sigue activa, pero no se lista en esta tabla.
    const rows = filtered('account', data.accounts.filter((account) => !account.principal),
      (account) => `${account.id} ${account.alias}`).map((account) => {
      const path = `/api/cuentas/${account.id}`;
      const actions = el('div', { className: 'actions' });
      if (account.status !== 'ACTIVE') {
        actions.append(button('Aprobar',
          () => change(`${path}/estado`, 'POST', { status: 'ACTIVE' })));
      }
      if (account.status !== 'ERROR') {
        actions.append(button('Rechazar',
          () => change(`${path}/estado`, 'POST', { status: 'ERROR' })));
      }
      actions.append(button('Eliminar', () => {
        if (confirm(`¿Eliminar la cuenta ${account.alias}?`)) change(path, 'DELETE');
      }, 'danger'));
      return el('tr', {},
        el('td', {}, el('code', {}, account.id)),
        el('td', {}, account.alias, el('small', {}, account.name),
          account.principal ? el('small', {},
            'Cuenta principal: la única que cobra con enlace') : null),
        el('td', {}, el('code', {}, `•••• ${account.clabeLast4}`),
          el('small', {}, account.entity === 'BUSINESS' ? 'Empresa' : 'Persona física')),
        el('td', {}, badge(account.status, ACCOUNT_STATES)),
        el('td', {}, linked.get(account.id)?.join(', ') || 'Ninguno'),
        el('td', {}, actions));
    });
    $('#accounts').replaceChildren(...(rows.length ? rows
      : [emptyRow(6, 'No hay cuentas que mostrar.')]));
  }

  const accountText = (account) =>
    `${account.alias} (${account.id}) · ${ACCOUNT_STATES[account.status]}`;

  // La lista completa se carga hasta que se abre, para no crear miles de opciones.
  function accountSelect(device) {
    const current = accountById(device.accountId);
    const list = el('select', { ariaLabel: `Cuenta de ${device.name}` },
      el('option', { value: '' }, 'Sin cuenta'),
      current ? el('option', { value: current.id }, accountText(current)) : null);
    list.value = device.accountId || '';
    let loaded = false;
    const load = () => {
      if (loaded) return;
      loaded = true;
      const value = list.value;
      list.replaceChildren(el('option', { value: '' }, 'Sin cuenta'),
        ...data.accounts.map((account) =>
          el('option', { value: account.id }, accountText(account))));
      list.value = value;
    };
    list.onfocus = load;
    list.onpointerdown = load;
    list.onchange = () => change(`/api/equipos/${device.id}/cuenta`, 'POST',
      { accountId: list.value || null });
    return list;
  }

  function renderDevices() {
    const rows = filtered('device', data.devices, (device) =>
      `${device.id} ${device.name} ${device.accountId || 'sin cuenta'} ` +
      `${accountById(device.accountId)?.alias || ''}`).map((device) => el('tr', {},
      el('td', {}, el('code', {}, device.id)),
      el('td', {}, device.name),
      el('td', {}, accountSelect(device)),
      el('td', {}, gotchiText(device.id)),
      el('td', {}, el('div', { className: 'actions' },
        button('Ver en el mapa', () => { location.hash = `red/${device.id}`; }),
        button('Eliminar', () => {
          if (confirm(`¿Eliminar el equipo ${device.name}?`)) {
            change(`/api/equipos/${device.id}`, 'DELETE');
          }
        }, 'danger')))));
    $('#devices').replaceChildren(...(rows.length ? rows
      : [emptyRow(5, 'No hay equipos que mostrar.')]));
  }

  function renderCharges() {
    const card = (title, cents, detail) => el('div', {}, title,
      el('strong', {}, formatMoney(cents)), el('small', {}, detail));
    const paid = Object.entries(data.totals);
    const count = paid.reduce((sum, [, total]) => sum + total.count, 0);
    const cents = paid.reduce((sum, [, total]) => sum + total.cents, 0);
    const plural = (n) => `${n} ${n === 1 ? 'cobro pagado' : 'cobros pagados'}`;
    $('#totals').replaceChildren(
      card('Toda la red', cents, `${plural(count)} · ${paid.length} cuentas`),
      ...paid.sort((a, b) => b[1].cents - a[1].cents).slice(0, 11)
        .map(([id, total]) => card(accountById(id)?.alias || id, total.cents,
          `${plural(total.count)} · ${id}`)));
    const rows = data.charges.map((charge) => el('tr', {},
      el('td', {}, new Date(charge.created * 1000).toLocaleTimeString('es-MX')),
      el('td', {}, el('code', {}, charge.id)),
      el('td', {}, KINDS[charge.kind],
        charge.phone ? el('small', {}, `••• ${charge.phone}`) : null),
      el('td', {}, charge.deviceId),
      el('td', {}, accountById(charge.accountId)?.alias || charge.accountId),
      el('td', {}, formatMoney(charge.cents)),
      el('td', {}, badge(charge.status, CHARGE_STATES)),
      el('td', {}, charge.gatewayId),
      el('td', {}, String(charge.duplicates))));
    $('#charges').replaceChildren(...(rows.length ? rows
      : [emptyRow(9, 'Aún no hay cobros. La simulación los crea desde la pestaña Red.')]));
  }

  // ------------------------------------------------------------- Panel lateral

  function renderPicker() {
    $('#node-list').replaceChildren(...[...sim.nodes.values()].map(
      (node) => el('option', { value: node.id }, node.name)));
  }

  function select(id) {
    selected = id || null;
    $('#picker').value = selected || '';
    buildPanel();
  }

  // Elige un nodo y lleva el mapa hasta el.
  function show(id) {
    select(id);
    map.centerOn(sim.nodes.get(id));
  }

  // Busca por ID exacto o por nombre.
  function find(query) {
    const wanted = query.trim().toLowerCase();
    if (!wanted) return null;
    const nodes = [...sim.nodes.values()];
    return nodes.find((node) => node.id.toLowerCase() === wanted) ||
      nodes.find((node) => node.name.toLowerCase().includes(wanted));
  }

  const seconds = (ms) => {
    const total = Math.floor(ms / 1000);
    return `${Math.floor(total / 60)}:${String(total % 60).padStart(2, '0')}`;
  };

  // Dibujo parecido a un QR a partir del ID. No se puede escanear.
  function drawFakeQr(canvas, text) {
    const size = 29;
    canvas.width = canvas.height = size;
    const ctx = canvas.getContext('2d');
    ctx.clearRect(0, 0, size, size);
    ctx.fillStyle = '#000';
    let seed = [...text].reduce((h, c) => (h * 31 + c.charCodeAt(0)) >>> 0, 7);
    for (let y = 0; y < size; y++) {
      for (let x = 0; x < size; x++) {
        seed = (seed * 1664525 + 1013904223) >>> 0;
        if (seed >>> 31) ctx.fillRect(x, y, 1, 1);
      }
    }
    for (const [x, y] of [[0, 0], [size - 7, 0], [0, size - 7]]) {
      ctx.fillStyle = '#fff';
      ctx.fillRect(x - 1, y - 1, 9, 9);
      ctx.fillStyle = '#000';
      ctx.fillRect(x, y, 7, 7);
      ctx.fillStyle = '#fff';
      ctx.fillRect(x + 1, y + 1, 5, 5);
      ctx.fillStyle = '#000';
      ctx.fillRect(x + 2, y + 2, 3, 3);
    }
  }

  // El panel se arma una vez por seleccion; despues solo cambian los textos.
  function buildPanel() {
    const node = selected && sim.nodes.get(selected);
    const box = $('#panel');
    panel = { fields: [], log: el('ul', { className: 'log' }), logKey: '' };
    const list = el('dl');
    const field = (title, read) => {
      const value = el('dd');
      list.append(el('dt', {}, title), value);
      panel.fields.push({ value, read });
    };
    const content = [];

    if (node?.type === 'device') {
      const account = () => accountById(node.accountId);
      content.push(el('h3', { className: 'with-pet' },
        el('img', { src: 'gotchi/espera.png', alt: 'Gotchi, el pato blanco' }),
        `PagoGotchi ${node.name}`));
      field('ID', () => node.id);
      field('Gotchi', () => gotchiText(node.id, true));
      field('Cuenta', () => (account()
        ? `${account().alias} · ${ACCOUNT_STATES[account().status]}` : 'Sin enlazar'));
      field('ID de cuenta', () => account()?.id || '—');
      field('Está', () => node.message || 'En espera (no se ve en el mapa)');
      field('Ruta', () => {
        const route = sim.routeToGateway(node.id);
        return route ? route.join(' → ') : 'Sin cobertura';
      });
      field('Cobro', () => (node.charge
        ? `${formatMoney(node.charge.cents)} · ${KINDS[node.charge.kind]}` : '—'));
      field('Paquetes', () =>
        `${node.counters.sent} enviados · ${node.counters.received} recibidos`);
      const qr = el('canvas');
      const qrText = el('small');
      const qrBox = el('div', { className: 'qr', hidden: true }, qr, qrText);
      const sent = el('p', { className: 'note', hidden: true });
      panel.update = () => {
        const waiting = node.state === 'waiting';
        const byPhone = waiting && node.charge.kind === 'TEL';
        qrBox.hidden = !waiting || byPhone;
        sent.hidden = !byPhone;
        if (byPhone) {
          sent.textContent = 'Solicitud simulada enviada al celular ••• ' +
            `${node.charge.phone.slice(-4)}. El cliente debe aprobarla.`;
        } else if (waiting && panel.qrId !== node.charge.id) {
          panel.qrId = node.charge.id;
          drawFakeQr(qr, node.charge.id);
          qrText.textContent = `${node.charge.kind === 'QR'
            ? 'QR simulado' : 'Enlace de pago simulado'} · ${node.charge.id}`;
        }
      };
      content.push(list, el('div', { className: 'row' },
        button('Centrar', () => map.centerOn(node))), sent, qrBox);
      panel.entries = () => node.log;
    } else if (node?.type === 'server') {
      content.push(el('h3', {}, node.name));
      const gateways = () => sim.antennas.filter((a) => a.serverId === node.id);
      field('ID', () => node.id);
      field('Gateways', () => gateways().map((a) => a.id).join(', '));
      field('Gateways encendidos', () =>
        `${gateways().filter((a) => a.on).length} de ${gateways().length}`);
      field('Mensajes recibidos', () => String(node.counters.received));
      content.push(el('p', { className: 'note' },
        'Atiende los gateways de su zona y consulta las cuentas en el servidor ' +
        'central. El proveedor de pagos está simulado.'), list,
        el('div', { className: 'row' },
          button('Centrar', () => map.centerOn(node))));
      panel.entries = () => node.log;
    } else if (node) {
      content.push(el('h3', {}, node.name));
      field('ID', () => node.id);
      field('Tipo', () => TYPES[node.type]);
      field('Estado', () => (!node.on ? 'Apagado'
        : node.sending ? `Transmitiendo ${node.sending.packet.type}` : 'Escuchando'));
      field('Saltos al gateway', () => {
        sim.updateHops();
        return node.hops === Infinity ? 'Sin camino' : String(node.hops);
      });
      field('En cola', () => `${node.queue.length} mensajes`);
      field('Antenas vecinas', () => sim.antennasWithin(node, sim.options.range)
        .map((other) => other.id).join(', ') || 'Ninguna');
      field('Recibidos', () => String(node.counters.received));
      field('Transmitidos', () => String(node.counters.sent));
      field('Choques', () => String(node.counters.collisions));
      const power = button('', () => sim.toggle(node.id));
      panel.update = () => { power.textContent = node.on ? 'Apagar' : 'Encender'; };
      content.push(list, el('div', { className: 'row' }, power,
        button('Centrar', () => map.centerOn(node))));
      panel.entries = () => node.log;
    } else {
      content.push(el('h3', {}, 'Toda la red'));
      content.push(el('p', { className: 'note' },
        'Los PagoGotchi aparecen mientras hacen un cobro. Mueve y acerca el mapa, ' +
        'y toca cualquier equipo, antena o servidor para ver qué hace.'));
      const counts = () => sim.counts();
      field('PagoGotchi', () => String(counts().devices));
      field('Repetidores', () => String(counts().repeaters));
      field('Gateways', () => String(counts().gateways));
      field('Servidores', () => String(counts().servers));
      field('Cuentas activas', () =>
        String(data.accounts.filter((a) => a.status === 'ACTIVE').length));
      content.push(list);
      panel.entries = () => sim.serverLog;
    }
    content.push(panel.log);
    box.replaceChildren(...content);
    updatePanel();
  }

  function updatePanel() {
    if (!panel) return;
    for (const { value, read } of panel.fields) value.textContent = read();
    panel.update?.();
    const entries = panel.entries();
    const key = `${entries.length}:${entries[0]?.time}:${entries[0]?.text}`;
    if (key !== panel.logKey) {
      panel.logKey = key;
      panel.log.replaceChildren(...entries.map((entry) =>
        el('li', {}, el('time', {}, seconds(entry.time)), entry.text)));
    }
  }

  const statFields = [
    ['Cobrando ahora', () => {
      const { active, devices } = sim.counts();
      return `${active} de ${devices}`;
    }],
    ['PagoGotchi a la vista', () => String(map?.visibleDevices() ?? 0)],
    ['QR · teléfono · enlace', (s) =>
      `${s.kinds.QR} · ${s.kinds.TEL} · ${s.kinds.ENLACE}`],
    ['Cobros entregados', (s) => (s.requested
      ? `${s.delivered} de ${s.requested}` : '0')],
    ['Pagos avisados', (s) => String(s.paid)],
    ['Tiempo medio de entrega', (s) => (s.delivered
      ? `${(s.deliveryMs / s.delivered / 1000).toFixed(1)} s` : '—')],
    ['Rechazados · sin respuesta', (s) => `${s.rejected} · ${s.failed}`],
    ['Choques de radio', (s) => String(s.collisions)],
  ].map(([title, read]) => {
    const value = el('dd');
    $('#stats').append(el('div', {}, el('dt', {}, title), value));
    return { value, read };
  });

  function updateStats() {
    for (const { value, read } of statFields) value.textContent = read(sim.stats);
  }

  // Casillas que eligen que tipos de nodo se ven en el mapa.
  const layerBoxes = [...document.querySelectorAll('[data-layer]')];
  const layers = () => Object.fromEntries(
    layerBoxes.map((box) => [box.dataset.layer, box.checked]));
  for (const canvas of document.querySelectorAll('[data-icon]')) {
    window.PagoGotchiMap.paintIcon(canvas, canvas.dataset.icon);
  }

  // ------------------------------------------------------------- Navegacion

  function route() {
    const [tab, id] = location.hash.slice(1).split('/');
    const current = ['red', 'cuentas', 'equipos', 'cobros', 'preguntas'].includes(tab) ? tab : 'red';
    for (const view of document.querySelectorAll('[data-view]')) {
      view.hidden = view.dataset.view !== current;
    }
    for (const link of document.querySelectorAll('[data-tab]')) {
      if (link.dataset.tab === current) link.setAttribute('aria-current', 'page');
      else link.removeAttribute('aria-current');
    }
    if (id && sim.nodes.has(id)) show(id);
  }

  // ---------------------------------------------------------------- Eventos

  $('#play').onclick = () => {
    running = !running;
    $('#play').textContent = running ? 'Pausar' : 'Continuar';
  };
  $('#auto').onchange = (event) => { sim.options.autoCharges = event.target.checked; };
  for (const [slider, option] of [['range', 'range'], ['handheld', 'handheldRange']]) {
    $(`#${slider}`).oninput = (event) => {
      const km = Number(event.target.value);
      sim.setOption(option, km * 1000);
      $(`#${slider}-value`).textContent = `${km.toFixed(1)} km`;
    };
    // El navegador puede conservar el valor al recargar.
    $(`#${slider}`).dispatchEvent(new Event('input'));
  }
  $('#loss').oninput = (event) => {
    sim.options.loss = Number(event.target.value) / 100;
    $('#loss-value').textContent = `${event.target.value}%`;
  };
  $('#bandwidth').onchange = (event) => {
    sim.options.bandwidth = Number(event.target.value);
  };
  $('#channels').onchange = (event) => {
    sim.options.channels = Number(event.target.value);
  };
  $('#activity').onchange = (event) => sim.setOption('activity', event.target.value);
  $('#population').onchange = (event) => change('/api/demo/poblacion', 'POST',
    { devices: Number(event.target.value) });
  $('#picker').onchange = (event) => {
    const node = find(event.target.value);
    if (node) show(node.id);
    else if (event.target.value) showMessage('No hay un nodo con ese ID o nombre.');
    else select(null);
  };
  $('#zoom-in').onclick = () => map.zoom(1.5);
  $('#zoom-out').onclick = () => map.zoom(1 / 1.5);
  $('#zoom-home').onclick = () => map.home();
  $('#zoom-all').onclick = () => map.showAll();
  $('#account-search').oninput = () => renderAccounts();
  $('#device-search').oninput = () => renderDevices();

  $('#sample-clabe').onclick = () => {
    // El codigo de banco 000 no existe: es una CLABE ficticia.
    let digits = '000';
    while (digits.length < 17) digits += Math.floor(Math.random() * 10);
    const total = [...digits].reduce(
      (sum, d, i) => sum + (Number(d) * [3, 7, 1][i % 3]) % 10, 0);
    $('#account-form').elements.clabe.value = digits + ((10 - total % 10) % 10);
  };

  for (const [form, path, done] of [
    ['#account-form', '/api/cuentas', (r) => `Cuenta registrada con el ID ${r.id}.`],
    ['#device-form', '/api/equipos', (r) => `PagoGotchi agregado con el ID ${r.id}.`],
  ]) {
    $(form).onsubmit = async (event) => {
      event.preventDefault();
      const target = event.target;
      const result = await change(path, 'POST', Object.fromEntries(new FormData(target)));
      if (result) {
        target.reset();
        showMessage(done(result));
      }
    };
  }

  // ---------------------------------------------------------------- Inicio

  let previous = performance.now();
  let pending = 0;
  let lastPanel = 0;
  function frame(now) {
    // Limita el salto al volver de una pestana en segundo plano.
    const elapsed = Math.min(now - previous, 100);
    previous = now;
    if (running) pending += elapsed * Number($('#speed').value);
    while (pending >= 50) {
      sim.step(50);
      pending -= 50;
    }
    map.draw({ selected, coverage: $('#coverage').checked, show: layers() });
    if (now - lastPanel > 200) {
      lastPanel = now;
      updatePanel();
      updateStats();
    }
    requestAnimationFrame(frame);
  }

  async function loadStreets() {
    const response = await fetch('calles.json');
    if (!response.ok) throw new Error('No se pudo leer el mapa de calles.');
    sim.setStreets(await response.json());
  }

  // El navegador puede conservar las opciones al recargar la pagina.
  function applyControls() {
    for (const id of ['auto', 'loss', 'bandwidth', 'channels', 'activity']) {
      const control = $(`#${id}`);
      control.dispatchEvent(new Event(control.type === 'range' ? 'input' : 'change'));
    }
  }

  window.addEventListener('hashchange', route);
  chooseBackend().then(loadStreets).then(async () => {
    map = window.PagoGotchiMap.createMap($('#map'), sim, select);
    map.home();
    applyControls();
    await refresh();
    // La lista muestra la cantidad guardada en el servidor.
    const choices = [...$('#population').options].map((o) => Number(o.value));
    $('#population').value = String(choices.reduce((best, value) =>
      (Math.abs(value - data.population) < Math.abs(best - data.population)
        ? value : best)));
    buildPanel();
    route();
    requestAnimationFrame(frame);
    setInterval(refresh, 3000);
  }).catch((error) => showMessage(error.message));
})();
