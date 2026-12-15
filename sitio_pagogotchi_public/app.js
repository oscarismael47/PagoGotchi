// Gotchi salta y dice algo al tocarlo. Sin sonido ni peticiones externas.
(() => {
  const duck = document.getElementById('duck');
  const bubble = document.getElementById('bubble');
  const img = document.getElementById('duckImg');
  const lines = ['¡Cuac!', '¡Cuac cuac!', '¡Hola!', '¡Otro cobro!', '¡Vamos por la meta!'];
  const poses = ['pato6', 'pato1', 'pato3', 'pato5', 'pato8', 'pato2', 'pato10'];
  let n = 0;
  duck.addEventListener('click', () => {
    n++;
    bubble.textContent = lines[n % lines.length];
    img.src = `img/${poses[n % poses.length]}.png`;
    duck.classList.remove('hop');
    void duck.offsetWidth;
    duck.classList.add('hop');
    clearTimeout(duck._t);
    duck._t = setTimeout(() => duck.classList.remove('hop'), 1500);
  });
})();

// Carga diferida: el modelo 3D (~610 KB) y el simulador de la pantalla (~170 KB, más las hojas de
// Gotchi) solo se descargan cuando su sección se acerca a la pantalla, para que la página abra rápido.
// Si la persona solo pasa de largo (por ejemplo, con un salto del menú), no se descargan.
(() => {
  const cargar = (archivos, alFallar) => {
    archivos.forEach((src) => {
      const s = document.createElement('script');
      s.src = src;
      s.async = false; // se ejecutan en el orden en que se agregan
      if (alFallar) s.onerror = alFallar;
      document.body.appendChild(s);
    });
  };
  const alAcercarse = (selector, hacer) => {
    const seccion = document.querySelector(selector);
    if (!seccion) return;
    if (!('IntersectionObserver' in window)) { hacer(); return; }
    let espera = 0;
    const obs = new IntersectionObserver((entradas) => {
      clearTimeout(espera);
      if (entradas[entradas.length - 1].isIntersecting) {
        espera = setTimeout(() => { obs.disconnect(); hacer(); }, 600);
      }
    }, { rootMargin: '700px 0px' });
    obs.observe(seccion);
  };
  alAcercarse('#pruebalo', () => cargar(['pantalla/qr.js', 'pantalla/cuack.js', 'pantalla/sim.js'], () => {
    const nota = document.getElementById('pgNota');
    if (!nota) return;
    nota.dataset.kind = 'off';
    nota.querySelector('.txt').textContent = 'No se pudo cargar el simulador. Revisa tu conexión y recarga la página.';
  }));
  alAcercarse('#modelo', () => cargar(['modelo3d.js']));
})();

// Menú de secciones en pantallas angostas: un botón abre y cierra la lista de enlaces.
(() => {
  const boton = document.getElementById('navToggle');
  const menu = document.getElementById('menu');
  if (!boton || !menu) return;
  const poner = (abierto) => {
    menu.classList.toggle('abierto', abierto);
    boton.setAttribute('aria-expanded', String(abierto));
    boton.setAttribute('aria-label', abierto ? 'Cerrar el menú' : 'Abrir el menú');
  };
  boton.addEventListener('click', () => poner(!menu.classList.contains('abierto')));
  menu.addEventListener('click', (e) => { if (e.target.closest('a')) poner(false); });
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape' && menu.classList.contains('abierto')) { poner(false); boton.focus(); } });
  document.addEventListener('click', (e) => { if (!e.target.closest('.nav')) poner(false); });
})();
