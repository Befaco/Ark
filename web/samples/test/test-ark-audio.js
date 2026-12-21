// Test del conversor de samples (ark-audio.js). Sin dependencias:
//
//     node web/samples/test/test-ark-audio.js
//
// Mide en coma flotante (antes de cuantizar) la respuesta en la banda de paso, el aliasing,
// las imágenes al subir de frecuencia y el ruido del remuestreo; y después el dither a 16 bit.

'use strict';
const A = require('../ark-audio.js');

let fails = 0;
function check(name, ok, detail) {
  console.log((ok ? '  ok   ' : '  FALLO ') + name + (detail ? '  — ' + detail : ''));
  if (!ok) fails++;
}
const db = x => 20 * Math.log10(Math.max(x, 1e-300));
const fmt = x => (x >= 0 ? '+' : '') + x.toFixed(2);

function tone(freq, rate, seconds, amp, phase) {
  const n = Math.round(rate * seconds), x = new Float64Array(n);
  for (let i = 0; i < n; i++) x[i] = amp * Math.sin(2 * Math.PI * freq * i / rate + (phase || 0));
  return x;
}

// Ajuste por mínimos cuadrados de a·cos + b·sin + dc a la frecuencia dada, en la zona central
// (lejos de los bordes, donde el filtro ve ceros). Devuelve amplitud y RMS del residuo.
function fit(y, freq, rate) {
  const a0 = Math.floor(y.length * 0.15), a1 = Math.floor(y.length * 0.85);
  let cc = 0, ss = 0, cs = 0, c1 = 0, s1 = 0, n = 0, yc = 0, ys = 0, y1 = 0;
  for (let i = a0; i < a1; i++) {
    const w = 2 * Math.PI * freq * i / rate, c = Math.cos(w), s = Math.sin(w);
    cc += c * c; ss += s * s; cs += c * s; c1 += c; s1 += s; n++;
    yc += y[i] * c; ys += y[i] * s; y1 += y[i];
  }
  // Resolver el sistema 3x3 (Cramer)
  const M = [[cc, cs, c1], [cs, ss, s1], [c1, s1, n]], v = [yc, ys, y1];
  const det = m => m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
  const D = det(M);
  const sol = [0, 1, 2].map(k => det(M.map((row, r) => row.map((x, c) => (c === k ? v[r] : x)))) / D);
  let res = 0;
  for (let i = a0; i < a1; i++) {
    const w = 2 * Math.PI * freq * i / rate;
    const e = y[i] - (sol[0] * Math.cos(w) + sol[1] * Math.sin(w) + sol[2]);
    res += e * e;
  }
  return { amp: Math.hypot(sol[0], sol[1]), resRms: Math.sqrt(res / n) };
}

function rmsMid(y) {
  const a0 = Math.floor(y.length * 0.15), a1 = Math.floor(y.length * 0.85);
  let s = 0; for (let i = a0; i < a1; i++) s += y[i] * y[i];
  return Math.sqrt(s / (a1 - a0));
}

// ── 1. Remuestreo en coma flotante ─────────────────────────────────────

const RATES = [48000, 96000, 88200, 32000, 22050, 11025, 8000, 192000, 44056];

console.log('\n1. Remuestreo → 44.1 kHz (coma flotante, sin cuantizar)\n');
for (const fin of RATES) {
  const f = A.designFilter(fin, 44100);
  console.log(`  ${fin} Hz  (${f.exact ? 'polifásico exacto ' + f.L + '/' + f.M : 'tabla interpolada'}, ${2 * f.halfWidth} coef.)`);
  const nyqOut = Math.min(fin, 44100) / 2;
  const amp = 0.5;

  // Banda de paso: ganancia y pureza (residuo = ruido + distorsión + imágenes del remuestreo)
  let worstGain = 0, worstRes = -Infinity;
  for (const fr of [50, 1000, 5000, 10000, 15000, 18000, 19500].filter(x => x < 0.9 * nyqOut)) {
    const y = A.resample([tone(fr, fin, 0.5, amp)], fin, 44100)[0];
    const r = fit(y, fr, 44100);
    const g = db(r.amp / amp);
    if (Math.abs(g) > Math.abs(worstGain)) worstGain = g;
    worstRes = Math.max(worstRes, db(r.resRms / (amp / Math.SQRT2)));
  }
  check(`    banda de paso: ganancia`, Math.abs(worstGain) < 0.01, `peor ${fmt(worstGain)} dB`);
  check(`    banda de paso: residuo`, worstRes < -110, `peor ${worstRes.toFixed(1)} dB`);

  // Aliasing: tonos por encima del Nyquist de salida tienen que desaparecer
  if (fin > 44100) {
    let worst = -Infinity;
    for (let fr = 22100; fr < fin / 2 * 0.99; fr += Math.max(500, (fin / 2 - 22100) / 12)) {
      const y = A.resample([tone(fr, fin, 0.3, amp)], fin, 44100)[0];
      worst = Math.max(worst, db(rmsMid(y) / (amp / Math.SQRT2)));
    }
    check(`    aliasing (tonos 22.1k–${(fin / 2000).toFixed(0)}k)`, worst < -110, `peor ${worst.toFixed(1)} dB`);
  }
}

