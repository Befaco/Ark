// ark-audio.js — conversión de samples al formato del ARK (WAV 16 bit, 44.1 kHz, mono/estéreo).
//
// Funciona igual en la página, en un Web Worker (importScripts) y en Node (require).
//
// Cadena:  decodificar (sin tocar la frecuencia) → mezcla a mono (opc.) → remuestreo
//          → recorte de silencios (opc.) → fades (opc.) → normalizar (opc.)
//          → 16 bit con dither TPDF (noise shaping opc.) → WAV
//
// Todo en coma flotante de 64 bit hasta la cuantización final, que se hace una sola vez.
// Si el original ya es 16 bit / 44.1 kHz y no hay ningún proceso, se copia tal cual (bit a bit).

(function (root) {
  'use strict';

  const ARK_RATE = 44100;
  const ARK_MAX_NAME = 29;          // nombre del fichero, con ".wav" (isImportableWav del firmware)
  const ARK_MAX_BANK_NAME = 7;      // BANK.TXT
  const ARK_BANKS = 8;
  const ARK_SAMPLES_PER_BANK = 128;

  // ════════════════════════════════════════════════════════════════════
  // LECTURA: WAV y AIFF a mano (frecuencia exacta, sin remuestreo oculto)
  // ════════════════════════════════════════════════════════════════════

  function fourcc(view, pos) {
    return String.fromCharCode(view.getUint8(pos), view.getUint8(pos + 1),
                               view.getUint8(pos + 2), view.getUint8(pos + 3));
  }

  // Devuelve { sampleRate, channels: [Float64Array...], bitDepth, format, frames } o null si no es WAV/AIFF.
  // Lanza Error si es WAV/AIFF pero con un formato que no sabemos leer.
  function decodeFile(arrayBuffer) {
    if (arrayBuffer.byteLength < 12) return null;
    const view = new DataView(arrayBuffer);
    const id = fourcc(view, 0);
    if ((id === 'RIFF' || id === 'RF64') && fourcc(view, 8) === 'WAVE') return decodeWav(view);
    if (id === 'FORM' && (fourcc(view, 8) === 'AIFF' || fourcc(view, 8) === 'AIFC')) return decodeAiff(view);
    return null;
  }

  function decodeWav(view) {
    let pos = 12, fmt = null, dataPos = -1, dataLen = 0;
    const end = view.byteLength;
    while (pos + 8 <= end) {
      const id = fourcc(view, pos);
      let size = view.getUint32(pos + 4, true);
      const body = pos + 8;
      if (id === 'fmt ') {
        let tag = view.getUint16(body, true);
        const bits = view.getUint16(body + 14, true);
        if (tag === 0xFFFE && size >= 40) tag = view.getUint16(body + 24, true);   // EXTENSIBLE → subformato
        fmt = {
          tag,
          channels: view.getUint16(body + 2, true),
          sampleRate: view.getUint32(body + 4, true),
          blockAlign: view.getUint16(body + 12, true),
          bits,
        };
      } else if (id === 'data') {
        dataPos = body;
        // RF64 pone 0xFFFFFFFF; un WAV truncado puede mentir: nos quedamos con lo que hay
        if (size === 0xFFFFFFFF || body + size > end) size = end - body;
        dataLen = size;
        break;
      }
      pos = body + size + (size & 1);
    }
    if (!fmt) throw new Error('WAV sin chunk fmt');
    if (dataPos < 0) throw new Error('WAV sin chunk data');
    let kind;
    if (fmt.tag === 1) kind = 'int';
    else if (fmt.tag === 3) kind = 'float';
    else throw new Error('WAV comprimido (formato ' + fmt.tag + '), no soportado');
    return readInterleaved(view, dataPos, dataLen, fmt.channels, fmt.bits, fmt.blockAlign,
                           kind, true, fmt.sampleRate);
  }

  // Float de 80 bit (IEEE 754 extended) del COMM de AIFF
  function readExtended(view, pos) {
    const expon = view.getUint16(pos, false);
    const hi = view.getUint32(pos + 2, false);
    const lo = view.getUint32(pos + 6, false);
    if (expon === 0 && hi === 0 && lo === 0) return 0;
    const sign = expon & 0x8000 ? -1 : 1;
    const e = (expon & 0x7FFF) - 16383;
    return sign * (hi * Math.pow(2, e - 31) + lo * Math.pow(2, e - 63));
  }

  function decodeAiff(view) {
    const isAifc = fourcc(view, 8) === 'AIFC';
    let pos = 12, comm = null, dataPos = -1, dataLen = 0;
    const end = view.byteLength;
    while (pos + 8 <= end) {
      const id = fourcc(view, pos);
      let size = view.getUint32(pos + 4, false);
      const body = pos + 8;
      if (id === 'COMM') {
        comm = {
          channels: view.getUint16(body, false),
          bits: view.getUint16(body + 6, false),
          sampleRate: Math.round(readExtended(view, body + 8)),
          compression: isAifc ? fourcc(view, body + 18) : 'NONE',
        };
      } else if (id === 'SSND') {
        const offset = view.getUint32(body, false);
        dataPos = body + 8 + offset;
        if (body + size > end) size = end - body;
        dataLen = size - 8 - offset;
      }
      pos = body + size + (size & 1);
    }
    if (!comm) throw new Error('AIFF sin chunk COMM');
    if (dataPos < 0) throw new Error('AIFF sin chunk SSND');
    const c = comm.compression;
    let kind, little = false, bits = comm.bits;
    if (c === 'NONE' || c === 'twos') kind = 'int';
    else if (c === 'sowt') { kind = 'int'; little = true; }
    else if (c === 'fl32' || c === 'FL32') { kind = 'float'; bits = 32; }
    else if (c === 'fl64' || c === 'FL64') { kind = 'float'; bits = 64; }
    else throw new Error('AIFF comprimido (' + c + '), no soportado');
    const bytes = Math.ceil(bits / 8);
    return readInterleaved(view, dataPos, dataLen, comm.channels, bits, bytes * comm.channels,
                           kind, little, comm.sampleRate);
  }

  function readInterleaved(view, pos, len, nch, bits, blockAlign, kind, little, sampleRate) {
    if (nch < 1) throw new Error('Sin canales');
    if (!sampleRate) throw new Error('Frecuencia de muestreo 0');
    const bytes = Math.ceil(bits / 8);
    if (kind === 'int' && (bytes < 1 || bytes > 4)) throw new Error(bits + ' bit no soportado');
    if (kind === 'float' && bits !== 32 && bits !== 64) throw new Error('float de ' + bits + ' bit no soportado');
    if (!blockAlign) blockAlign = bytes * nch;
    const frames = Math.floor(len / blockAlign);
    const channels = [];
    for (let c = 0; c < nch; c++) channels.push(new Float64Array(frames));
    // Los enteros se leen justificados a la izquierda en el contenedor (p. ej. 20 bit en 24)
    const scale = 1 / Math.pow(2, bytes * 8 - 1);
    for (let i = 0; i < frames; i++) {
      const base = pos + i * blockAlign;
      for (let c = 0; c < nch; c++) {
        const p = base + c * bytes;
        let v;
        if (kind === 'float') {
          v = bits === 32 ? view.getFloat32(p, little) : view.getFloat64(p, little);
        } else if (bytes === 1) {
          // WAV de 8 bit es sin signo; AIFF de 8 bit es con signo
          v = little ? (view.getUint8(p) - 128) * scale : view.getInt8(p) * scale;
        } else if (bytes === 2) {
          v = view.getInt16(p, little) * scale;
        } else if (bytes === 3) {
          const b0 = view.getUint8(p), b1 = view.getUint8(p + 1), b2 = view.getUint8(p + 2);
          let n = little ? (b0 | (b1 << 8) | (b2 << 16)) : (b2 | (b1 << 8) | (b0 << 16));
          if (n & 0x800000) n -= 0x1000000;
          v = n * scale;
        } else {
          v = view.getInt32(p, little) * scale;
        }
        channels[c][i] = v;
      }
    }
    return { sampleRate, channels, bitDepth: bits, format: kind, frames };
  }

  // Para lo que no es WAV/AIFF (MP3, FLAC, OGG, M4A…) usamos el decodificador del navegador,
  // pero averiguando antes la frecuencia original para no remuestrear dos veces.
  // Solo en navegador. Devuelve el mismo formato que decodeFile.
  async function decodeWithBrowser(arrayBuffer) {
    const Ctx = root.OfflineAudioContext || root.webkitOfflineAudioContext;
    if (!Ctx) throw new Error('Este navegador no puede decodificar este formato');
    // decodeAudioData remuestrea a la frecuencia del contexto y no dice cuál era la original,
    // así que la leemos de la cabecera (FLAC/MP3/OGG) y creamos el contexto a esa frecuencia.
    // Si no se puede leer, se decodifica directamente a 44.1 kHz con el remuestreador del navegador.
    let rate = sniffRate(new DataView(arrayBuffer)) || ARK_RATE;
    if (rate < 3000 || rate > 768000) rate = ARK_RATE;
    const ctx = new Ctx(1, 1, rate);
    const buf = await ctx.decodeAudioData(arrayBuffer.slice(0));
    const channels = [];
    for (let c = 0; c < buf.numberOfChannels; c++) channels.push(Float64Array.from(buf.getChannelData(c)));
    return { sampleRate: buf.sampleRate, channels, bitDepth: 0, format: 'decoded', frames: buf.length };
  }

  // Frecuencia original de FLAC / MP3 / OGG Vorbis a partir de la cabecera (0 si no se sabe)
  function sniffRate(view) {
    const n = view.byteLength;
    if (n < 64) return 0;
    const id = fourcc(view, 0);
    if (id === 'fLaC') {
      // STREAMINFO: tras 4 bytes de cabecera de bloque, 10 bytes, luego 20 bits de frecuencia
      const p = 8 + 10;
      return (view.getUint8(p) << 12) | (view.getUint8(p + 1) << 4) | (view.getUint8(p + 2) >> 4);
    }
    if (id === 'OggS') {
      for (let i = 0; i < Math.min(n - 16, 512); i++) {
        if (view.getUint8(i) === 1 && fourcc(view, i + 1) === 'vorb' && view.getUint8(i + 5) === 0x69) {
          return view.getUint32(i + 12, true);
        }
      }
      return 0;
    }
    // MP3: saltar ID3v2 y buscar la primera cabecera de frame
    let p = 0;
    if (id.slice(0, 3) === 'ID3') {
      const sz = ((view.getUint8(6) & 0x7F) << 21) | ((view.getUint8(7) & 0x7F) << 14) |
                 ((view.getUint8(8) & 0x7F) << 7) | (view.getUint8(9) & 0x7F);
      p = 10 + sz;
    }
    for (; p < Math.min(n - 4, p + 65536); p++) {
      if (view.getUint8(p) === 0xFF && (view.getUint8(p + 1) & 0xE0) === 0xE0) {
        const ver = (view.getUint8(p + 1) >> 3) & 3;     // 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5
        const idx = (view.getUint8(p + 2) >> 2) & 3;
        if (ver === 1 || idx === 3) continue;
        const base = [44100, 48000, 32000][idx];
        return ver === 3 ? base : ver === 2 ? base / 2 : base / 4;
      }
    }
    return 0;
  }

  // ════════════════════════════════════════════════════════════════════
  // REMUESTREO: sinc con ventana Kaiser, polifásico exacto para relaciones racionales
  // ════════════════════════════════════════════════════════════════════
  //
  // y(t) = Σ x[k] · h(t − k),   h(x) = 2c · sinc(2c·x) · kaiser(x / halfWidth)
  //
  // c = corte / frecuencia de entrada. Fase lineal y centrada: no añade retardo.
  // Banda de paso hasta el 91 % del Nyquist menor (~20 kHz a 44.1k), banda eliminada desde el
  // Nyquist menor (22.05 kHz a 44.1k) con ATTEN dB: lo que se repliega cae dentro de la banda
  // eliminada, así que no hay aliasing por encima de −ATTEN dB.

  const ATTEN = 120;          // dB en la banda eliminada
  const PASS = 0.91;          // borde de la banda de paso, como fracción del Nyquist menor
  const MAX_PHASES = 4096;    // por encima, tabla sobremuestreada con interpolación lineal

  function gcd(a, b) { while (b) { const t = a % b; a = b; b = t; } return a; }

  function besselI0(x) {
    let sum = 1, term = 1;
    const q = x * x / 4;
    for (let k = 1; k < 200; k++) {
      term *= q / (k * k);
      sum += term;
      if (term < sum * 1e-17) break;
    }
    return sum;
  }

  function kaiserBeta(a) {
    if (a > 50) return 0.1102 * (a - 8.7);
    if (a >= 21) return 0.5842 * Math.pow(a - 21, 0.4) + 0.07886 * (a - 21);
    return 0;
  }

  // Diseño del filtro para una conversión fin → fout. Devuelve la tabla h(j/phases), j = 0..halfWidth·phases
  function designFilter(fin, fout) {
    const nyq = Math.min(fin, fout) / 2;
    const fp = PASS * nyq, fs = nyq;
    const c = (fp + fs) / 2 / fin;                          // corte (ciclos por muestra de entrada)
    const dw = 2 * Math.PI * (fs - fp) / fin;               // banda de transición en rad/muestra de entrada
    const taps = (ATTEN - 7.95) / (2.285 * dw);
    const halfWidth = Math.ceil(taps / 2) + 1;              // en muestras de entrada
    const beta = kaiserBeta(ATTEN);
    const i0b = besselI0(beta);

    const g = gcd(fin, fout);
    const L = fout / g, M = fin / g;
    const exact = L <= MAX_PHASES;
    const phases = exact ? L : MAX_PHASES;

    const size = halfWidth * phases + 2;
    const table = new Float64Array(size);
    for (let j = 0; j < size; j++) {
      const x = j / phases;
      if (x >= halfWidth) { table[j] = 0; continue; }
      const r = x / halfWidth;
      const w = besselI0(beta * Math.sqrt(1 - r * r)) / i0b;
      const a = 2 * c * x;
      const s = a === 0 ? 1 : Math.sin(Math.PI * a) / (Math.PI * a);
      table[j] = 2 * c * s * w;
    }
    return { table, halfWidth, phases, exact, L, M, fin, fout };
  }

  // Remuestrea un canal. Fuera de los bordes la señal se considera 0.
  function resampleChannel(x, f) {
    const n = x.length;
    const outLen = Math.ceil(n * f.fout / f.fin);
    const y = new Float64Array(outLen);
    const { table, halfWidth: hw, phases, L, M } = f;

    if (f.exact) {
      // t = o·M/L → i = floor(o·M/L), p = (o·M) mod L.  h(t − k) = table[|(i − k)·L + p|]
      for (let o = 0; o < outLen; o++) {
        const num = o * M;
        const i = Math.floor(num / L);
        const p = num - i * L;
        const k0 = Math.max(0, i - hw + 1), k1 = Math.min(n - 1, i + hw);
        let acc = 0;
        for (let k = k0; k <= k1; k++) {
          const d = (i - k) * L + p;
          acc += x[k] * table[d < 0 ? -d : d];
        }
        y[o] = acc;
      }
    } else {
      const step = f.fin / f.fout;
      for (let o = 0; o < outLen; o++) {
        const t = o * step;
        const i = Math.floor(t);
        const k0 = Math.max(0, i - hw + 1), k1 = Math.min(n - 1, i + hw);
        let acc = 0;
        for (let k = k0; k <= k1; k++) {
          const pos = Math.abs(t - k) * phases;
          const j = Math.floor(pos);
          const fr = pos - j;
          acc += x[k] * (table[j] + (table[j + 1] - table[j]) * fr);
        }
        y[o] = acc;
      }
    }
    return y;
  }

  function resample(channels, fin, fout) {
    if (fin === fout) return channels.map(ch => Float64Array.from(ch));
    const f = designFilter(fin, fout);
    return channels.map(ch => resampleChannel(ch, f));
  }

  // ════════════════════════════════════════════════════════════════════
  // PROCESOS (en coma flotante)
  // ════════════════════════════════════════════════════════════════════

  function toMono(channels) {
    if (channels.length === 1) return channels;
    const n = channels[0].length, out = new Float64Array(n);
    for (let c = 0; c < channels.length; c++) {
      const ch = channels[c];
      for (let i = 0; i < n; i++) out[i] += ch[i];
    }
    const g = 1 / channels.length;
    for (let i = 0; i < n; i++) out[i] *= g;
    return [out];
  }

  function peakOf(channels) {
    let p = 0;
    for (const ch of channels) for (let i = 0; i < ch.length; i++) { const a = Math.abs(ch[i]); if (a > p) p = a; }
    return p;
  }

  // Recorta silencio al principio/final por debajo de thresholdDb, dejando un margen
  function trimSilence(channels, sampleRate, thresholdDb, marginMs) {
    const th = Math.pow(10, thresholdDb / 20);
    const n = channels[0].length;
    const loud = i => channels.some(ch => Math.abs(ch[i]) > th);
    let a = 0; while (a < n && !loud(a)) a++;
    if (a === n) return channels.map(() => new Float64Array(0));
    let b = n - 1; while (b > a && !loud(b)) b--;
    const m = Math.round(marginMs * sampleRate / 1000);
    a = Math.max(0, a - m); b = Math.min(n - 1, b + m);
    return channels.map(ch => ch.slice(a, b + 1));
  }

  // Fades con curva de medio coseno (sin escalón en la derivada)
  function applyFades(channels, sampleRate, inMs, outMs) {
    const n = channels[0].length;
    const fi = Math.min(n, Math.round(inMs * sampleRate / 1000));
    const fo = Math.min(n, Math.round(outMs * sampleRate / 1000));
    for (const ch of channels) {
      for (let i = 0; i < fi; i++) ch[i] *= 0.5 - 0.5 * Math.cos(Math.PI * i / fi);
      for (let i = 0; i < fo; i++) ch[n - 1 - i] *= 0.5 - 0.5 * Math.cos(Math.PI * i / fo);
    }
  }

  function applyGain(channels, g) {
    for (const ch of channels) for (let i = 0; i < ch.length; i++) ch[i] *= g;
  }

  // ════════════════════════════════════════════════════════════════════
  // CUANTIZACIÓN A 16 BIT con dither TPDF (± 1 LSB) y noise shaping opcional
  // ════════════════════════════════════════════════════════════════════

  // Generador pseudoaleatorio con semilla (xorshift128+ reducido): reproducible en los tests
  function makeRng(seed) {
    let s0 = (seed >>> 0) || 0x9E3779B9, s1 = 0x85EBCA6B ^ s0;
    return function () {
      let x = s0; const y = s1;
      s0 = y; x ^= x << 23; x ^= x >>> 17; x ^= y ^ (y >>> 26); s1 = x;
      return ((s0 + s1) >>> 0) / 4294967296;
    };
  }

  // Filtro de error ponderado (Lipshitz et al., 44.1 kHz): empuja el ruido hacia > 15 kHz
  const SHAPE = [2.033, -2.165, 1.959, -1.590, 0.6149];

  // dither: 'tpdf' | 'none'. shaping: true/false. Devuelve { data: Int16Array por canal, clipped }
  function quantize16(channels, dither, shaping, seed) {
    const rnd = makeRng(seed || 1);
    let clipped = 0;
    const out = channels.map(ch => {
      const q = new Int16Array(ch.length);
      const err = new Float64Array(SHAPE.length);
      for (let i = 0; i < ch.length; i++) {
        let v = ch[i] * 32768;
        if (shaping) for (let k = 0; k < SHAPE.length; k++) v -= SHAPE[k] * err[k];
        const d = dither === 'tpdf' ? rnd() - rnd() : 0;
        let r = Math.round(v + d);
        if (r > 32767) { r = 32767; clipped++; } else if (r < -32768) { r = -32768; clipped++; }
        if (shaping) {
          for (let k = SHAPE.length - 1; k > 0; k--) err[k] = err[k - 1];
          // el error se acota para que un clip no dispare el filtro
          err[0] = Math.max(-4, Math.min(4, r - v));
        }
        q[i] = r;
      }
      return q;
    });
    return { data: out, clipped };
  }

  // ════════════════════════════════════════════════════════════════════
  // ESCRITURA WAV (cabecera mínima de 44 bytes, como la espera el ARK)
  // ════════════════════════════════════════════════════════════════════

  function encodeWav16(int16Channels, sampleRate) {
    const nch = int16Channels.length, frames = int16Channels[0].length;
    const dataLen = frames * nch * 2;
    const buf = new ArrayBuffer(44 + dataLen);
    const v = new DataView(buf);
    const str = (p, s) => { for (let i = 0; i < 4; i++) v.setUint8(p + i, s.charCodeAt(i)); };
    str(0, 'RIFF'); v.setUint32(4, 36 + dataLen, true); str(8, 'WAVE');
    str(12, 'fmt '); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, nch, true);
    v.setUint32(24, sampleRate, true); v.setUint32(28, sampleRate * nch * 2, true);
    v.setUint16(32, nch * 2, true); v.setUint16(34, 16, true);
    str(36, 'data'); v.setUint32(40, dataLen, true);
    let p = 44;
    for (let i = 0; i < frames; i++) for (let c = 0; c < nch; c++) { v.setInt16(p, int16Channels[c][i], true); p += 2; }
    return buf;
  }

  // ════════════════════════════════════════════════════════════════════
  // CONVERSIÓN COMPLETA
  // ════════════════════════════════════════════════════════════════════

  const DEFAULTS = {
    mono: false,             // mezclar a mono
    normalize: false,        // normalizar el pico
    normalizeDb: -0.3,       // pico objetivo (dBFS)
    trim: false,             // recortar silencios
    trimDb: -60,
    trimMarginMs: 2,
    fadeInMs: 0,
    fadeOutMs: 0,
    dither: 'tpdf',          // 'tpdf' | 'none'
    shaping: false,          // noise shaping
    seed: 1,
  };

  // audio: lo que devuelve decodeFile / decodeWithBrowser.
  // Devuelve { wav: ArrayBuffer, info } — info describe lo que se ha hecho, para mostrarlo en la UI.
  function convert(audio, options) {
    const o = Object.assign({}, DEFAULTS, options || {});
    let ch = audio.channels.length > 2 ? audio.channels.slice(0, 2) : audio.channels;
    const info = {
      sourceRate: audio.sampleRate, sourceBits: audio.bitDepth, sourceFormat: audio.format,
      sourceChannels: audio.channels.length, resampled: false, dithered: false,
      gainDb: 0, peakDb: -Infinity, clipped: 0, bitExact: false,
    };

    const processing = o.mono && ch.length > 1 || o.normalize || o.trim || o.fadeInMs > 0 || o.fadeOutMs > 0;
    if (!processing && audio.sampleRate === ARK_RATE && audio.format === 'int' && audio.bitDepth === 16) {
      // Copia exacta: los valores leídos son múltiplos exactos de 1/32768
      const data = ch.map(c => { const q = new Int16Array(c.length); for (let i = 0; i < c.length; i++) q[i] = Math.round(c[i] * 32768); return q; });
      info.bitExact = true;
      info.channels = data.length;
      info.frames = data[0].length;
      info.peakDb = 20 * Math.log10(peakOf(ch) || 1e-12);
      return { wav: encodeWav16(data, ARK_RATE), info };
    }

    if (o.mono) ch = toMono(ch);
    if (audio.sampleRate !== ARK_RATE) { ch = resample(ch, audio.sampleRate, ARK_RATE); info.resampled = true; }
    else ch = ch.map(c => Float64Array.from(c));
    if (o.trim) ch = trimSilence(ch, ARK_RATE, o.trimDb, o.trimMarginMs);
    if (ch[0].length === 0) throw new Error('El sample está vacío (o es todo silencio)');
    if (o.fadeInMs > 0 || o.fadeOutMs > 0) applyFades(ch, ARK_RATE, o.fadeInMs, o.fadeOutMs);

    let peak = peakOf(ch);
    if (o.normalize && peak > 0) {
      // El dither suma hasta ±1 LSB: dejamos ese margen para no recortar
      const target = Math.pow(10, o.normalizeDb / 20) - 2 / 32768;
      const g = target / peak;
      applyGain(ch, g);
      info.gainDb = 20 * Math.log10(g);
      peak *= g;
    }
    info.peakDb = 20 * Math.log10(peak || 1e-12);

    const q = quantize16(ch, o.dither, o.shaping, o.seed);
    info.dithered = o.dither !== 'none';
    info.clipped = q.clipped;
    info.channels = q.data.length;
    info.frames = q.data[0].length;
    return { wav: encodeWav16(q.data, ARK_RATE), info };
  }

  // ════════════════════════════════════════════════════════════════════
  // NOMBRES válidos para el ARK
  // ════════════════════════════════════════════════════════════════════

  // Nombre de fichero seguro: ASCII, sin caracteres raros, ≤ 29 con ".wav"
  function arkFileName(name) {
    let base = String(name).replace(/\.[^.]*$/, '');
    base = base.normalize ? base.normalize('NFD').replace(/[̀-ͯ]/g, '') : base;
    base = base.replace(/[^A-Za-z0-9 _\-+#()]/g, '_').replace(/\s+/g, ' ').trim().replace(/^\.+/, '');
    if (!base) base = 'sample';
    return base.slice(0, ARK_MAX_NAME - 4).trimEnd() + '.wav';
  }

  function arkBankName(name) {
    return String(name).normalize('NFD').replace(/[̀-ͯ]/g, '')
      .replace(/[^\x20-\x7E]/g, '').trim().slice(0, ARK_MAX_BANK_NAME);
  }

  const API = {
    ARK_RATE, ARK_MAX_NAME, ARK_MAX_BANK_NAME, ARK_BANKS, ARK_SAMPLES_PER_BANK, DEFAULTS,
    decodeFile, decodeWithBrowser, sniffRate,
    designFilter, resample, toMono, trimSilence, applyFades, quantize16, encodeWav16,
    convert, arkFileName, arkBankName, peakOf,
  };

  if (typeof module !== 'undefined' && module.exports) module.exports = API;
  else root.ArkAudio = API;
})(typeof self !== 'undefined' ? self : this);
