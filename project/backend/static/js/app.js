const status = document.getElementById('status');
const blueHover = document.getElementById('blue-hover');
const events = new EventSource('/events');
let ledUpdates = Promise.resolve();

async function setLed(path, payload) {
  const options = { method: 'PUT' };
  if (payload !== undefined) {
    options.headers = { 'Content-Type': 'text/plain' };
    options.body = payload;
  }
  try {
    const response = await fetch('/api/led' + path, options);
    if (!response.ok) {
      throw new Error('HTTP ' + response.status);
    }
  } catch (error) {
    status.textContent = 'LED control failed: ' + error.message;
  }
}

function queueLedUpdate(path, payload) {
  ledUpdates = ledUpdates.then(() => setLed(path, payload));
}

blueHover.addEventListener('pointerenter', () => queueLedUpdate('blue'));
blueHover.addEventListener('pointerleave', () => queueLedUpdate('', '0 0 0'));

events.addEventListener('press', (e) => {
  document.body.classList.add('pressed');
  status.textContent = 'pressed by ' + JSON.parse(e.data).source;
  setTimeout(() => document.body.classList.remove('pressed'), 300);
});
