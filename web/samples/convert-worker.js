// Conversión en segundo plano, para que la página no se congele con lotes grandes.
//
// Mensaje de entrada:  { id, buffer }            → el fichero tal cual (WAV/AIFF se leen aquí)
//                      { id, audio }             → audio ya decodificado por el navegador (MP3, FLAC…)
//                      + options (ver ArkAudio.DEFAULTS)
// Respuesta:           { id, wav, info }  |  { id, needsBrowser: true }  |  { id, error }

importScripts('ark-audio.js');

self.onmessage = (e) => {
  const { id, buffer, audio, options } = e.data;
  try {
    const decoded = audio || ArkAudio.decodeFile(buffer);
    if (!decoded) { self.postMessage({ id, needsBrowser: true }); return; }
    const { wav, info } = ArkAudio.convert(decoded, options);
    self.postMessage({ id, wav, info }, [wav]);
  } catch (err) {
    self.postMessage({ id, error: err.message || String(err) });
  }
};
