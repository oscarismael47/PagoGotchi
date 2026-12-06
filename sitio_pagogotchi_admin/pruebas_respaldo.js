// Pruebas del respaldo en el navegador (public/respaldo.js), que debe portarse
// igual que servidor.py. Los numeros iniciales salen de correr el Store de
// Python con la poblacion por omision.
//
//   node --test sitio_pagogotchi_admin/pruebas_respaldo.js
const test = require('node:test');
const assert = require('node:assert/strict');
const { LocalStore, sampleClabe } = require('./public/respaldo.js');

let now = 1_800_000_000;
const fresh = () => new LocalStore(() => now);
const rejects = (action, message) => assert.throws(action, { message });
const SAMPLE = { alias: 'Negocio', name: 'Titular', entity: 'PERSON' };

test('los datos iniciales coinciden con los del servidor', () => {
  const snap = fresh().snapshot();
  assert.equal(snap.accounts.length, 473);
  assert.equal(snap.accounts.filter((a) => a.status === 'PENDING').length, 13);
  assert.equal(snap.devices.length, 606);
  assert.equal(snap.devices.filter((d) => d.accountId === null).length, 17);
  assert.equal(snap.devices.filter((d) => d.accountId === 'CTA-DEMO01').length, 31);
  assert.equal(snap.population, 600);
  assert.deepEqual(snap.devices.slice(0, 3).map((d) => [d.id, d.name, d.accountId]), [
    ['PG-0001', 'Tacos', 'CTA-DEMO01'], ['PG-0002', 'Fruta', 'CTA-DEMO02'],
    ['PG-0003', 'Jugos', 'CTA-DEMO03']]);
  assert.deepEqual(snap.accounts.slice(0, 5).map((a) => a.clabeLast4),
    ['0013', '0026', '0039', '0042', '0016']);
  assert.ok(snap.accounts.every((a) => !('clabe' in a)), 'la CLABE completa no sale');
});

test('cambiar la poblacion agrega y quita equipos y cuentas', () => {
  const store = fresh();
  assert.deepEqual(store.setPopulation({ devices: 100 }), { devices: 100 });
  let snap = store.snapshot();
  assert.equal(snap.devices.length, 106);
  assert.equal(snap.accounts.length, 83);
  assert.equal(snap.population, 100);
  store.setPopulation({ devices: 0 });
  snap = store.snapshot();
  assert.equal(snap.devices.length, 6);
  assert.equal(snap.accounts.length, 4);
  rejects(() => store.setPopulation({ devices: 1501 }), 'Elige de 0 a 1500 equipos simulados.');
  rejects(() => store.setPopulation({ devices: '10' }), 'Elige de 0 a 1500 equipos simulados.');
});

test('registrar cuentas revisa la CLABE, el RFC y el tipo', () => {
  const store = fresh();
  const clabe = sampleClabe(77);
  rejects(() => store.addAccount({ ...SAMPLE, clabe: '123' }), 'La CLABE debe tener 18 dígitos.');
  rejects(() => store.addAccount({ ...SAMPLE, clabe: clabe.slice(0, 17) + ((Number(clabe[17]) + 1) % 10) }),
    'La CLABE no es válida: revisa los dígitos.');
  rejects(() => store.addAccount({ ...SAMPLE, clabe, entity: 'OTRO' }), 'Elige persona física o empresa.');
  rejects(() => store.addAccount({ ...SAMPLE, clabe, taxId: 'abc' }), 'El RFC debe tener 12 o 13 caracteres.');
  rejects(() => store.addAccount({ ...SAMPLE, clabe, alias: '  ' }), 'Falta el nombre del negocio.');
  const { id } = store.addAccount({ ...SAMPLE, clabe: ` ${clabe.slice(0, 9)} ${clabe.slice(9)} ` });
  assert.match(id, /^CTA-[0-9A-F]{8}$/);
  assert.equal(store.snapshot().accounts.find((a) => a.id === id).status, 'PENDING');
  rejects(() => store.addAccount({ ...SAMPLE, clabe }), 'Esa CLABE ya está registrada.');
  assert.deepEqual(store.setAccountStatus(id, { status: 'ACTIVE' }), { id, status: 'ACTIVE' });
  rejects(() => store.setAccountStatus(id, { status: 'X' }), 'Estado de cuenta desconocido.');
  rejects(() => store.setAccountStatus('CTA-NO', { status: 'ACTIVE' }), 'La cuenta no existe.');
});

