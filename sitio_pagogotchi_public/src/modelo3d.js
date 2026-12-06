// Modelo 3D de PagoGotchi hecho con objetos reales (three.js): caja, pantalla,
// placas, batería, bocina, conectores y cables. Las fotos de los componentes se
// usan solo como textura sobre la geometría. Medidas en milímetros.
//
// Se empaqueta en un solo archivo clásico (sin módulos) para que la página
// funcione también abierta desde disco:
//   npm i three esbuild --no-save   (en una carpeta temporal)
//   NODE_PATH=<esa carpeta>/node_modules npx esbuild src/modelo3d.js --bundle --minify --format=iife --outfile=modelo3d.js
import * as THREE from 'three';
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js';
import { RoundedBoxGeometry } from 'three/examples/jsm/geometries/RoundedBoxGeometry.js';
import { RoomEnvironment } from 'three/examples/jsm/environments/RoomEnvironment.js';

(() => {
  const mount = document.getElementById('scene3d');
  if (!mount) return;
  const viewer = document.getElementById('viewer');
  const slider = document.getElementById('explode');
  const spinBtn = document.getElementById('spin');
  const resetBtn = document.getElementById('reset');
  const caseBtn = document.getElementById('caja');
  const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;

  let renderer;
  try {
    renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
  } catch (err) {
    return; // sin WebGL se queda la foto de respaldo
  }
  renderer.setPixelRatio(Math.min(devicePixelRatio || 1, 2));
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFShadowMap;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 0.95;

  const scene = new THREE.Scene();
  const pmrem = new THREE.PMREMGenerator(renderer);
  scene.environment = pmrem.fromScene(new RoomEnvironment(), 0.04).texture;
  scene.environmentIntensity = 0.5;

  const camera = new THREE.PerspectiveCamera(30, 2, 10, 2000);
  const HOME = new THREE.Vector3(135, 72, 400);
  camera.position.copy(HOME);

  const controls = new OrbitControls(camera, renderer.domElement);
  controls.enableDamping = true;
  controls.dampingFactor = 0.08;
  controls.enablePan = false;
  controls.target.set(0, 0, 15);
  controls.minDistance = 160;
  controls.maxDistance = 800;
  controls.autoRotate = !reduced;
  controls.autoRotateSpeed = 1.4;

  const sun = new THREE.DirectionalLight(0xffffff, 2.2);
  sun.position.set(90, 160, 120);
  sun.castShadow = true;
  sun.shadow.mapSize.set(1024, 1024);
  Object.assign(sun.shadow.camera, { left: -170, right: 170, top: 170, bottom: -170, near: 10, far: 600 });
  sun.shadow.radius = 5;
  scene.add(sun);
  const floor = new THREE.Mesh(new THREE.PlaneGeometry(900, 900), new THREE.ShadowMaterial({ opacity: 0.16 }));
  floor.rotation.x = -Math.PI / 2;
  floor.position.y = -58;
  floor.receiveShadow = true;
  scene.add(floor);

  // ---------- utilidades ----------
  const loader = new THREE.TextureLoader();
  const tex = (name) => {
    const t = loader.load('img/hw/' + name);
    t.colorSpace = THREE.SRGBColorSpace;
    t.anisotropy = 8;
    return t;
  };
  const std = (color, rough = 0.6, metal = 0.1) => new THREE.MeshStandardMaterial({ color, roughness: rough, metalness: metal });
  const shade = (mesh) => { mesh.castShadow = true; mesh.receiveShadow = true; return mesh; };
  const box = (w, h, d, material) => shade(new THREE.Mesh(new THREE.BoxGeometry(w, h, d), material));
  const at = (obj, x, y, z) => { obj.position.set(x, y, z); return obj; };
  // Plano con la foto de la placa, recortado por transparencia.
  const decal = (w, h, name, rot = 0) => {
    const m = new THREE.Mesh(new THREE.PlaneGeometry(w, h), new THREE.MeshStandardMaterial({
      map: tex(name), transparent: true, alphaTest: 0.5, roughness: 0.55, metalness: 0.05 }));
    m.rotation.z = rot;
    m.receiveShadow = true;
    return m;
  };
  const roundRect = (w, h, r) => {
    const s = new THREE.Shape();
    const x = -w / 2, y = -h / 2;
    s.moveTo(x + r, y);
    s.lineTo(x + w - r, y); s.absarc(x + w - r, y + r, r, -Math.PI / 2, 0);
    s.lineTo(x + w, y + h - r); s.absarc(x + w - r, y + h - r, r, 0, Math.PI / 2);
    s.lineTo(x + r, y + h); s.absarc(x + r, y + h - r, r, Math.PI / 2, Math.PI);
    s.lineTo(x, y + r); s.absarc(x + r, y + r, r, Math.PI, 1.5 * Math.PI);
    return s;
  };
  const withHole = (shape, w, h, r) => { shape.holes.push(new THREE.Path(roundRect(w, h, r).getPoints(10))); return shape; };

  // ---------- piezas ----------
  // Montaje según las fotos del equipo abierto: una placa perforada fija en la caja
  // con el Heltec arriba a la derecha (USB-C hacia ese lado), el microSD, el
  // amplificador y el cargador TP4056 en la fila de abajo, la bocina en la esquina,
  // la bornera de la batería a la izquierda y el cable plano que sube a la pantalla.
  const assemblies = []; // se mueven al abrir: { obj, z0, dz }
  const comps = [];      // piezas con nombre: { keys, name, obj, up, label }
  const addAsm = (obj, z0, dz) => { obj.position.z = z0; scene.add(obj); assemblies.push({ obj, z0, dz }); return obj; };

  const caseMat = new THREE.MeshPhysicalMaterial({ color: 0x4b5566, roughness: 0.55, metalness: 0.05, clearcoat: 0.25, clearcoatRoughness: 0.5 });
  const darkMat = std(0x232831, 0.7, 0.1);
  const silver = () => std(0xc9ced6, 0.3, 0.9);
  const black = () => std(0x1a1a1a, 0.7, 0.1);

  // Caja impresa: bisel frontal con la ventana de la pantalla, aro, tapa trasera y postes.
  const bezel = new THREE.Group();
  {
    const shape = withHole(roundRect(148 - 2, 84 - 2, 7), 94 + 2, 62 + 2, 2);
    const geo = new THREE.ExtrudeGeometry(shape, { depth: 0.4, bevelEnabled: true, bevelThickness: 1, bevelSize: 1, bevelSegments: 3, curveSegments: 14 });
    bezel.add(shade(new THREE.Mesh(geo, caseMat)));
    for (let i = 0; i < 4; i++) bezel.add(at(box(1.4, 15, 1.2, darkMat), 57 + i * 3.3, -22, 1.2)); // rejilla de la bocina
  }
  const shell = new THREE.Group();
  {
    const ring = new THREE.ExtrudeGeometry(withHole(roundRect(148, 84, 8), 142, 78, 5), { depth: 45, bevelEnabled: false, curveSegments: 14 });
    shell.add(at(shade(new THREE.Mesh(ring, caseMat)), 0, 0, -22));
    const plate = new THREE.ExtrudeGeometry(roundRect(148, 84, 8), { depth: 3, bevelEnabled: false, curveSegments: 14 });
    shell.add(at(shade(new THREE.Mesh(plate, caseMat)), 0, 0, -25));
    for (const sx of [-1, 1]) for (const sy of [-1, 1]) { // postes de las esquinas
      const post = shade(new THREE.Mesh(new THREE.CylinderGeometry(4.2, 4.2, 22, 24), caseMat));
      post.rotation.x = Math.PI / 2;
      shell.add(at(post, sx * 66, sy * 34, -11));
    }
    shell.add(at(box(3, 4.2, 3.4, std(0x15171c, 0.5, 0.2)), -42, 41.6, 1.5)); // palanca del interruptor
  }
  addAsm(bezel, 24, 90);
  addAsm(shell, 0, -42);
  comps.push({ keys: ['caja'], name: 'Caja', obj: shell, up: 0, label: false });

  // Pantalla táctil 3.5" (ILI9488): placa roja, vidrio, imagen y ranura microSD atrás.
  const tft = new THREE.Group();
  {
    tft.add(box(98, 62, 1.6, std(0xc4161c, 0.5, 0.1)));
    tft.add(at(box(93.6, 61.6, 2.2, std(0x07080b, 0.25, 0.3)), 0, 0, 1.9));
    const screen = new THREE.Mesh(new THREE.PlaneGeometry(82, 54.7), new THREE.MeshBasicMaterial({ map: tex('pantalla_real.webp'), toneMapped: false }));
    tft.add(at(screen, 0, 0.6, 3.02));
    const back = new THREE.Mesh(new THREE.PlaneGeometry(98, 60), new THREE.MeshStandardMaterial({ map: tex('tex_tft_atras.webp'), roughness: 0.6 }));
    back.rotation.y = Math.PI;
    tft.add(at(back, 0, 0, -0.82));
    tft.add(at(box(14, 15, 1.8, silver()), 16.7, 19.8, -1.7)); // ranura microSD
    tft.add(at(box(20, 2.6, 2.4, black()), -12, 24, -2)); // conector del cable plano
  }
  addAsm(tft, 21.6, 64);
  comps.push({ keys: ['tft'], name: 'Pantalla táctil', obj: tft, up: 36 });

  // Placa perforada con todo el circuito.
  const board = new THREE.Group();
  addAsm(board, 0, 34);
  const addComp = (keys, name, obj, x, y, z, up = 16, label = true, rotZ = 0) => {
    obj.position.set(x, y, z);
    obj.rotation.z = rotZ;
    obj.userData.keys = keys;
    board.add(obj);
    comps.push({ keys, name, obj, up, label });
    return obj;
  };
  {
    const cv = document.createElement('canvas');
    cv.width = 1260; cv.height = 700;
    const g = cv.getContext('2d');
    g.fillStyle = '#b8742a'; g.fillRect(0, 0, 1260, 700);
    const grad = g.createLinearGradient(0, 0, 1260, 700); grad.addColorStop(0, 'rgba(255,200,120,.25)'); grad.addColorStop(1, 'rgba(60,20,0,.25)');
    g.fillStyle = grad; g.fillRect(0, 0, 1260, 700);
    for (let y = 12; y < 700; y += 25.4) for (let x = 12; x < 1260; x += 25.4) {
      g.fillStyle = '#e4b062'; g.beginPath(); g.arc(x, y, 7, 0, 7); g.fill();
      g.fillStyle = '#3a2108'; g.beginPath(); g.arc(x, y, 3.6, 0, 7); g.fill();
    }
    const copper = new THREE.CanvasTexture(cv);
    copper.colorSpace = THREE.SRGBColorSpace; copper.anisotropy = 8;
    const pm = [std(0x8a5520, 0.6, 0.1), std(0x8a5520, 0.6, 0.1), std(0x8a5520, 0.6, 0.1), std(0x8a5520, 0.6, 0.1),
      new THREE.MeshStandardMaterial({ map: copper, roughness: 0.55, metalness: 0.2 }), std(0x7a4a1c, 0.6, 0.1)];
    const pcb = shade(new THREE.Mesh(new THREE.BoxGeometry(126, 70, 1.6), pm));
    const plate = new THREE.Group();
    plate.add(pcb);
    for (const [x, y] of [[-57, 26], [44, 29]]) { // tornillos
      const sc = shade(new THREE.Mesh(new THREE.CylinderGeometry(2.4, 2.4, 1.6, 6), silver()));
      sc.rotation.x = Math.PI / 2;
      plate.add(at(sc, x, y, 1.6));
    }
    addComp(['placa'], 'Placa perforada', plate, -2, 0, 0, 8);
  }

  // Interruptor de encendido (el cuerpo queda dentro; la palanca sale por la pared).
  {
    const sw = new THREE.Group();
    sw.add(box(11, 5.4, 4.5, silver()));
    sw.add(at(box(3, 4, 2.6, black()), 0, 3.2, 0));
    addComp(['placa'], 'Interruptor', sw, -42, 35.5, 3, 10, false);
  }
  // Conector hembra del cable plano (arriba, al centro).
  addComp(['tft'], 'Conector', box(20, 2.6, 8.5, black()), -12, 21, 5.05, 10, false);

  // Bornera verde de la batería (a la izquierda).
  {
    const t = new THREE.Group();
    t.add(box(10, 11, 7.5, std(0x1f9d55, 0.6, 0.05)));
    for (const y of [-2.8, 2.8]) t.add(at(box(4, 3, 0.8, silver()), -1, y, 3.8));
    addComp(['bat'], 'Bornera de batería', t, -63, -14, 4.6, 12, false);
  }

  // Heltec ESP32 LoRa 32 V4 (USB-C hacia la derecha).
  const heltec = new THREE.Group();
  {
    heltec.add(box(51.7, 25.4, 1.6, std(0x14161b, 0.5, 0.2)));
    heltec.add(at(decal(25.4, 51.7, 'tex_heltec.webp', Math.PI / 2), 0, 0, 0.82));
    heltec.add(at(box(9, 7.5, 3.2, silver()), 22.3, 0, 2.4)); // USB-C
    for (const y of [-11, 11]) heltec.add(at(box(46, 2.6, 8.5, black()), 1, y, -5.05)); // conectores hembra
    heltec.add(at(box(5.5, 5.5, 1, std(0x9aa1ab, 0.35, 0.8)), 14, 5, 1.7));
  }
  addComp(['heltec'], 'Heltec V4 (LoRa)', heltec, 37, 10, 10.1, 20);

  // microSD con su tarjeta (la ranura mira hacia abajo).
  const sd = new THREE.Group();
  {
    sd.add(box(24, 28, 1.2, std(0x1b5fb4, 0.5, 0.1)));
    sd.add(at(decal(24, 28, 'tex_microsd.webp'), 0, 0, 0.62));
    sd.add(at(box(14, 14, 1.9, silver()), 0, 6.5, 1.6));
    sd.add(at(box(15, 2.5, 2.5, black()), 0, -12, -1.9));
    sd.add(at(box(10.5, 16, 0.9, std(0xc8202b, 0.5, 0.1)), 0, 11.5, 1.5)); // tarjeta
    sd.add(at(box(10.5, 6, 0.95, std(0xd8b76a, 0.4, 0.5)), 0, 17, 1.5));
  }
  addComp(['sd'], 'microSD', sd, -21, -19, 3.9, 20, true, Math.PI);

  // Amplificador MAX98357A (la bornera de la bocina mira hacia abajo).
  const max = new THREE.Group();
  {
    max.add(box(18, 19.3, 1.2, std(0x5a1c78, 0.5, 0.1)));
    max.add(at(decal(18, 19.3, 'tex_max.webp'), 0, 0, 0.62));
    max.add(at(box(8.5, 6, 6, std(0x1f9d55, 0.6, 0.05)), 0, 5.8, 3.6));
    max.add(at(box(15, 2.5, 2.5, std(0xe3b90f, 0.5, 0.2)), 0, -8.2, -1.9));
  }
  addComp(['max'], 'Amplificador', max, 0, -22, 3.9, 18, true, Math.PI);

  // Cargador TP4056 (USB-C hacia abajo).
  const tp = new THREE.Group();
  {
    tp.add(box(27, 15.3, 1.2, std(0x2a86d0, 0.5, 0.1)));
    tp.add(at(decal(27, 15.3, 'tex_tp4056.webp'), 0, 0, 0.62));
    tp.add(at(box(9, 7.5, 3.2, silver()), -10, 0, 2.2));
    tp.add(at(box(15, 2.5, 2.5, black()), 3, -4, -1.9));
  }
  addComp(['tp'], 'Cargador TP4056', tp, -41, -23, 3.9, 20, true, Math.PI / 2);

  // Bocina rectangular con su empaque blanco.
  const spk = new THREE.Group();
  {
    const gasket = shade(new THREE.Mesh(new THREE.ExtrudeGeometry(roundRect(45, 28, 10), { depth: 0.5, bevelEnabled: false, curveSegments: 12 }), std(0xefefe8, 0.7, 0)));
    spk.add(at(gasket, 0, 0, -3.5));
    const body = shade(new THREE.Mesh(new THREE.ExtrudeGeometry(roundRect(40, 24, 9), { depth: 6.5, bevelEnabled: false, curveSegments: 12 }), std(0x15171b, 0.55, 0.2)));
    spk.add(at(body, 0, 0, -3));
    const cone = shade(new THREE.Mesh(new THREE.CylinderGeometry(1, 1, 0.8, 40), std(0x2a2d34, 0.6, 0.2)));
    cone.rotation.x = Math.PI / 2; cone.scale.set(15, 1, 8.5);
    spk.add(at(cone, 0, 0, 3.6));
    const dome = shade(new THREE.Mesh(new THREE.SphereGeometry(1, 24, 12, 0, Math.PI * 2, 0, Math.PI / 2), std(0x3a3e47, 0.5, 0.3)));
    dome.rotation.x = Math.PI / 2; dome.scale.set(3.4, 1.2, 2.4);
    spk.add(at(dome, 0, 0, 4));
  }
  addComp(['max'], 'Bocina', spk, 38, -27, 4.3, 14);

  // Cables: bocina -> amplificador, y batería -> bornera.
  const cable = (pts, color, r = 0.55) => shade(new THREE.Mesh(
    new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts.map((q) => new THREE.Vector3(...q))), 28, r, 8), std(color, 0.6, 0)));
  board.add(cable([[5, -28, 6.8], [14, -34, 8], [24, -33, 9], [31, -27, 7.4]], 0xd62828));
  board.add(cable([[7, -28, 6.8], [15, -31, 8.4], [25, -36, 8.6], [34, -30, 7.6]], 0x16181c));
  board.add(cable([[-63, -20, 7], [-55, -30, 6], [-50, -34, 5], [-46, -34, 4]], 0xd62828));
  board.add(cable([[-61, -8, 7], [-58, -20, 4], [-53, -31, 3], [-49, -32, 3]], 0x16181c));

  // Cable plano de 14 hilos: del conector de la placa al de la pantalla (se estira al abrir).
  const ribbon = new THREE.Group();
  scene.add(ribbon);
  const RAINBOW = [0xf2f2f2, 0x7a7a7a, 0x7b3fe4, 0x2f6fe4, 0x2fb34a, 0xf0d41e, 0xf08a1e, 0xd62828, 0x7a4a24, 0x17171a, 0xf2f2f2, 0x7a7a7a, 0x7b3fe4, 0x2f6fe4];
  const ribbonMats = RAINBOW.map((c) => std(c, 0.55, 0));
  let lastRibbon = -1;
  const buildRibbon = (tftZ) => {
    if (Math.abs(tftZ - lastRibbon) < 0.05) return;
    lastRibbon = tftZ;
    while (ribbon.children.length) { const m = ribbon.children.pop(); m.geometry.dispose(); }
    const boardZ = assemblies.find((q) => q.obj === board).obj.position.z;
    RAINBOW.forEach((_, i) => {
      const x = -12 + (i - 6.5) * 1.35;
      const mid = Math.max(boardZ + 16, (boardZ + 9.3 + tftZ - 2.4) / 2);
      const curve = new THREE.CatmullRomCurve3([
        new THREE.Vector3(x, 21, boardZ + 9.4), new THREE.Vector3(x, 21, boardZ + 13),
        new THREE.Vector3(x, 22.5, mid), new THREE.Vector3(x, 24, tftZ - 1.5)]);
      const wireMesh = new THREE.Mesh(new THREE.TubeGeometry(curve, 24, 0.62, 6), ribbonMats[i]);
      wireMesh.castShadow = true;
      ribbon.add(wireMesh);
    });
  };

  // Batería Li-Po 3.7 V 1200 mAh debajo de la placa, con cables y conector JST.
  const bat = new THREE.Group();
  {
    bat.add(shade(new THREE.Mesh(new RoundedBoxGeometry(50, 34, 6, 3, 1.3), std(0xc9d0dc, 0.4, 0.35))));
    bat.add(at(decal(34, 50, 'tex_bateria.webp', -Math.PI / 2), 0, 0, 3.02));
    const wire = (y, color) => {
      const curve = new THREE.CatmullRomCurve3([
        new THREE.Vector3(24, y, 0), new THREE.Vector3(31, y, 0.5), new THREE.Vector3(36, y - 7, 1.5), new THREE.Vector3(41, y - 9, 1.5)]);
      return shade(new THREE.Mesh(new THREE.TubeGeometry(curve, 24, 0.75, 8), std(color, 0.6, 0.0)));
    };
    bat.add(wire(1.1, 0xd62828));
    bat.add(wire(-1.1, 0x16181c));
    bat.add(at(box(8, 6, 4.5, std(0xf1f1ec, 0.6, 0.0)), 45, -10, 1.5));
  }
  bat.position.set(-12, 4, 0);
  addAsm(bat, -5, 8);
  comps.push({ keys: ['bat'], name: 'Batería', obj: bat, up: 24, label: true });

  comps.forEach((c) => { c.obj.userData.keys = c.keys; });

  // ---------- control ----------
  const state = { e: 0, target: 0, visible: true };
  const place = () => {
    for (const p of assemblies) p.obj.position.z = p.z0 + p.dz * state.e;
    buildRibbon(tft.position.z);
  };
  const setHighlight = (key, on) => {
    for (const p of comps) {
      if (!p.keys.includes(key)) continue;
      p.obj.traverse((o) => {
        if (o.isMesh && o.material && o.material.emissive) o.material.emissive.setHex(on ? 0x6b4a00 : 0x000000);
      });
    }
    document.querySelectorAll(`[data-part="${key}"]`).forEach((el) => el.classList.toggle('on', on));
  };

  const labels = comps.filter((p) => p.label).map((p) => {
    const el = document.createElement('span');
    el.className = 'lbl3d';
    el.textContent = p.name;
    mount.appendChild(el);
    return { p, el };
  });
  const tmp = new THREE.Vector3();
  const updateLabels = () => {
    const w = mount.clientWidth, h = mount.clientHeight;
    for (const { p, el } of labels) {
      const show = state.e > 0.7;
      el.style.opacity = show ? '1' : '0';
      if (!show) continue;
      p.obj.getWorldPosition(tmp);
      tmp.y += p.up;
      tmp.project(camera);
      el.style.transform = `translate(${(tmp.x * 0.5 + 0.5) * w}px, ${(-tmp.y * 0.5 + 0.5) * h}px) translate(-50%,-100%)`;
    }
  };

  const resize = () => {
    const w = mount.clientWidth, h = mount.clientHeight;
    renderer.setSize(w, h, false);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
  };
  renderer.domElement.className = 'gl3d';
  mount.querySelector('.fallback')?.remove();
  mount.prepend(renderer.domElement);
  new ResizeObserver(resize).observe(mount);
  resize();
  new IntersectionObserver((es) => { state.visible = es[0].isIntersecting; }).observe(mount);

  slider.addEventListener('input', () => { state.target = slider.value / 100; });
  const syncSpin = () => spinBtn.setAttribute('aria-pressed', String(controls.autoRotate));
  syncSpin();
  spinBtn.addEventListener('click', () => { controls.autoRotate = !controls.autoRotate; syncSpin(); });
  controls.addEventListener('start', () => { controls.autoRotate = false; syncSpin(); });
  resetBtn.addEventListener('click', () => {
    camera.position.set(0, 0, 400); controls.autoRotate = false; syncSpin();
  });
  caseBtn.addEventListener('click', () => {
    const hidden = caseBtn.getAttribute('aria-pressed') !== 'true';
    caseBtn.setAttribute('aria-pressed', String(hidden));
    caseBtn.textContent = hidden ? 'Mostrar caja' : 'Ocultar caja';
    bezel.visible = shell.visible = !hidden;
  });

  // Resaltar piezas: desde las tarjetas y al pasar el mouse sobre el modelo.
  document.querySelectorAll('.parts-list [data-part]').forEach((el) => {
    el.addEventListener('pointerenter', () => setHighlight(el.dataset.part, true));
    el.addEventListener('pointerleave', () => setHighlight(el.dataset.part, false));
    el.addEventListener('click', () => { state.target = 1; slider.value = 100; });
  });
  const ray = new THREE.Raycaster();
  const ndc = new THREE.Vector2();
  let hover = null, dragging = false;
  renderer.domElement.addEventListener('pointerdown', () => { dragging = true; });
  addEventListener('pointerup', () => { dragging = false; });
  renderer.domElement.addEventListener('pointermove', (ev) => {
    if (dragging || state.e < 0.4) return;
    const r = renderer.domElement.getBoundingClientRect();
    ndc.set(((ev.clientX - r.left) / r.width) * 2 - 1, -((ev.clientY - r.top) / r.height) * 2 + 1);
    ray.setFromCamera(ndc, camera);
    const hit = ray.intersectObjects(comps.filter((p) => !p.keys.includes('caja')).map((p) => p.obj), true)[0];
    let key = null;
    if (hit) { let o = hit.object; while (o && !o.userData.keys) o = o.parent; key = o ? o.userData.keys[0] : null; }
    if (key !== hover) {
      if (hover) setHighlight(hover, false);
      hover = key;
      if (hover) setHighlight(hover, true);
      renderer.domElement.style.cursor = hover ? 'pointer' : '';
    }
  });

  const loop = () => {
    requestAnimationFrame(loop);
    if (!state.visible) return;
    state.e += (state.target - state.e) * 0.12;
    place();
    controls.update();
    renderer.render(scene, camera);
    updateLabels();
  };
  place();
  loop();
  if (viewer) viewer.classList.add('listo');
})();
