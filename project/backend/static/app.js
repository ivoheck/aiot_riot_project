import { attachGyroLaser } from './js/gyro.js';

const PDFJS_VERSION = '4.10.38';
const BUTTON_DOUBLE_CLICK_MS = 300;
const status = document.getElementById('upload-status');
const fileInput = document.getElementById('pdf-file');
const emptyState = document.getElementById('empty-state');
const canvas = document.getElementById('pdf-canvas');
const context = canvas.getContext('2d', { alpha: false });
const workspace = document.getElementById('workspace');
const toolbar = document.getElementById('pdf-toolbar');
const pageNumber = document.getElementById('page-num');
const pageCount = document.getElementById('page-count');
const zoomLabel = document.getElementById('zoom-level');
const deviceStatus = document.getElementById('device-status');
const documentName = document.getElementById('document-name');
const eventPanel = document.getElementById('event-panel');
const eventStatus = document.getElementById('event-status');
const gyroData = document.getElementById('gyro-data');
const laser = document.getElementById('laser');
let pdfjs;
let pdfDocument;
let currentPage = 1;
let zoom = 1;
let renderTask;
let renderVersion = 0;
let pressTimeout;
let buttonClickTimer = null;
let ledUpdates = Promise.resolve();
let ledButtonHovered = false;
let ledPulseTimeout;
let ledPulseVersion = 0;
let ledPulseActive = false;
let updateLaserPosition = () => {};

try {
  pdfjs = await import(`https://cdn.jsdelivr.net/npm/pdfjs-dist@${PDFJS_VERSION}/build/pdf.min.mjs`);
  pdfjs.GlobalWorkerOptions.workerSrc =
    `https://cdn.jsdelivr.net/npm/pdfjs-dist@${PDFJS_VERSION}/build/pdf.worker.min.mjs`;
} catch (error) {
  status.textContent = 'PDF.js konnte nicht vom CDN geladen werden. Bitte Internetverbindung prüfen.';
  console.error('PDF.js CDN load failed', error);
}

function showError(message) {
  document.body.classList.remove('presenting');
  status.textContent = message;
  emptyState.hidden = false;
  canvas.hidden = true;
  laser.hidden = true;
  toolbar.hidden = true;
}

async function uploadPdf(file) {
  if (!file) return;
  status.textContent = '';
  if (!pdfjs) {
    showError('Der PDF-Viewer ist nicht verfügbar, weil PDF.js nicht geladen wurde.');
    return;
  }
  if (!file.name.toLowerCase().endsWith('.pdf')) {
    showError('Bitte eine PDF-Datei auswählen.');
    return;
  }
  if (file.size > 50 * 1024 * 1024) {
    showError('Die PDF-Datei darf höchstens 50 MiB groß sein.');
    return;
  }

  documentName.textContent = 'PDF wird hochgeladen …';
  laser.hidden = true;
  try {
    const response = await fetch('/api/pdfs', {
      method: 'POST',
      headers: {
        'Content-Type': 'application/pdf',
        'X-Filename': encodeURIComponent(file.name),
      },
      body: file,
    });
    const result = await response.json();
    if (!response.ok) throw new Error(result.detail || `HTTP ${response.status}`);

    documentName.textContent = result.filename;
    const loadingTask = pdfjs.getDocument(`/api/pdfs/${encodeURIComponent(result.id)}`);
    pdfDocument = await loadingTask.promise;
    currentPage = 1;
    zoom = 1;
    pageCount.textContent = pdfDocument.numPages;
    emptyState.hidden = true;
    canvas.hidden = false;
    toolbar.hidden = false;
    document.body.classList.add('presenting');
    await renderPage();
    updateLaserPosition();
    laser.hidden = false;
  } catch (error) {
    documentName.textContent = 'Noch keine Präsentation geladen';
    showError(`PDF konnte nicht geladen werden: ${error.message}`);
  } finally {
    fileInput.value = '';
  }
}

async function renderPage() {
  if (!pdfDocument) return;
  const version = ++renderVersion;
  if (renderTask) renderTask.cancel();

  try {
    const page = await pdfDocument.getPage(currentPage);
    if (version !== renderVersion) return;
    const natural = page.getViewport({ scale: 1 });
    const padding = document.body.classList.contains('presenting') ? 32 : 48;
    const availableWidth = Math.max(100, workspace.clientWidth - padding);
    const availableHeight = Math.max(100, workspace.clientHeight - padding);
    const fit = Math.min(availableWidth / natural.width, availableHeight / natural.height);
    const viewport = page.getViewport({ scale: fit * zoom });
    const pixelRatio = window.devicePixelRatio || 1;

    canvas.width = Math.floor(viewport.width * pixelRatio);
    canvas.height = Math.floor(viewport.height * pixelRatio);
    canvas.style.width = `${viewport.width}px`;
    canvas.style.height = `${viewport.height}px`;
    zoomLabel.textContent = `${Math.round(zoom * 100)}%`;
    pageNumber.textContent = currentPage;
    document.getElementById('prev').disabled = currentPage <= 1;
    document.getElementById('next').disabled = currentPage >= pdfDocument.numPages;
    renderTask = page.render({
      canvasContext: context,
      viewport,
      transform: pixelRatio === 1 ? null : [pixelRatio, 0, 0, pixelRatio, 0, 0],
    });
    await renderTask.promise;
    updateLaserPosition();
  } catch (error) {
    if (error.name !== 'RenderingCancelledException') {
      showError(`Seite konnte nicht gerendert werden: ${error.message}`);
    }
  } finally {
    if (version === renderVersion) renderTask = null;
  }
}