test('agregar, enlazar y eliminar equipos', () => {
  const store = fresh();
  rejects(() => store.addDevice({ name: 'A', id: 'x' }), 'El ID usa de 3 a 24 letras, numeros o guiones.');
  rejects(() => store.addDevice({ name: 'A', id: 'pg-0001' }), 'Ese ID ya existe.');
  rejects(() => store.addDevice({ name: 'x'.repeat(21) }), 'El nombre del equipo admite hasta 20 caracteres.');
  const { id } = store.addDevice({ name: 'Mio', id: 'pg-mio' });
  assert.equal(id, 'PG-MIO');
  assert.match(store.addDevice({ name: 'Otro' }).id, /^PG-[0-9A-F]{6}$/);
  assert.deepEqual(store.linkDevice(id, { accountId: 'CTA-DEMO02' }), { id, accountId: 'CTA-DEMO02' });
  rejects(() => store.linkDevice(id, { accountId: 'CTA-NO' }), 'La cuenta no existe.');
  rejects(() => store.linkDevice('PG-NO', { accountId: null }), 'El equipo no existe.');
  assert.deepEqual(store.linkDevice(id, {}), { id, accountId: null });
  assert.deepEqual(store.deleteDevice(id), { id });
  rejects(() => store.deleteDevice(id), 'El equipo no existe.');
});

test('las solicitudes de cobro se aceptan o se rechazan como en el servidor', () => {
  const store = fresh();
  const ask = (extra) => store.gatewayRequest({ gatewayId: 'GW-01', requestId: 1, cents: 5000, ...extra });
  assert.deepEqual(ask({ deviceId: 'PG-NO' }), { ok: false, error: 'EQUIPO_DESCONOCIDO' });
  assert.deepEqual(ask({ deviceId: 'PG-0006' }), { ok: false, error: 'SIN_CUENTA' });
  assert.deepEqual(ask({ deviceId: 'PG-0005' }), { ok: false, error: 'CUENTA_NO_ACTIVA' });
  assert.deepEqual(ask({ deviceId: 'PG-0001', cents: 0 }), { ok: false, error: 'MONTO_INVALIDO' });
  assert.deepEqual(ask({ deviceId: 'PG-0001', cents: 100_000_000 }), { ok: false, error: 'MONTO_INVALIDO' });
  assert.deepEqual(ask({ deviceId: 'PG-0002', kind: 'ENLACE' }), { ok: false, error: 'ENLACE_SOLO_PRINCIPAL' });
  assert.deepEqual(ask({ deviceId: 'PG-0001', kind: 'TEL', phone: '123' }), { ok: false, error: 'TELEFONO_INVALIDO' });
  rejects(() => ask({ deviceId: 'PG-0001', requestId: -1 }), 'requestId inválido.');
  rejects(() => ask({ deviceId: 'PG-0001', kind: 'XX' }), 'Tipo de cobro desconocido.');

  const first = ask({ deviceId: 'PG-0001' });
  assert.equal(first.ok, true);
  assert.equal(first.duplicate, false);
  assert.match(first.charge.id, /^SIM-[0-9A-F]{10}$/);
  assert.equal(first.charge.status, 'PENDIENTE');
  // Un reintento (o el mismo mensaje por otro gateway) no crea otro cobro.
  const again = ask({ deviceId: 'PG-0001', gatewayId: 'GW-02' });
  assert.equal(again.duplicate, true);
  assert.equal(again.charge.id, first.charge.id);
  assert.equal(again.charge.duplicates, 1);
  const phone = ask({ deviceId: 'PG-0001', requestId: 2, kind: 'TEL', phone: '5512345678' });
  assert.equal(phone.charge.phone, '5678');
  assert.equal(ask({ deviceId: 'PG-0001', requestId: 3, kind: 'ENLACE' }).ok, true);
  assert.equal(store.snapshot().charges.length, 3);
  assert.equal(store.snapshot().charges[0].kind, 'ENLACE', 'el mas reciente va primero');
});