// ── 2. Coste ───────────────────────────────────────────────────────────

console.log('\n2. Tiempo\n');
for (const fin of [48000, 96000]) {
  const x = tone(1000, fin, 10, 0.5);
  const t0 = Date.now();
  A.resample([x, x], fin, 44100);
  console.log(`  10 s estéreo ${fin} → 44100: ${Date.now() - t0} ms`);
}

// ── 3. Cuantización a 16 bit ───────────────────────────────────────────

console.log('\n3. 16 bit y dither\n');
{
  // Tono de ~1 LSB: sin dither aparecen armónicos; con TPDF el error no depende de la señal
  const fr = 997, amp = 1.2 / 32768, x = tone(fr, 44100, 4, amp);
  const harm = (dither) => {
    const q = A.quantize16([x], dither, false, 7).data[0];
    const y = Float64Array.from(q, v => v / 32768);
    return db(fit(y, 3 * fr, 44100).amp * 32768);   // 3er armónico en LSB → dB re 1 LSB
  };
  const hNone = harm('none'), hTpdf = harm('tpdf');
  check('3er armónico de un tono de 1 LSB, sin dither', hNone > -20, `${hNone.toFixed(1)} dB re 1 LSB (distorsión)`);
  check('3er armónico de un tono de 1 LSB, con TPDF', hTpdf < -30, `${hTpdf.toFixed(1)} dB re 1 LSB`);

  // Ruido TPDF: ~0.5 LSB RMS (cuantización 1/12 + dither 1/6) → −93.3 dB re seno a fondo
  const s = tone(1000, 44100, 2, 0.5);
  const q = A.quantize16([s], 'tpdf', false, 3).data[0];
  const y = Float64Array.from(q, v => v / 32768);
  const r = fit(y, 1000, 44100);
  const noise = r.resRms * 32768;
  check('ruido TPDF', noise > 0.45 && noise < 0.55, `${noise.toFixed(3)} LSB RMS`);

  // Noise shaping: más ruido total pero mucho menos en la zona media (2–8 kHz)
  const qs = A.quantize16([s], 'tpdf', true, 3).data[0];
  const bandNoise = (qq) => {
    const e = new Float64Array(qq.length);
    for (let i = 0; i < qq.length; i++) e[i] = qq[i] - s[i] * 32768;
    // energía en 2–8 kHz por suma de proyecciones en una rejilla de frecuencias
    let p = 0; for (let f = 2000; f <= 8000; f += 250) p += fit(e, f, 44100).amp ** 2;
    return p;
  };
  const gainMid = 10 * Math.log10(bandNoise(qs) / bandNoise(q));
  check('noise shaping baja el ruido en 2–8 kHz', gainMid < -6, `${gainMid.toFixed(1)} dB`);
}

// ── 4. Lectura de formatos y copia exacta ─────────────────────────────

console.log('\n4. Formatos\n');

function makeWav(channels, rate, bits, float, extensible) {
  const nch = channels.length, n = channels[0].length, bytes = bits / 8;
  const fmtLen = extensible ? 40 : 16, dataLen = n * nch * bytes;
  const buf = new ArrayBuffer(12 + 8 + fmtLen + 8 + dataLen + 26), v = new DataView(buf);
  const str = (p, s) => { for (let i = 0; i < s.length; i++) v.setUint8(p + i, s.charCodeAt(i)); };
  str(0, 'RIFF'); v.setUint32(4, buf.byteLength - 8, true); str(8, 'WAVE');
  // un chunk extra delante para comprobar que se recorren los chunks
  let p = 12;
  str(p, 'fmt '); v.setUint32(p + 4, fmtLen, true);
  v.setUint16(p + 8, extensible ? 0xFFFE : (float ? 3 : 1), true); v.setUint16(p + 10, nch, true);
  v.setUint32(p + 12, rate, true); v.setUint32(p + 16, rate * nch * bytes, true);
  v.setUint16(p + 20, nch * bytes, true); v.setUint16(p + 22, bits, true);
  if (extensible) { v.setUint16(p + 24, 22, true); v.setUint16(p + 26, bits, true); v.setUint16(p + 32, float ? 3 : 1, true); }
  p += 8 + fmtLen;
  str(p, 'LIST'); v.setUint32(p + 4, 18, true); p += 8 + 18;
  str(p, 'data'); v.setUint32(p + 4, dataLen, true); p += 8;
  for (let i = 0; i < n; i++) for (let c = 0; c < nch; c++) {
    const s = channels[c][i];
    if (float) v.setFloat32(p, s, true);
    else if (bits === 16) v.setInt16(p, Math.round(s * 32767), true);
    else if (bits === 24) { const k = Math.round(s * 8388607); v.setUint8(p, k & 255); v.setUint8(p + 1, (k >> 8) & 255); v.setUint8(p + 2, (k >> 16) & 255); }
    p += bytes;
  }
  return buf;
}

