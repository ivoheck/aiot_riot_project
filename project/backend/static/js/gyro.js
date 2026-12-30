/* Gyro values as they arrive from the board over /events. */

const gyro = document.getElementById('gyro');
const laser = document.getElementById('laser');

let lastGyro = null;
let lastX = 50;
let lastY = 50;

const dt = 0.02;                   
const gain = 0.2;                     
const deadband = 30;

const DIM_TIMEOUT_MS = 50;
let dimTimer = null;

function setLaserDimmed(dimmed) {
  laser.classList.toggle('dimmed', dimmed);
}

function resetDimTimer() {
  clearTimeout(dimTimer);
  setLaserDimmed(false); 

  dimTimer = setTimeout(() => {
    setLaserDimmed(true);
  }, DIM_TIMEOUT_MS);
}

function onGyroUpdate(d) {
  gyro.textContent = `gyro #${d.seq}: x ${d.x}  y ${d.y}  z ${d.z}`;

  if (lastGyro !== null) {
    const dy = d.y - lastGyro.y;
    const dz = d.z - lastGyro.z;

    const rateZ = -d.z; 
    const rateY = d.y; 

    lastX = Math.min(100, Math.max(0, lastX + rateZ * gain * dt * (Math.abs(rateZ) > deadband)));
    lastY = Math.min(100, Math.max(0, lastY + rateY * gain * dt * (Math.abs(rateY) > deadband)));
  }

  laser.style.setProperty('--laser-x', `${lastX}%`);
  laser.style.setProperty('--laser-y', `${lastY}%`);

  lastGyro = { x: d.x, y: d.y, z: d.z };
  resetDimTimer();
}

setLaserDimmed(true);

events.addEventListener('gyro', (e) => {
  try {
    const d = JSON.parse(e.data);
    onGyroUpdate(d);
  } catch (err) {
    console.error('Could not pars Gyro-JSON:', err);
  }
});
