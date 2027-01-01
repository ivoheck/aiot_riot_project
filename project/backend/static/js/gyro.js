const DT = 0.02;
const GAIN = 0.2;
const DEADBAND = 30;
const DIM_TIMEOUT_MS = 50;

export function attachGyroLaser(events, gyroData, laser, canvas) {
  let lastGyro = null;
  let lastX = 50;
  let lastY = 50;
  let dimTimer;

  function updatePosition() {
    const bounds = canvas.getBoundingClientRect();
    laser.style.setProperty('--laser-x', `${bounds.left + bounds.width * lastX / 100}px`);
    laser.style.setProperty('--laser-y', `${bounds.top + bounds.height * lastY / 100}px`);
  }

  function setDimmed(dimmed) {
    laser.classList.toggle('dimmed', dimmed);
  }

  function handleGyroEvent(event) {
    try {
      const data = JSON.parse(event.data);
      if (![data.seq, data.x, data.y, data.z].every(Number.isFinite)) {
        throw new Error('Invalid gyro data');
      }

      gyroData.textContent = `Gyro #${data.seq}: x ${data.x} · y ${data.y} · z ${data.z}`;

      if (lastGyro !== null) {
        const rateZ = -data.z;
        const rateY = data.y;
        lastX = Math.min(100, Math.max(0, lastX + rateZ * GAIN * DT * (Math.abs(rateZ) > DEADBAND)));
        lastY = Math.min(100, Math.max(0, lastY + rateY * GAIN * DT * (Math.abs(rateY) > DEADBAND)));
      }

      updatePosition();
      lastGyro = data;

      clearTimeout(dimTimer);
      setDimmed(false);
      dimTimer = setTimeout(() => setDimmed(true), DIM_TIMEOUT_MS);
    } catch (error) {
      console.error('Could not parse gyro event:', error);
    }
  }

  setDimmed(true);
  events.addEventListener('gyro', handleGyroEvent);
  return updatePosition;
}
