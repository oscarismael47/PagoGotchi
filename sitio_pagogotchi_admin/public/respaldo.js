// Servidor del sitio dentro del navegador, para publicarlo sin servidor (GitHub
// Pages, Netlify...). Hace lo mismo que servidor.py: cuentas, equipos, cobros y
// pagos simulados, con las mismas reglas y mensajes. Todo vive en la memoria de
// la pestana: no se envia ni se guarda nada, y se pierde al recargar. No usa el
// DOM, asi que tambien corre en Node (ver pruebas_respaldo.js).
//
// Si cambias una regla en servidor.py, cambiala tambien aqui.
(function (root) {
  'use strict';

  const PRINCIPAL_ACCOUNT = 'CTA-DEMO01';
  const DEFAULT_POPULATION = 600;
  const MAX_POPULATION = 1500;
  const MAX_DEVICES = 2000;
  const MAX_AMOUNT_CENTS = 99999999;
  const CHARGE_LIFETIME_S = 600;
  // Se guardan los cobros mas recientes; los totales y niveles llevan su propia
  // cuenta y no se pierden.
  const MAX_STORED_CHARGES = 20000;
  const KINDS = ['Tacos', 'Fruta', 'Elotes', 'Jugos', 'Tamales', 'Nieves', 'Gorditas',
    'Guacamayas', 'Dulces', 'Flores', 'Pan', 'Artesanías'];
  const ACCOUNT_STATES = ['PENDING', 'PROCESSING', 'ACTIVE', 'ERROR'];
  const ENTITIES = ['PERSON', 'BUSINESS'];
  const CHARGE_KINDS = ['QR', 'TEL', 'ENLACE'];
  const DEVICE_ID_PATTERN = /^[A-Z0-9][A-Z0-9-]{2,23}$/;

  class ApiError extends Error {}

  function clabeCheckDigit(first17) {
    const weights = [3, 7, 1];
    let total = 0;
    [...first17].forEach((digit, index) => { total += (Number(digit) * weights[index % 3]) % 10; });
    return String((10 - total % 10) % 10);
  }

  // CLABE ficticia: el codigo de banco 000 no existe.
  function sampleClabe(number) {
    const first17 = '000000' + String(number).padStart(11, '0');
    return first17 + clabeCheckDigit(first17);
  }

  function randomHex(bytes) {
    const values = new Uint8Array(bytes);
    root.crypto.getRandomValues(values);
    return [...values].map((v) => v.toString(16).padStart(2, '0')).join('').toUpperCase();
  }

  function textField(data, key, label, limit) {
    const value = data[key];
    if (typeof value !== 'string' || !value.trim()) throw new ApiError(`Falta ${label}.`);
    const text = value.trim();
    if (text.length > limit) {
      throw new ApiError(`${label[0].toUpperCase()}${label.slice(1)} admite hasta ${limit} caracteres.`);
    }
    return text;
  }

  const pad4 = (number) => String(number).padStart(4, '0');
  const isSimulated = (id) => id.startsWith('PG-S');

  class LocalStore {
    constructor(clock = () => Math.floor(Date.now() / 1000)) {
      this.clock = clock;
      this.accounts = new Map();
      this.devices = new Map();
      this.charges = [];            // del mas viejo al mas nuevo
      this.byRequest = new Map();   // `${equipo}:${solicitud}` -> cobro
      this.byId = new Map();
      this.pending = new Set();     // cobros que pueden vencer
      this.paidByDevice = new Map();
      this.totals = new Map();      // cuenta -> { count, cents }
      this.chargesByAccount = new Map();
      this.seed();
      this.setPopulation({ devices: DEFAULT_POPULATION });
    }

    seed() {
      const now = this.clock();
      [['CTA-DEMO01', 'Tacos La Esquina', 'ACTIVE', 'BUSINESS'],
        ['CTA-DEMO02', 'Frutería El Mango', 'ACTIVE', 'BUSINESS'],
        ['CTA-DEMO03', 'Jugos del Parque', 'ACTIVE', 'PERSON'],
        ['CTA-DEMO04', 'Elotes del Centro', 'PENDING', 'PERSON']]
        .forEach(([id, alias, status, entity], index) => {
          this.accounts.set(id, {
            id, alias, name: `Titular de ejemplo ${index + 1}`,
            clabe: sampleClabe(index + 1), entity, taxId: '', status, created: now,
          });
        });
      [['PG-0001', 'Tacos', 'CTA-DEMO01'], ['PG-0002', 'Fruta', 'CTA-DEMO02'],
        ['PG-0003', 'Jugos', 'CTA-DEMO03'], ['PG-0004', 'Fruta 2', 'CTA-DEMO02'],
        ['PG-0005', 'Elotes', 'CTA-DEMO04'], ['PG-0006', 'Nuevo', null]]
        .forEach(([id, name, accountId]) => {
          this.devices.set(id, { id, name, accountId, created: now });
        });
    }

    // ------------------------------------------------------------ Escala

    // Deja el numero pedido de equipos simulados, cada uno con su cuenta.
    setPopulation(data) {
      const target = data.devices;
      if (!Number.isInteger(target) || target < 0 || target > MAX_POPULATION) {
        throw new ApiError(`Elige de 0 a ${MAX_POPULATION} equipos simulados.`);
      }
      const now = this.clock();
      const others = [...this.devices.keys()].filter((id) => !isSimulated(id)).length;
      if (others + target > MAX_DEVICES) {
        throw new ApiError(`El simulador admite hasta ${MAX_DEVICES} equipos.`);
      }
      for (let number = 1; number <= target; number++) {
        const deviceId = `PG-S${pad4(number)}`;
        if (this.devices.has(deviceId)) continue;
        // Uno de cada cinco comparte la cuenta del anterior.
        const owner = number % 5 === 0 ? number - 1 : number;
        let accountId = `CTA-S${pad4(owner)}`;
        const kind = KINDS[owner % KINDS.length];
        if (!this.accounts.has(accountId)) {
          this.accounts.set(accountId, {
            id: accountId, alias: `${kind} ${owner}`,
            name: `Titular de ejemplo S${owner}`, clabe: sampleClabe(1000 + owner),
            entity: 'PERSON', taxId: '',
            status: owner % 41 === 0 ? 'PENDING' : 'ACTIVE', created: now,
          });
        }
        if (number % 20 === 0) accountId = PRINCIPAL_ACCOUNT;
        const exists = this.accounts.has(accountId);
        this.devices.set(deviceId, {
          id: deviceId, name: `${kind} ${number}`,
          accountId: number % 37 === 0 || !exists ? null : accountId, created: now,
        });
      }
      for (const id of [...this.devices.keys()]) {
        if (isSimulated(id) && parseInt(id.slice(4), 10) > target) this.devices.delete(id);
      }
      const used = new Set([...this.devices.values()].map((d) => d.accountId));
      for (const id of [...this.accounts.keys()]) {
        if (id.startsWith('CTA-S') && !used.has(id) && !this.chargesByAccount.get(id)) {
          this.accounts.delete(id);
        }
      }
      return { devices: target };
    }

    // ---------------------------------------------------------- Consultas

    snapshot() {
      this.expire();
      const accounts = [...this.accounts.values()].map((a) => ({
        id: a.id, alias: a.alias, name: a.name,
        // La CLABE completa nunca sale del almacen.
        clabeLast4: a.clabe.slice(-4), entity: a.entity, status: a.status,
        principal: a.id === PRINCIPAL_ACCOUNT,
      }));
      const devices = [...this.devices.values()].map((d) => ({
        id: d.id, name: d.name, accountId: d.accountId,
        canLink: d.accountId === PRINCIPAL_ACCOUNT,
        paid: this.paidByDevice.get(d.id) || 0,
      }));
      const charges = this.charges.slice(-100).reverse().map((c) => this.view(c));
      const totals = {};
      for (const [id, total] of this.totals) totals[id] = { ...total };
      const population = [...this.devices.keys()].filter(isSimulated).length;
      return { accounts, devices, charges, totals, population };
    }

    view(c) {
      return {
        id: c.id, deviceId: c.deviceId, accountId: c.accountId, cents: c.cents,
        status: c.status, gatewayId: c.gatewayId, duplicates: c.duplicates,
        created: c.created, kind: c.kind, phone: c.phone,
      };
    }

    // Un enlace de pago no vence.
    expire() {
      const now = this.clock();
      for (const charge of this.pending) {
        if (charge.expires < now) {
          charge.status = 'VENCIDO';
          this.pending.delete(charge);
        }
      }
    }

    // ------------------------------------------------------------ Cuentas

    addAccount(data) {
      const alias = textField(data, 'alias', 'el nombre del negocio', 255);
      const name = textField(data, 'name', 'el titular', 255);
      const clabe = String(data.clabe ?? '').replace(/\s/g, '');
      if (!/^[0-9]{18}$/.test(clabe)) throw new ApiError('La CLABE debe tener 18 dígitos.');
      if (clabeCheckDigit(clabe.slice(0, 17)) !== clabe[17]) {
        throw new ApiError('La CLABE no es válida: revisa los dígitos.');
      }
      const entity = data.entity;
      if (!ENTITIES.includes(entity)) throw new ApiError('Elige persona física o empresa.');
      const taxId = String(data.taxId || '').trim().toUpperCase();
      if (taxId && !/^[A-Z&0-9]{12,13}$/.test(taxId)) {
        throw new ApiError('El RFC debe tener 12 o 13 caracteres.');
      }
      if ([...this.accounts.values()].some((a) => a.clabe === clabe)) {
        throw new ApiError('Esa CLABE ya está registrada.');
      }
      const id = `CTA-${randomHex(4)}`;
      this.accounts.set(id, {
        id, alias, name, clabe, entity, taxId, status: 'PENDING', created: this.clock(),
      });
      return { id };
    }

    setAccountStatus(id, data) {
      const status = data.status;
      if (!ACCOUNT_STATES.includes(status)) throw new ApiError('Estado de cuenta desconocido.');
      const account = this.accounts.get(id);
      if (!account) throw new ApiError('La cuenta no existe.');
      account.status = status;
      return { id, status };
    }

    deleteAccount(id) {
      if (this.chargesByAccount.get(id)) {
        throw new ApiError('La cuenta tiene cobros guardados; no se elimina.');
      }
      if (!this.accounts.delete(id)) throw new ApiError('La cuenta no existe.');
      // Como ON DELETE SET NULL: los equipos quedan sin cuenta.
      for (const device of this.devices.values()) {
        if (device.accountId === id) device.accountId = null;
      }
      return { id };
    }

    // ------------------------------------------------------------ Equipos

    addDevice(data) {
      const name = textField(data, 'name', 'el nombre del equipo', 20);
      const id = (String(data.id || '').trim().toUpperCase()) || `PG-${randomHex(3)}`;
      if (!DEVICE_ID_PATTERN.test(id)) {
        throw new ApiError('El ID usa de 3 a 24 letras, numeros o guiones.');
      }
      if (this.devices.has(id)) throw new ApiError('Ese ID ya existe.');
      if (this.devices.size >= MAX_DEVICES) {
        throw new ApiError(`El simulador admite hasta ${MAX_DEVICES} equipos.`);
      }
      this.devices.set(id, { id, name, accountId: null, created: this.clock() });
      return { id };
    }

    linkDevice(id, data) {
      const accountId = data.accountId || null;
      if (accountId && !this.accounts.has(accountId)) throw new ApiError('La cuenta no existe.');
      const device = this.devices.get(id);
      if (!device) throw new ApiError('El equipo no existe.');
      device.accountId = accountId;
      return { id, accountId };
    }

    deleteDevice(id) {
      if (!this.devices.delete(id)) throw new ApiError('El equipo no existe.');
      return { id };
    }

    // ----------------------------------------------- Gateway y simulador

    // Un gateway entrega la solicitud de cobro de un PagoGotchi. Si llega
    // repetida (reintento u otro gateway) devuelve el mismo cobro.
    gatewayRequest(data) {
      const deviceId = String(data.deviceId ?? '');
      const gatewayId = String(data.gatewayId ?? '').slice(0, 24);
      const requestId = data.requestId;
      const cents = data.cents;
      if (!Number.isInteger(requestId) || requestId < 0 || requestId > 0xFFFFFFFF) {
        throw new ApiError('requestId inválido.');
      }
      const kind = data.kind ?? 'QR';
      if (!CHARGE_KINDS.includes(kind)) throw new ApiError('Tipo de cobro desconocido.');
      const phone = kind === 'TEL' ? String(data.phone || '') : '';
      this.expire();
      const device = this.devices.get(deviceId);
      if (!device) return { ok: false, error: 'EQUIPO_DESCONOCIDO' };
      const previous = this.byRequest.get(`${deviceId}:${requestId}`);
      if (previous) {
        previous.duplicates += 1;
        return { ok: true, duplicate: true, charge: this.view(previous) };
      }
      if (!Number.isInteger(cents) || cents <= 0 || cents > MAX_AMOUNT_CENTS) {
        return { ok: false, error: 'MONTO_INVALIDO' };
      }
      if (!device.accountId) return { ok: false, error: 'SIN_CUENTA' };
      const account = this.accounts.get(device.accountId);
      if (account.status !== 'ACTIVE') return { ok: false, error: 'CUENTA_NO_ACTIVA' };
      if (kind === 'ENLACE' && account.id !== PRINCIPAL_ACCOUNT) {
        return { ok: false, error: 'ENLACE_SOLO_PRINCIPAL' };
      }
      if (kind === 'TEL' && !/^[0-9]{10}$/.test(phone)) {
        return { ok: false, error: 'TELEFONO_INVALIDO' };
      }
      const now = this.clock();
      const charge = {
        id: `SIM-${randomHex(5)}`, requestId, deviceId, accountId: account.id, cents,
        status: 'PENDIENTE', gatewayId, duplicates: 0, created: now,
        expires: now + CHARGE_LIFETIME_S, paid: null, kind,
        // Del telefono solo se guardan los ultimos cuatro digitos.
        phone: phone.slice(-4),
      };
      this.charges.push(charge);
      this.byId.set(charge.id, charge);
      this.byRequest.set(`${deviceId}:${requestId}`, charge);
      this.chargesByAccount.set(account.id, (this.chargesByAccount.get(account.id) || 0) + 1);
      if (kind !== 'ENLACE') this.pending.add(charge);
      this.trim();
      return { ok: true, duplicate: false, charge: this.view(charge) };
    }

    trim() {
      while (this.charges.length > MAX_STORED_CHARGES) {
        const old = this.charges.shift();
        this.byId.delete(old.id);
        this.byRequest.delete(`${old.deviceId}:${old.requestId}`);
        this.pending.delete(old);
      }
    }

    // Hace las veces del webhook de pago de Pey.
    simulatePayment(data) {
      const charge = this.byId.get(String(data.chargeId ?? ''));
      if (!charge) throw new ApiError('El cobro no existe.');
      this.expire();
      if (charge.status === 'VENCIDO') throw new ApiError('El cobro ya venció.');
      if (charge.status !== 'PAGADO') {
        charge.status = 'PAGADO';
        charge.paid = this.clock();
        this.pending.delete(charge);
        this.paidByDevice.set(charge.deviceId, (this.paidByDevice.get(charge.deviceId) || 0) + 1);
        const total = this.totals.get(charge.accountId) || { count: 0, cents: 0 };
        total.count += 1;
        total.cents += charge.cents;
        this.totals.set(charge.accountId, total);
      }
      return { id: charge.id, status: 'PAGADO' };
    }

    // ------------------------------------------------------------- Rutas

    // Misma interfaz que el servidor: metodo, ruta y cuerpo; devuelve el resultado
    // o lanza un Error con el mensaje.
    async handle(method, path, body = {}) {
      const route = (verb, pattern) => (method === verb ? path.match(pattern) : null);
      let match;
      if (route('GET', /^\/api\/estado$/)) return this.snapshot();
      if (route('POST', /^\/api\/cuentas$/)) return this.addAccount(body);
      if ((match = route('POST', /^\/api\/cuentas\/([\w-]+)\/estado$/))) {
        return this.setAccountStatus(match[1], body);
      }
      if ((match = route('DELETE', /^\/api\/cuentas\/([\w-]+)$/))) return this.deleteAccount(match[1]);
      if (route('POST', /^\/api\/equipos$/)) return this.addDevice(body);
      if ((match = route('POST', /^\/api\/equipos\/([\w-]+)\/cuenta$/))) {
        return this.linkDevice(match[1], body);
      }
      if ((match = route('DELETE', /^\/api\/equipos\/([\w-]+)$/))) return this.deleteDevice(match[1]);
      if (route('POST', /^\/api\/gateway\/solicitud$/)) return this.gatewayRequest(body);
      if (route('POST', /^\/api\/sim\/pago$/)) return this.simulatePayment(body);
      if (route('POST', /^\/api\/demo\/poblacion$/)) return this.setPopulation(body);
      throw new ApiError('No encontrado.');
    }
  }

  const api = { LocalStore, ApiError, clabeCheckDigit, sampleClabe };
  if (typeof module !== 'undefined') module.exports = api;
  else root.PagoGotchiLocal = api;
})(typeof window !== 'undefined' ? window : globalThis);
