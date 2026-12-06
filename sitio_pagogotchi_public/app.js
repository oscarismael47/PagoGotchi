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
