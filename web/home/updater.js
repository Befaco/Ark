// ARK firmware update: one button. The flow is the one of the Tesseract Firmware Updater
// (VINIA dynamic/web/updater); teensy.js is an unchanged copy of its file.
// The firmware is in firmware/ on the site: publishing a new one is uploading the file with the
// version in its name (the server caches files for 2 days) and changing manifest.json.
import * as teensy from './teensy.js';

const $ = id => document.getElementById(id);
const ASK_FOR_BOOTLOADER_AFTER_MS = 1000;
const POLL_MS = 250;

let manifest = null;
let blocks = null;   // firmware ready to write
let busy = false;
let continueClick = null;

function log(message, kind = '') {
  const line = document.createElement('div');
  line.className = kind;
  line.textContent = `[${new Date().toLocaleTimeString('en-GB')}] ${message}`;
  $('log').appendChild(line);
}

function setStatus(message, kind = '') {
  $('status').textContent = message;
  $('status').className = 'status ' + kind;
}

function setProgress(done, total) {
  const pct = total ? Math.round(done * 100 / total) : 0;
  $('progress').hidden = false;
  $('progressFill').style.width = pct + '%';
  $('progressPercent').textContent = pct + '%';
}

function setBusy(value) {
  busy = value;
  $('updateBtn').disabled = busy || !blocks;
  $('bootloaderBtn').disabled = busy || !blocks;
}

function showError(e) {
  if (e.name === 'NotFoundError') {
    setStatus('No device selected. Press the button again and choose the ARK in the list.');
    return;
  }
  let message = e.message;
  if (e.name === 'NetworkError' || e.name === 'InvalidStateError') {
    message = 'The ARK is in use by another page or program. Close the File Manager and the Wavetable Converter, then try again.';
  } else if (e.name === 'SecurityError') {
    message = 'The system denied access to the USB device.';
  }
  setStatus(message, 'error');
  log(`${e.name}: ${e.message}`, 'error');
}

// The firmware is read when the page opens: the click on Update must reach the browser's USB
// chooser directly, with no download in between.
async function loadFirmware() {
  const reply = await fetch(manifest.file);
  if (!reply.ok) throw new Error(`Firmware file not found (HTTP ${reply.status})`);
  const { image, used } = teensy.parseHex(await reply.text(), manifest.board);
  const list = teensy.buildBlocks(image);
  log(`${manifest.file}: ${used} bytes, ${list.length} blocks`);
  return list;
}

// Waits for the bootloader. Chrome may not remember the permission for it: then it needs another
// click, because it is a different USB device.
function waitForBootloader() {
  return new Promise(resolve => {
    const start = performance.now();
    const timer = setInterval(async () => {
      const device = await teensy.findBootloader().catch(() => null);
      if (device) {
        finish(device);
      } else if (performance.now() - start > ASK_FOR_BOOTLOADER_AFTER_MS && $('continueBtn').hidden) {
        $('continueBtn').hidden = false;
        $('updateBtn').hidden = true;
        setStatus('One more step: press Continue and select the device in the list. It may appear with no name.');
      }
    }, POLL_MS);

    function finish(device) {
      clearInterval(timer);
      continueClick = null;
      $('continueBtn').hidden = true;
      $('updateBtn').hidden = false;
      resolve(device);
    }

    continueClick = async () => {
      const [device] = await navigator.hid.requestDevice({ filters: [teensy.bootloaderFilter] });
      if (device) finish(device);
      else setStatus('Nothing selected. Press Continue again. If the list is empty, see the help below.');
    };
  });
}

async function flash(device) {
  const usages = device.collections.map(c => `${c.usagePage.toString(16)}:${c.usage.toString(16)}`).join(', ');
  log(`Bootloader: "${device.productName}" usages ${usages}`);
  try {
    teensy.checkBoard(device, manifest.board);
  } catch (e) {
    log(e.message, 'error');
    throw new Error('A different module is connected. This firmware is only for the ARK.');
  }
  setStatus('Updating. Do not disconnect the ARK or close this page…');
  try {
    await teensy.program(device, blocks, setProgress);
  } catch (e) {
    log(e.message, 'error');
    $('help').open = true;
    throw new Error('The update did not finish, but the ARK is not damaged. Press Update now, below, to try again.');
  }
  setStatus(`ARK updated to firmware ${manifest.version}. It is restarting now.`, 'ok');
  log('Update finished', 'ok');
}

async function update() {
  setStatus('Choose the ARK in the list.');
  await teensy.rebootSerial();
  log('Restarting into the bootloader');
  setStatus('Restarting the ARK…');
  await flash(await waitForBootloader());
}

// The ARK does not respond: the user has pressed the program button
async function updateFromBootloader() {
  const [device] = await navigator.hid.requestDevice({ filters: [teensy.bootloaderFilter] });
  if (!device) {
    setStatus('No device selected.');
    return;
  }
  await flash(device);
}

async function run(task) {
  setBusy(true);
  $('progress').hidden = true;
  try {
    await task();
  } catch (e) {
    showError(e);
  } finally {
    setBusy(false);
  }
}

async function init() {
  if (!('serial' in navigator) || !('hid' in navigator)) {
    setStatus('Updating needs Chrome or Edge on a computer.', 'error');
    $('help').hidden = true;
    $('logDetails').hidden = true;
    return;
  }

  $('updateBtn').addEventListener('click', () => run(update));
  $('bootloaderBtn').addEventListener('click', () => run(updateFromBootloader));
  $('continueBtn').addEventListener('click', () => {
    if (continueClick) continueClick().catch(showError);
  });
  window.addEventListener('beforeunload', e => {
    if (busy) e.preventDefault();
  });

  try {
    const reply = await fetch('manifest.json', { cache: 'no-cache' });
    if (!reply.ok) throw new Error(`HTTP ${reply.status}`);
    manifest = await reply.json();
    $('version').textContent = `Firmware ${manifest.version}`;
    blocks = await loadFirmware();
    setStatus('Save your project, connect the ARK by USB and press Update firmware.');
  } catch (e) {
    setStatus('The firmware is not available right now. Please try again later.', 'error');
    log(e.message, 'error');
    $('logDetails').open = true;
  }
  setBusy(false);
}

init();