function makeAiff16(channels, rate) {
  const nch = channels.length, n = channels[0].length, dataLen = n * nch * 2;
  const buf = new ArrayBuffer(12 + 26 + 16 + dataLen), v = new DataView(buf);
  const str = (p, s) => { for (let i = 0; i < s.length; i++) v.setUint8(p + i, s.charCodeAt(i)); };
  str(0, 'FORM'); v.setUint32(4, buf.byteLength - 8); str(8, 'AIFF');
  str(12, 'COMM'); v.setUint32(16, 18); v.setUint16(20, nch); v.setUint32(22, n); v.setUint16(26, 16);
  // 80 bit extended de la frecuencia
  const e = Math.floor(Math.log2(rate));
  v.setUint16(28, 16383 + e); v.setUint32(30, Math.round(rate / Math.pow(2, e - 31)) >>> 0); v.setUint32(34, 0);
  str(38, 'SSND'); v.setUint32(42, 8 + dataLen); v.setUint32(46, 0); v.setUint32(50, 0);
  let p = 54;
  for (let i = 0; i < n; i++) for (let c = 0; c < nch; c++) { v.setInt16(p, Math.round(channels[c][i] * 32767)); p += 2; }
  return buf;
}

{
  const L = tone(440, 48000, 0.05, 0.7), R = tone(660, 48000, 0.05, -0.4);
  // Valor exacto que tiene que salir: el entero que escribió el generador, leído como k / 2^(bits-1)
  const q = full => s => Math.round(s * full) / (full + 1);
  const cases = [
    ['WAV 16 bit', makeWav([L, R], 48000, 16, false), q(32767)],
    ['WAV 24 bit', makeWav([L, R], 48000, 24, false), q(8388607)],
    ['WAV 32 float', makeWav([L, R], 48000, 32, true), s => Math.fround(s)],
    ['WAV EXTENSIBLE 24 bit', makeWav([L, R], 48000, 24, false, true), q(8388607)],
    ['AIFF 16 bit', makeAiff16([L, R], 48000), q(32767)],
  ];
  for (const [name, buf, expect] of cases) {
    const a = A.decodeFile(buf);
    let err = 0;
    for (let i = 0; i < L.length; i++) err = Math.max(err, Math.abs(a.channels[0][i] - expect(L[i])), Math.abs(a.channels[1][i] - expect(R[i])));
    check(name, a.sampleRate === 48000 && a.channels.length === 2 && a.frames === L.length && err === 0,
      `${a.sampleRate} Hz, ${a.channels.length} ch, error máx ${err}`);
  }

  // 16 bit / 44.1 kHz sin procesos → copia bit a bit
  const src = makeWav([tone(1000, 44100, 0.2, 0.9), tone(300, 44100, 0.2, 0.2)], 44100, 16, false);
  const out = A.convert(A.decodeFile(src));
  const a = new Int16Array(src, src.byteLength - 0.2 * 44100 * 4, 0.2 * 44100 * 2);
  const b = new Int16Array(out.wav, 44);
  let same = a.length === b.length; for (let i = 0; same && i < a.length; i++) same = a[i] === b[i];
  check('16 bit / 44.1 kHz sin procesos: copia exacta', same && out.info.bitExact);

  // Conversión completa: WAV de salida válido para el ARK
  const conv = A.convert(A.decodeFile(cases[1][1]), { mono: true, normalize: true });
  const back = A.decodeFile(conv.wav);
  check('salida 24 bit 48k → mono, 16 bit 44.1k',
    back.sampleRate === 44100 && back.bitDepth === 16 && back.channels.length === 1 && conv.info.clipped === 0,
    `pico ${conv.info.peakDb.toFixed(2)} dBFS, ganancia ${fmt(conv.info.gainDb)} dB`);

  // Normalizar es opcional: por defecto la ganancia no cambia
  const plain = A.convert(A.decodeFile(cases[1][1]));
  check('sin normalizar no cambia la ganancia', plain.info.gainDb === 0);
}

// ── 5. Procesos y nombres ──────────────────────────────────────────────

console.log('\n5. Procesos y nombres\n');
{
  const x = new Float64Array(44100);
  for (let i = 10000; i < 20000; i++) x[i] = 0.5 * Math.sin(i / 10);
  const t = A.trimSilence([x], 44100, -60, 2)[0];
  check('recorte de silencios', Math.abs(t.length - (10000 + 2 * 88)) < 20, `${t.length} muestras`);

  const f = [new Float64Array(1000).fill(1)];
  A.applyFades(f, 44100, 5, 5);
  check('fades', f[0][0] === 0 && f[0][999] === 0 && f[0][500] === 1);

  check('nombre largo y con acentos', A.arkFileName('Caja Ñandú — snare très long name 001.aiff') === 'Caja Nandu _ snare tres l.wav',
    A.arkFileName('Caja Ñandú — snare très long name 001.aiff'));
  check('nombre ≤ 29', A.arkFileName('x'.repeat(80) + '.wav').length === 29);
  check('nombre de banco ≤ 7', A.arkBankName('Drums Ñ 909') === 'Drums N');
}

console.log(fails ? `\n${fails} FALLO(S)\n` : '\nTodo bien\n');
process.exit(fails ? 1 : 0);