function renderDevice(device) {
  deviceStatus.replaceChildren();
  const row = document.createElement('div');
  row.className = 'device-row';
  const light = document.createElement('span');
  light.className = `device-light${device.online ? ' online' : ''}`;
  light.setAttribute('aria-label', device.online ? 'verbunden' : 'nicht verbunden');
  const info = document.createElement('span');
  info.className = 'device-info';
  const name = document.createElement('span');
  name.className = 'device-name';
  name.textContent = 'MicroController';
  const ip = document.createElement('span');
  ip.className = 'device-ip';
  ip.textContent = device.ip;
  const connection = document.createElement('span');
  connection.className = `device-state${device.online ? ' online' : ''}`;
  connection.textContent = device.online ? 'online' : 'offline';
  info.append(name, ip);
  row.append(light, info, connection);
  deviceStatus.append(row);
}

async function refreshDevices() {
  try {
    const response = await fetch('/api/device', { cache: 'no-store' });
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    renderDevice(await response.json());
  } catch (error) {
    renderDevice({ ip: 'IP unbekannt', online: false });
    console.error('Could not refresh device list', error);
  }
}

function queueLedUpdate(color, payload) {
  ledUpdates = ledUpdates.then(async () => {
    try {
      const options = { method: 'PUT' };
      if (payload !== undefined) {
        options.headers = { 'Content-Type': 'text/plain' };
        options.body = payload;
      }
      const response = await fetch(`/api/led${color}`, options);
      if (!response.ok) throw new Error(`HTTP ${response.status}`);
    } catch (error) {
      eventStatus.textContent = `LED-Steuerung fehlgeschlagen: ${error.message}`;
      console.error('Could not update LED', error);
    }
  });
  return ledUpdates;
}

function pulseNavigationLed(color) {
  const pulseVersion = ++ledPulseVersion;
  clearTimeout(ledPulseTimeout);
  ledPulseActive = true;
  queueLedUpdate(color).then(() => {
    if (pulseVersion !== ledPulseVersion) return;
    ledPulseTimeout = setTimeout(() => {
      if (pulseVersion !== ledPulseVersion) return;
      ledPulseActive = false;
      if (ledButtonHovered) queueLedUpdate('blue');
      else queueLedUpdate('', '0 0 0');
    }, 1000);
  });
}

const events = new EventSource('/events');
events.addEventListener('device', (event) => {
  renderDevice(JSON.parse(event.data));
});
events.addEventListener('press', (event) => {
  const data = JSON.parse(event.data);
  eventStatus.textContent = `Tastendruck von ${data.source}`;
  eventPanel.classList.add('pressed');
  clearTimeout(pressTimeout);
  pressTimeout = setTimeout(() => eventPanel.classList.remove('pressed'), 300);

  if (buttonClickTimer !== null) {
    clearTimeout(buttonClickTimer);
    buttonClickTimer = null;
    eventStatus.textContent = 'Doppelklick: vorherige Seite';
    changePage(-1);
    return;
  }

  buttonClickTimer = setTimeout(() => {
    buttonClickTimer = null;
    eventStatus.textContent = 'Einzelklick: nächste Seite';
    changePage(1);
  }, BUTTON_DOUBLE_CLICK_MS);
});
updateLaserPosition = attachGyroLaser(events, gyroData, laser, canvas);

for (const button of toolbar.querySelectorAll('button')) {
  button.addEventListener('pointerenter', () => {
    if (ledButtonHovered) return;
    ledButtonHovered = true;
    if (!ledPulseActive) queueLedUpdate('blue');
  });
  button.addEventListener('pointerleave', (event) => {
    if (event.relatedTarget instanceof Element
        && event.relatedTarget.closest('#pdf-toolbar button')) return;
    if (!ledButtonHovered) return;
    ledButtonHovered = false;
    if (!ledPulseActive) queueLedUpdate('', '0 0 0');
  });
}

function changePage(direction) {
  if (!pdfDocument) return;
  const nextPage = currentPage + direction;
  if (nextPage < 1 || nextPage > pdfDocument.numPages) return;
  currentPage = nextPage;
  pulseNavigationLed(direction > 0 ? 'green' : 'red');
  renderPage();
}

document.getElementById('header-choose').addEventListener('click', () => fileInput.click());
document.getElementById('start-choose').addEventListener('click', () => fileInput.click());
fileInput.addEventListener('change', () => uploadPdf(fileInput.files[0]));
document.getElementById('prev').addEventListener('click', () => changePage(-1));
document.getElementById('next').addEventListener('click', () => changePage(1));
document.getElementById('zoom-out').addEventListener('click', () => {
  zoom = Math.max(.5, zoom - .1);
  renderPage();
});
document.getElementById('zoom-in').addEventListener('click', () => {
  zoom = Math.min(3, zoom + .1);
  renderPage();
});
window.addEventListener('keydown', (event) => {
  if (!pdfDocument || event.target instanceof HTMLInputElement) return;
  if (event.key === 'ArrowLeft' || event.key === 'PageUp') {
    changePage(-1);
  } else if (event.key === 'ArrowRight' || event.key === 'PageDown') {
    changePage(1);
  } else if (event.key === '+' || event.key === '=') {
    zoom = Math.min(3, zoom + .1); renderPage();
  } else if (event.key === '-') {
    zoom = Math.max(.5, zoom - .1); renderPage();
  }
});
let resizeTimer;
window.addEventListener('resize', () => {
  clearTimeout(resizeTimer);
  resizeTimer = setTimeout(renderPage, 120);
});
refreshDevices();
setInterval(refreshDevices, 5000);
