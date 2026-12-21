// Teensy: lectura del .hex y bootloader HalfKay por WebHID
// Formato de bloques y tamaños: mismos valores que teensy_loader_cli (PJRC)

export const VENDOR_ID = 0x16C0;
export const HALFKAY_PID = 0x0478;
const BOOTLOADER_USAGE_PAGE = 0xFF9C;
const SEREMU_USAGE_PAGE = 0xFFC9;
const SEREMU_USAGE = 0x04;
const SEREMU_REBOOT = new Uint8Array([0xA9, 0x45, 0xC2, 0x6B]);   // cores/teensy4/usb.c
const SERIAL_REBOOT_BAUD = 134;

const FLEXSPI_BASE = 0x60000000;   // los .hex de Teensy 4.x empiezan aquí
const BLOCK_SIZE = 1024;
const HEADER_SIZE = 64;
const ERASE_TIMEOUT_MS = 45000;    // los primeros bloques esperan al borrado de la flash
const WRITE_TIMEOUT_MS = 500;
const ERASE_BLOCKS = 5;

export const BOARDS = {
  teensy32: { name: 'Teensy 3.2', codeSize: 262144, flexspi: false },
  teensy40: { name: 'Teensy 4.0', codeSize: 2031616, flexspi: true, bootUsage: 0x24 },   // medido con Vinia
  teensy41: { name: 'Teensy 4.1', codeSize: 8126464, flexspi: true },
};

// Devuelve la imagen de la flash (0xFF donde no hay datos). Lanza un error si el
// archivo está dañado o no es para esta placa: se comprueba antes de tocar el USB.
export function parseHex(text, boardId) {
  const board = BOARDS[boardId];
  if (!board) throw new Error(`Unknown board "${boardId}"`);
  const image = new Uint8Array(board.codeSize).fill(0xFF);
  let base = 0, used = 0, ended = false;

  const lines = text.split(/\r?\n/);
  for (let n = 0; n < lines.length && !ended; n++) {
    const line = lines[n].trim();
    if (!line) continue;
    if (line[0] !== ':' || line.length < 11 || line.length % 2 === 0)
      throw new Error(`Damaged firmware file (line ${n + 1})`);

    const bytes = new Uint8Array((line.length - 1) / 2);
    let sum = 0;
    for (let i = 0; i < bytes.length; i++) {
      const value = parseInt(line.substr(1 + i * 2, 2), 16);
      if (Number.isNaN(value)) throw new Error(`Damaged firmware file (line ${n + 1})`);
      bytes[i] = value;
      sum += value;
    }
    const len = bytes[0];
    if (bytes.length !== len + 5 || (sum & 0xFF) !== 0)
      throw new Error(`Damaged firmware file (line ${n + 1})`);

    const addr = (bytes[1] << 8) | bytes[2];
    const type = bytes[3];
    if (type === 0x00) {
      for (let i = 0; i < len; i++) {
        let target = base + addr + i;
        if (board.flexspi) target -= FLEXSPI_BASE;
        if (target < 0 || target >= board.codeSize)
          throw new Error(`This firmware is not for ${board.name}`);
        image[target] = bytes[4 + i];
      }
      used += len;
    } else if (type === 0x01) {
      ended = true;
    } else if (type === 0x02 && len === 2) {
      base = ((bytes[4] << 8) | bytes[5]) * 16;
    } else if (type === 0x04 && len === 2) {
      base = ((bytes[4] << 8) | bytes[5]) * 65536;
    }
  }
  if (!ended) throw new Error('Incomplete firmware file');
  if (!used) throw new Error('Empty firmware file');
  return { image, used };
}

// Bloques a escribir. Los vacíos se saltan, salvo el primero, que borra la flash.
export function buildBlocks(image) {
  const blocks = [];
  for (let addr = 0; addr < image.length; addr += BLOCK_SIZE) {
    const data = image.subarray(addr, addr + BLOCK_SIZE);
    if (addr === 0 || data.some(b => b !== 0xFF)) blocks.push({ addr, data });
  }
  return blocks;
}

function makeReport(addr, data) {
  const report = new Uint8Array(HEADER_SIZE + BLOCK_SIZE);
  report[0] = addr & 0xFF;
  report[1] = (addr >> 8) & 0xFF;
  report[2] = (addr >> 16) & 0xFF;
  if (data) report.set(data, HEADER_SIZE);
  return report;
}

const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));

// El bootloader rechaza escrituras mientras graba: se reintenta hasta el tiempo límite
async function writeReport(device, report, timeoutMs) {
  const end = performance.now() + timeoutMs;
  let lastError = null;
  while (performance.now() < end) {
    const left = end - performance.now();
    let timer;
    const timeout = new Promise((_, reject) => {
      timer = setTimeout(() => reject(new Error('timeout')), left);
    });
    try {
      await Promise.race([device.sendReport(0, report), timeout]);
      return;
    } catch (e) {
      lastError = e;
    } finally {
      clearTimeout(timer);
    }
    await sleep(10);
  }
  throw new Error(`Teensy is not responding (${lastError ? lastError.message : 'timeout'})`);
}

export const bootloaderFilter = { vendorId: VENDOR_ID, productId: HALFKAY_PID };
export const seremuFilter = { vendorId: VENDOR_ID, usagePage: SEREMU_USAGE_PAGE, usage: SEREMU_USAGE };

export function isBootloader(device) {
  return device.vendorId === VENDOR_ID && device.productId === HALFKAY_PID;
}

// El uso HID del bootloader indica el modelo. Las placas sin bootUsage aún no se han medido.
export function checkBoard(device, boardId) {
  const board = BOARDS[boardId];
  const collection = device.collections.find(c => c.usagePage === BOOTLOADER_USAGE_PAGE);
  const usage = collection ? collection.usage : null;
  const known = Object.values(BOARDS).find(b => b.bootUsage === usage);
  if ((known && known !== board) || (board.bootUsage && usage !== board.bootUsage))
    throw new Error(`This firmware is for ${board.name}, but a different board is connected`);
}

export async function findBootloader() {
  const devices = await navigator.hid.getDevices();
  return devices.find(isBootloader) || null;
}

// Firmware con interfaz "serial emulation" (USB_MIDI, USB_RAWHID...)
export async function rebootSeremu(device) {
  await device.open();
  try {
    await device.sendFeatureReport(0, SEREMU_REBOOT);
  } finally {
    await device.close().catch(() => {});
  }
}

// Firmware con puerto serie USB (USB_SERIAL, USB_MIDI_SERIAL...)
export async function rebootSerial() {
  const port = await navigator.serial.requestPort({ filters: [{ usbVendorId: VENDOR_ID }] });
  await port.open({ baudRate: SERIAL_REBOOT_BAUD });
  await sleep(100);
  await port.close().catch(() => {});
}

// Graba los bloques y arranca el firmware nuevo
export async function program(device, blocks, onProgress) {
  if (!device.opened) await device.open();
  try {
    for (let i = 0; i < blocks.length; i++) {
      const timeout = i < ERASE_BLOCKS ? ERASE_TIMEOUT_MS : WRITE_TIMEOUT_MS;
      await writeReport(device, makeReport(blocks[i].addr, blocks[i].data), timeout);
      onProgress(i + 1, blocks.length);
    }
    // Dirección 0xFFFFFF = fin. El aparato se reinicia y puede no llegar a responder.
    await writeReport(device, makeReport(0xFFFFFF, null), WRITE_TIMEOUT_MS).catch(() => {});
  } finally {
    await device.close().catch(() => {});
  }
}
