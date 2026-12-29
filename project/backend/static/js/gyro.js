/* Gyro values as they arrive from the board over /events. */

const gyro = document.getElementById('gyro');
const laser = document.getElementById('laser');

let lastGyro = null;
let lastX = 50;
let lastY = 50;

function onGyroUpdate(d) {
  gyro.textContent = `gyro #${d.seq}: x ${d.x}  y ${d.y}  z ${d.z}`;

  if (lastGyro !== null) {
    const dx = d.x - lastGyro.x;
    const dy = d.y - lastGyro.y;
    const dz = d.z - lastGyro.z;

    lastX = Math.min(100, Math.max(0, lastX + dx));
    lastY = Math.min(100, Math.max(0, lastY + dy));
  }

  laser.style.setProperty('--laser-x', `${lastX}%`);
  laser.style.setProperty('--laser-y', `${lastY}%`);

  lastGyro = { x: d.x, y: d.y, z: d.z };
}

events.addEventListener('gyro', (e) => {
  try {
    const d = JSON.parse(e.data);
    onGyroUpdate(d);
  } catch (err) {
    console.error('Could not pars Gyro-JSON:', err);
  }
});