test('pagos, totales y nivel de Gotchi', () => {
  const store = fresh();
  const ask = (requestId, cents) => store.gatewayRequest(
    { deviceId: 'PG-0001', gatewayId: 'GW-01', requestId, cents }).charge;
  const a = ask(1, 5000);
  const b = ask(2, 2500);
  assert.deepEqual(store.simulatePayment({ chargeId: a.id }), { id: a.id, status: 'PAGADO' });
  store.simulatePayment({ chargeId: a.id });  // repetir no suma otra vez
  store.simulatePayment({ chargeId: b.id });
  const snap = store.snapshot();
  assert.deepEqual(snap.totals['CTA-DEMO01'], { count: 2, cents: 7500 });
  assert.equal(snap.devices.find((d) => d.id === 'PG-0001').paid, 2);
  rejects(() => store.simulatePayment({ chargeId: 'SIM-NO' }), 'El cobro no existe.');
});

test('los cobros vencen a los 10 minutos, menos los enlaces', () => {
  const store = fresh();
  const ask = (requestId, kind) => store.gatewayRequest(
    { deviceId: 'PG-0001', gatewayId: 'GW-01', requestId, cents: 100, kind }).charge;
  const qr = ask(10, 'QR');
  const link = ask(11, 'ENLACE');
  now += 601;
  const status = (id) => store.snapshot().charges.find((c) => c.id === id).status;
  assert.equal(status(qr.id), 'VENCIDO');
  assert.equal(status(link.id), 'PENDIENTE');
  rejects(() => store.simulatePayment({ chargeId: qr.id }), 'El cobro ya venció.');
  assert.equal(store.simulatePayment({ chargeId: link.id }).status, 'PAGADO');
});

test('una cuenta con cobros no se elimina; sin cobros deja sus equipos sin cuenta', () => {
  const store = fresh();
  store.gatewayRequest({ deviceId: 'PG-0001', gatewayId: 'GW-01', requestId: 1, cents: 100 });
  rejects(() => store.deleteAccount('CTA-DEMO01'), 'La cuenta tiene cobros guardados; no se elimina.');
  assert.deepEqual(store.deleteAccount('CTA-DEMO03'), { id: 'CTA-DEMO03' });
  assert.equal(store.snapshot().devices.find((d) => d.id === 'PG-0003').accountId, null);
  rejects(() => store.deleteAccount('CTA-DEMO03'), 'La cuenta no existe.');
});

test('las rutas responden como la API del servidor', async () => {
  const store = fresh();
  const snap = await store.handle('GET', '/api/estado');
  assert.equal(snap.population, 600);
  const added = await store.handle('POST', '/api/equipos', { name: 'Ruta' });
  assert.match(added.id, /^PG-/);
  await store.handle('POST', `/api/equipos/${added.id}/cuenta`, { accountId: 'CTA-DEMO01' });
  const request = await store.handle('POST', '/api/gateway/solicitud',
    { deviceId: added.id, gatewayId: 'GW-01', requestId: 5, cents: 900 });
  assert.equal(request.ok, true);
  assert.equal((await store.handle('POST', '/api/sim/pago', { chargeId: request.charge.id })).status, 'PAGADO');
  assert.deepEqual(await store.handle('POST', '/api/demo/poblacion', { devices: 300 }), { devices: 300 });
  await store.handle('DELETE', `/api/equipos/${added.id}`);
  await assert.rejects(store.handle('GET', '/api/otra'), { message: 'No encontrado.' });
});
