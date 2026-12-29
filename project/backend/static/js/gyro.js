/* Gyro values as they arrive from the board over /events. */

const gyro = document.getElementById('gyro');

events.addEventListener('gyro', (e) => {
  const d = JSON.parse(e.data);
  gyro.textContent = `gyro #${d.seq}: x ${d.x}  y ${d.y}  z ${d.z}`;

  const laser = document.getElementById('laser');
  laser.style.setProperty('--laser-x', '25%');
  laser.style.setProperty('--laser-y', '75%');
});
