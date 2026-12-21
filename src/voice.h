#ifndef voice_h
#define voice_h 1
#include <Audio.h>

#include "SimplePlayback.h"
#include "acid.h"
#include "synth_dc_exponential.h"
#include "synth_wavetable_morph.h"
#include "synth_fm4.h"
#include "synth_modalvoice.h"
#include "synth_vosim.h"
#include "AudioSynthBassDrum.h"
#include "effect_pitchshift_improved.h"
#include "AudioSampleCapture.h"
#include "AudioEffectSaturation.h"
#include "effect_freqshift.h"
#include "EffectReverbFDN.h"
#include "AudioSynthAnalogSnare.h"
#include "filter_biquad_df2t.h"
#include "synth_karplusstrong_v2.h"
#include "AudioSynthGranular.h"


const float semiTone = 1.0f / 60.0f;

// bits de getInfo(), se guardan en deviceInfo[] y fxInfo[] al crear el device
constexpr uint16_t IS_DEVICE        = 1 << 0;  // hay device/fx en el track
constexpr uint16_t IS_CV            = 1 << 1;  // sale directo a la salida física, sin vca
constexpr uint16_t IS_STEREO        = 1 << 2;
constexpr uint16_t IS_CHORDS        = 1 << 3;  // polifónico, manda getChord() por midi
constexpr uint16_t IS_PSRAM_SAMPLER = 1 << 4;  // usa slots de samples en psram
constexpr uint16_t IS_MIDI_ONLY     = 1 << 5;  // no tiene audio, solo genera midi
constexpr uint16_t IS_ONE_PAGE      = 1 << 6;  // no se dibujan los círculos de página
constexpr uint16_t NEEDS_TEMPO      = 1 << 7;  // recibe tempo__
constexpr uint16_t NEEDS_UPDATE     = 1 << 8;  // recibe update__ en cada tic de la rejilla recta, con val = tic en un ciclo de 3 negras (1..72)
constexpr uint16_t NEEDS_NOTES      = 1 << 9;  // hay que mandarle las notas
constexpr uint16_t NEEDS_OUT_NUMBER = 1 << 10; // recibe output__ para la calibración
constexpr uint16_t NO_SCOPE         = 1 << 11; // sin osciloscopio de device
constexpr uint16_t DIRECT_PLOCKS    = 1 << 12; // los plocks van a setParam sin esperar al noteOn
constexpr uint16_t ASSIGN_OUTPUT    = 1 << 13; // al crearlo se abre el menú de salida física
constexpr uint16_t IS_RAW           = 1 << 14; // sin vca (suena sin notas): el mute corta su salida con mute__

class SynthVoice
{
  public:

    virtual AudioStream& getOutputStream() = 0;
    virtual AudioStream& getOutputStream2() { return getOutputStream(); }
    virtual AudioStream& getInputStream() { return getOutputStream(); };
    virtual AudioStream& getInputStream2() { return getInputStream(); }
   
    // para los silde y el slew
    enum param_
    {
      slideTime__ = 10,
      tempo__ = 11,
      track__ = 12,
      output__ = 13,
      update__ = 14,
      vel2vol__ = 15,
      mute__ = 16,     // solo devices IS_RAW: 1 = salida cortada (track en mute), 0 = suena
      reload__ = 17,   // samplers: el sample pool ha cargado un sample en el slot val
    };

    virtual ~SynthVoice(){};
    virtual void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide) = 0;
    virtual void noteOff(/*void*/) = 0;
    virtual void setParam(uint8_t param, uint8_t val) = 0;
    virtual bool isPlaying(void) = 0;
    virtual uint16_t getInfo() const = 0; // bits IS_*, NEEDS_*...
    virtual modData2 defParamSet(uint8_t track, uint8_t param) = 0;

    virtual uint8_t getConstModParams() const {return 0;}
    virtual int8_t getVal() const {return 0;}
    virtual chord4 getChord() const { chord4 result; return result;}
};

// salida de los devices IS_MIDI_ONLY: no se conecta nunca, así que la librería
// no llama a su update() y no gasta bloques ni cpu
class AudioNull : public AudioStream
{
  public:
    AudioNull() : AudioStream(0, NULL) {}
    void update(void) override {}
};
AudioNull audioNull;

#include "multiOsc.h"


/*
class DumbDevice final : public SynthVoice
{

  private:
    AudioAmplifier amp;
 
  public:
    ~DumbDevice();
    AudioStream& getOutputStream(void) {AudioStream& result {amp}; return result;};

    DumbDevice();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)MIDIvel;
      (void)slide;
    }

    // máximo 8 parámetros:
    enum param
    {
      freq,

      
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        default:
          break;
      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return false;};

};

FLASHMEM DumbDevice::DumbDevice() 
{
  // aqui ajustes o inicializaciones si fueran necesarias
}

FLASHMEM DumbDevice::~DumbDevice(){}

FLASHMEM modData2 DumbDevice::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    
  }
  return result;
}
*/

class KickDrum final : public SynthVoice
{
    AudioSynthWaveformModulated osc1; 
    AudioSynthWaveformDc dc;
    AudioFilterStateVariable filt;
    AudioEffectExpEnvelope modEnv; // filter & pitch
    AudioEffectExpEnvelope ampEnv; // waveformDecay
    AudioAmplifier freqModAmp;
    AudioAmplifier filtModAmp;

    const short wave_type[4] = {
    WAVEFORM_SINE,
    WAVEFORM_TRIANGLE,
    WAVEFORM_SAWTOOTH,
    WAVEFORM_SQUARE
    };

  private:

    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    AudioConnection cord7;

    uint8_t waveFormMemory = 0;
    float frequency;

  public:
    ~KickDrum();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};

    KickDrum();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;  // parámetro no usado intencionalmente
      (void)slide;     // parámetro no usado intencionalmente
      AudioNoInterrupts();
      osc1.begin(volumeTable[MIDIvel], frequency, wave_type[waveFormMemory]);
      modEnv.noteOn();
      ampEnv.noteOn();
      AudioInterrupts();
    }

    enum param_
    {
      freq,
      waveform, 
      filtFrq,
      filtRes,
      ampEnvDecay,
      modEnvDecay,
      modToFreq,
      modToFilt, 
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case freq:
          frequency = tuneTable[val];
          break;
        case waveform:
          waveFormMemory = constrain(val, 0, 3);
          break;
        case filtFrq:
          filt.frequency(filterTable[val]);
          break;
        case filtRes:
          filt.resonance(val * (4.3f / 127.0f) + 0.7f);
          break;
        case ampEnvDecay:
          ampEnv.decay(decayTable[val]); 
          break;
        case modEnvDecay:
          modEnv.decay(decayTable[val]);
          break;
        case modToFreq:
          freqModAmp.gain(val * (1.0f / 127.0f)); // podria ser volume table?
          break;
        case modToFilt:
          filtModAmp.gain(val * (1.0f / 127.0f));
          break;

      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }

};

FLASHMEM KickDrum::KickDrum() :
cord1(osc1, 0, filt, 0), 
cord2(filt, 0, ampEnv, 0), 
cord3(dc, 0, modEnv, 0), 
cord4(modEnv, 0, filtModAmp, 0),
cord5(filtModAmp, 0, filt, 1),
cord6(modEnv, 0, freqModAmp, 0),
cord7(freqModAmp, 0, osc1, 0)
{
  osc1.begin(0);
  osc1.frequencyModulation(7.0);

  filt.octaveControl(7.0);

  dc.amplitude(1.0);

  ampEnv.attack(1.0);
  ampEnv.sustain(0.0);
  ampEnv.hold(0.0);

  modEnv.attack(1.0);
  modEnv.sustain(0);
  modEnv.hold(0);
}

FLASHMEM KickDrum::~KickDrum(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 KickDrum::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case freq:
      result.defVal = 36; // C1
      result.amount = 100;
      break;
  
    case ampEnvDecay:
      result.defVal = 55; 
      break;
    case filtFrq:
      result.defVal = 36; 
      break;
  
    case modEnvDecay:
      result.defVal = 20; 
      break;
    case modToFreq:
      result.defVal = 30; 
      break;
    case modToFilt:
      result.defVal = 30; 
      break;
  }
  return result;
}

class TomDrumNew final : public SynthVoice
{

  private:
    AudioSynthSimpleDrum osc1;
    AudioAmplifier amp;
    AudioConnection cord1;
    AudioConnection cord2;
    // aqui ponemos también variables si fueran necesarias,
    // ya que hay que tener en cuenta que en mi secuenciador
    // los 8 parámetros de SynthVoice se mandan antes de cada noteOn, siempre, 
    // entonces, si algun parámetro requiere mucho cálculo en vez de aplicarlo cada vez
    // lo guardamos en memoria
    // por ejemplo :
    // unit8_t variable_declicada
    // y en setParam comprobamos if (val != variable_delicada) procesamos val 

  public:
    ~TomDrumNew();
    AudioStream& getOutputStream(void) {AudioStream& result {amp}; return result;};

    TomDrumNew();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)slide;
      amp.gain(volumeTable[MIDIvel]); // la tabla volumeTable tiene 128 floats
      // que van de 0 a 1.0 con una curva de respuesta
      // también tenemos una tabla para la afinación float tuneTable[128]
      // con la afinacion de las notas midi
      osc1.noteOn();
    }

    // máximo 8 parámetros:
    enum param_
    {
      freq,
      level,
      ampEnvDecay,
      modToFreq,
      // delicada
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case freq:
          osc1.frequency(tuneTable[val]);
          break;
        case level:
          osc1.secondMix(volumeTable[val]);
          break;
        case ampEnvDecay:
          osc1.length(decayTable[val + 7]);
          break;
        case modToFreq:
          osc1.pitchMod(val / 126.0f);
          break;
        // case delicada:
          // comprobamos si hay diferencia entre val y variable_declicada
          // solo si lo hay guardamos la variable para el futuro y aplicamos
          // ...
        
      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_ONE_PAGE; }

};

FLASHMEM TomDrumNew::TomDrumNew() :
cord1(osc1, 0, amp, 0) 
{
  // aqui ajustes o inicializaciones si fueran necesarias
}

FLASHMEM TomDrumNew::~TomDrumNew(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 TomDrumNew::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case freq:
      // el valor por defecto es result.defVal
      result.defVal = 60; // C1
      result.source = TRACK_NOTE_1 + track;
      result.amount = 100;
      break;
    case level:
      result.defVal = 64;
      // también podemos asignar modulación por defecto
      // esta modulación ocurrirá en el secuenciador antes de proporcionar los 'val' en setParam,
      // con esto el 'modulation source' de este parámetro será la velocidad del canal:
      // result.source = TRACK_VELOCITY_1 + track;
      // también tenemos disponible TRACK_NOTE_1 si queremos que la nota midi module algo,
      // el 'amount' de modulacion puede ser de -100%% a +100%
      // result.amount = 50;
      break;
    case ampEnvDecay:
      result.defVal = 48; 
      break;
    
    case modToFreq:
      result.defVal = 70; 
      break;
    
  }
  return result;
}

class NoiseSynth final : public SynthVoice
{
    AudioSynthNoiseWhite noise;
    AudioMixer4 mix;  
    AudioFilterStateVariable filt;
    AudioEffectExpEnvelope ampEnv; 
    AudioEffectExpEnvelope modEnv; 
    AudioSynthWaveformDc dc;

  private:

    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    AudioConnection cord7;

  public:
    ~NoiseSynth();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};

    NoiseSynth();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)slide;
      
      noise.amplitude(volumeTable[MIDIvel]);
      modEnv.noteOn();
      ampEnv.noteOn();
    }

    enum param_
    {
      filtFrq,
      filtRes,
      modToFilt,
      filtMode,

      ampEnvAttack,
      ampEnvDecay,
      modEnvAttack,
      modEnvDecay,

    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case filtFrq:
          filt.frequency(filterTable[val]);
          break;
        case filtRes:
          filt.resonance(val * (4.3f / 127.0f) + 0.7f);
          break;
        case modToFilt:
          dc.amplitude(volumeTableBipolar[val]);
          break;
        case filtMode:
          if (val <= 63) {
            // Transición de LP a BP (val: 0-63)
            float crossfade = val / 63.0f;
            mix.gain(0, 1.0f - crossfade);  // LP: de 1.0 a 0.0
            mix.gain(1, crossfade);         // BP: de 0.0 a 1.0
            mix.gain(2, 0.0f);              // HP: siempre 0
          } else {
            // Transición de BP a HP (val: 63-126)
            float crossfade = (val - 63) / 63.0f;
            mix.gain(0, 0.0f);              // LP: siempre 0
            mix.gain(1, 1.0f - crossfade);  // BP: de 1.0 a 0.0
            mix.gain(2, crossfade);         // HP: de 0.0 a 1.0
          }
          break;
        case ampEnvAttack:
          ampEnv.attack(decayTable[val]); 
          break;
        case ampEnvDecay:
          ampEnv.decay(decayTable[val]); 
          break;
        case modEnvAttack:
          modEnv.attack(decayTable[val]);
          break;
        case modEnvDecay:
          modEnv.decay(decayTable[val]);
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM NoiseSynth::NoiseSynth() :
cord1(noise, 0, filt, 0), 
cord2(filt, 0, mix, 0),
cord3(filt, 1, mix, 1),
cord4(filt, 2, mix, 2),
cord5(mix, 0, ampEnv, 0),
cord6(dc, 0, modEnv, 0),
cord7(modEnv, 0, filt, 1)
{ 
  noise.amplitude(1.0);

  filt.octaveControl(7.0);

  ampEnv.sustain(0.0);
  ampEnv.hold(0.0);

  modEnv.sustain(0);
  modEnv.hold(0);
}

FLASHMEM NoiseSynth::~NoiseSynth(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 NoiseSynth::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;  // parámetro no usado intencionalmente
  modData2 result;
  switch(param)
  {
    case ampEnvDecay:
      result.defVal = 40; 
      break;
    case filtFrq:
      result.defVal = 65; 
      break;
    case filtRes:
      result.defVal = 35; 
      break;
    case modEnvDecay:
      result.defVal = 30; 
      break;
    case modToFilt:
      result.defVal = 100; 
      break;
    
  }
  return result;
}

class HiHat final : public SynthVoice
{
    AudioSynthNoiseWhite noise;
    AudioSynthWaveformModulated osc1; 
    AudioSynthWaveform osc2; 
    AudioMixer4 mix;  
    AudioFilterStateVariable filt;
    AudioEffectExpEnvelope ampEnv; 
    AudioEffectExpEnvelope modEnv; 
    AudioEffectExpEnvelope noiseEnv; 
    AudioAmplifier out;

  private:

    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    AudioConnection cord7;
    AudioConnection cord8;
    int8_t osc2pitch = 7;

  public:
    ~HiHat();
    AudioStream& getOutputStream(void) {AudioStream& result {out}; return result;};

    HiHat();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)slide;
      osc1.frequency(tuneTable[MIDInote]);
      const int8_t modPitch = constrain(MIDInote + osc2pitch, 0, 127);
      osc2.frequency(tuneTable[modPitch]);
      mix.gain(0, volumeTable[MIDIvel]);
      mix.gain(1, volumeTable[MIDIvel]);
      modEnv.noteOn();
      ampEnv.noteOn();
      noiseEnv.noteOn();
    }

    enum param_
    {
      freq,
      noiseLevel, 
      fmAmount,
      modEnvDecay,
      ampEnvDecay,
      noiseEnvDecay, 
      filtFrq,
      filtRes,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case filtFrq:
          filt.frequency(filterTable[val]);
          break;
        case filtRes:
          filt.resonance(val * (4.3f / 127.0f) + 0.7f);
          break;
        case noiseLevel:
          noise.amplitude(volumeTable[val]);
          break;
        case ampEnvDecay:
          ampEnv.decay(decayTable[val]); 
          break;
        case freq:
          osc2pitch = val - 63;
          break;
        case modEnvDecay:
          modEnv.decay(decayTable[val]);
          break;
        case noiseEnvDecay:
          noiseEnv.decay(decayTable[val]);
          break;
        case fmAmount:
          osc2.amplitude(val * (1.0f / 127.0f));
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM HiHat::HiHat() :
cord1(noise, 0, noiseEnv, 0), 
cord2(noiseEnv, 0, mix, 0),
cord3(osc1, 0, ampEnv, 0), 
cord4(ampEnv, 0, mix, 1),
cord5(mix, 0, filt, 0), 
cord6(osc2, 0, modEnv, 0),
cord7(modEnv, 0, osc1, 0),
cord8(filt, 1, out, 0)
{
  osc1.begin(0);
  osc1.frequencyModulation(5.0);
  osc1.amplitude(1.0);

  osc2.begin(0);
  
  noise.amplitude(1.0);

  filt.octaveControl(7.0);

  ampEnv.attack(1.0);
  ampEnv.sustain(0.0);
  ampEnv.hold(0.0);

  noiseEnv.attack(1.0);
  noiseEnv.sustain(0);
  noiseEnv.hold(0);

  modEnv.attack(1.0);
  modEnv.sustain(0);
  modEnv.hold(0);
}

FLASHMEM HiHat::~HiHat(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 HiHat::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;  // parámetro no usado intencionalmente
  modData2 result;
  switch(param)
  {
    case freq:
      result.defVal = 70;
      break;
    case noiseEnvDecay:
      result.defVal = 30; 
      break;
    case ampEnvDecay:
      result.defVal = 20; 
      break;
    case filtFrq:
      result.defVal = 70; 
      break;
    case filtRes:
      break;
    case modEnvDecay:
      result.defVal = 10; 
      break;
    case fmAmount:
      result.defVal = 64; 
      break;
    case noiseLevel:
      result.defVal = 25; 
      break;
  }
  return result;
}

class Cymbal final : public SynthVoice
{   
    AudioSynthWaveform osc1; 
    AudioSynthWaveform osc2; 
    AudioSynthWaveform osc3; 
    AudioSynthWaveform osc4; 
    AudioSynthNoiseWhite noise1;
    AudioMixer4 mixA;  // osc1-4
    AudioMixer4 mixB;  // mixA + noise
    AudioEffectExpEnvelope ampEnv; 
    AudioFilterStateVariable filt;

  private:

    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    AudioConnection cord7;
    AudioConnection cord8;

    uint8_t pitch;

  public:
    ~Cymbal();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};

    Cymbal();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)MIDIvel;
      (void)slide;
      ampEnv.noteOn();
    }

    enum param_
    {
      freq,
      spread,
      noise,
      ampEnvDecay,

      filtFrq,
      filtRes,
      ampEnvAttack,
      amp
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case freq:
          pitch = val;
          break;
        case spread:
          {
            val += 64;
            const float pitchSpread = val * (0.1f / 127.0f);
            const float basePitch = eighth_tone_table[pitch] * 2000.0f;
            osc1.frequency(basePitch);
            osc2.frequency(basePitch * (1.0f + pitchSpread));
            osc3.frequency(basePitch * (1.0f + (pitchSpread * 2.0f)));
            osc4.frequency(basePitch * (1.0f + (pitchSpread * 3.0f)));
          }
          break;
        case noise:
          noise1.amplitude(volumeTable[val]);
          break;
        case ampEnvDecay:
          ampEnv.decay(decayTable[val]); 
          break;
        case filtFrq:
          filt.frequency(filterTable[val + 27]);
          break;
        case filtRes:
          filt.resonance(val * (4.3f / 127.0f) + 0.7f);
          break;
         case ampEnvAttack:
          ampEnv.attack(decayTable[val]); 
          break;
        case amp:
          const float amp1 = volumeTable[val] * 0.5f;
          mixA.gain(0, amp1);
          mixA.gain(1, amp1);
          mixA.gain(2, amp1);
          mixA.gain(3, amp1);
          mixB.gain(1, amp1); // noise
          break;
       
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM Cymbal::Cymbal() :
cord1(osc1, 0, mixA, 0), 
cord2(osc2, 0, mixA, 1),
cord3(osc3, 0, mixA, 2),
cord4(osc4, 0, mixA, 3),
cord5(noise1, 0, mixB, 1),
cord6(mixA, 0, mixB, 0),
cord7(mixB, 0, filt, 0), 
cord8(filt, 2, ampEnv, 0)

{
  osc1.begin(0.4, 1000, WAVEFORM_SQUARE);
  osc2.begin(0.4, 1000, WAVEFORM_SQUARE);
  osc3.begin(0.4, 1000, WAVEFORM_SQUARE);
  osc4.begin(0.4, 1000, WAVEFORM_SQUARE);

  mixB.gain(0, 1.0f); // passthrough de mixA

  ampEnv.attack(0.1);
  ampEnv.sustain(0.0);
  ampEnv.hold(0.0);
}

FLASHMEM Cymbal::~Cymbal(){
  DEVICE_DESTRUCTOR;
}

FLASHMEM modData2 Cymbal::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case freq:
      result.defVal = 58; //41; 
      break;
    case spread:
      result.defVal = 70; 
      break;  
    case ampEnvDecay:
      result.defVal = 15; 
      result.source = TRACK_VELOCITY_1 + track;
      result.amount = 10;
      break;
    case filtFrq:
      result.defVal = 63; 
      break;
    case noise:
      result.defVal = 100; 
      break;
    case amp:
      result.defVal = 10;
      result.source = TRACK_VELOCITY_1 + track;
      result.amount = 90;
      break;

  }
  return result;
}

class Bells final : public SynthVoice
{
    AudioSynthWaveformModulated osc1; 
    AudioSynthWaveform osc2; 
    AudioFilterStateVariable filt;
    AudioEffectExpEnvelope ampEnv; 
    AudioEffectExpEnvelope modEnv; 
    AudioSynthWaveformDc dc;
    AudioEffectMultiply vca;
    AudioAmplifier ampFilt;//, ampPhase;
    AudioMixer4 mix;

  private:

    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    AudioConnection cord7;
    AudioConnection cord8;
    AudioConnection cord9;
    AudioConnection cord10;

    int8_t oct = 0;
    

  public:
    ~Bells();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};

    Bells();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)slide;
      uint8_t note = constrain(MIDInote + (oct * 12), 0, 127);
      osc1.frequency(tuneTable[note]);
      osc2.frequency(tuneTable[note] * 1.5f);
      osc1.amplitude(MIDIvel * (1.0f / 127.0f));
      modEnv.noteOn();
      ampEnv.noteOn();
    }

    enum param_
    {
      octave,
      fmAmount,
      ampEnvDecay,
      modToPhase,
      
      modEnvDecay,
      modToFilter,
      filtFrq,
      filtRes,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case octave:
          oct = constrain(val - 5, -5, 5);
          break;
        case filtFrq:
          filt.frequency(filterTable[val]);
          break;
        case filtRes:
          filt.resonance(val * (4.3f / 127.0f) + 0.7f);
          break;
        case ampEnvDecay:
          ampEnv.decay(decayTable[val]); 
          break;
        case modEnvDecay:
          modEnv.decay(decayTable[val]);
          break;
        case fmAmount:
          mix.gain(0, volumeTable[val]);
          break;
        case modToFilter:
          ampFilt.gain(volumeTableBipolar[val]);
          break;
        case modToPhase:
          mix.gain(1, volumeTableBipolar[val]);
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }

};

FLASHMEM Bells::Bells() :
cord1(osc1, 0, filt, 0), 
cord2(filt, 1, ampEnv, 0), 

cord3(osc2, 0, vca, 0),
cord4(vca, 0, osc1, 0),

cord5(modEnv, 0, mix, 1),
cord6(dc, 0, mix, 0),
cord7(dc, 0, modEnv, 0),
cord8(modEnv, 0, ampFilt, 0),
cord9(ampFilt, 0, filt, 1),
cord10(mix, 0, vca, 1)
{
  osc1.begin(0);
  osc1.phaseModulation(3600);
  osc1.amplitude(1.0);
  
  osc2.begin(0);
  osc2.amplitude(1.0);
  
  dc.amplitude(1.0);

  filt.octaveControl(5.0);

  ampEnv.attack(1.0);
  ampEnv.sustain(0.0);
  ampEnv.hold(0.0);

  modEnv.attack(1.0);
  modEnv.sustain(0);
  modEnv.hold(0);
}

FLASHMEM Bells::~Bells(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 Bells::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case octave:
      result.defVal = 5; 
      break;
    case ampEnvDecay:
      result.defVal = 50; 
      break;
    case filtFrq:
      result.defVal = 50; 
      break;
    case filtRes:
      result.defVal = 5; 
      break;
    case modEnvDecay:
      result.defVal = 30; 
      break;
    case fmAmount:
      result.defVal = 50; 
      break;
    case modToFilter:
      result.defVal = 85; 
      break;
    case modToPhase:
      result.defVal = 69;
      break;
  }
  return result;
}

class Chords2 final : public SynthVoice
{
  private:
    AudioSynthWaveformModulated osc[4]; 
    AudioMixer4 mix;
    AudioMixer4 mix2;
    AudioEffectMultiply vca;
    AudioEffectMultiply vca2;
    AudioFilterStateVariable filt;
    AudioFilterStateVariable filt2;
    AudioSynthWaveformDc dc;
    AudioEffectExpEnvelope env; 
    AudioAmplifier ampAmp; //, ampFilt;
    AudioMixer4 ampFilt;

    AudioSynthWaveformDc dc1, dc2, dc3, dc4;
    AudioSynthWaveformDc dcFilt;

    AudioConnection cord1, cord2, cord3, cord4, cord5, 
    cord6, cord7, cord8, cord9, cord10, cord11, cord12, 
    cord13, cord14, cord15, cord16, cord17, cord18, cord19,
    cord20, cord21, cord22, cord23, cord24;

    uint8_t notes[4];
    int8_t oct;
    uint8_t root;
    uint8_t chordType1;
    uint8_t notesOnChord;
    uint8_t waveform1 = 0;
    uint8_t stereo = 128;
    uint8_t inv1;
    float slideTime_;
    bool chordNeedsUpdate = true;
    
    const short wave_type[4] = {
    WAVEFORM_SINE,
    WAVEFORM_TRIANGLE,
    WAVEFORM_BANDLIMIT_SAWTOOTH,
    WAVEFORM_BANDLIMIT_SQUARE
    };

  public:
    ~Chords2();
    AudioStream& getOutputStream() {AudioStream& result {vca}; return result;};
    AudioStream& getOutputStream2() override { return vca2; }

    Chords2();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      if(MIDInote != root || chordNeedsUpdate == true)
      {
        root = MIDInote;
        makeTheChord();
      }

      dc1.amplitude((notes[0] - 60) * semiTone, slideTime_ * slide);
      dc2.amplitude((notes[1] - 60) * semiTone, slideTime_ * slide);
      dc3.amplitude((notes[2] - 60) * semiTone, slideTime_ * slide);
      dc4.amplitude((notes[3] - 60) * semiTone, slideTime_ * slide);

      ampAmp.gain(volumeTable[MIDIvel]);
      env.noteOn();
    }

    enum param_
    {
      chordType, 
      inversion,
      waveform,
      envToFilt,
      attack,
      decay,
      filtFrq,
      filtRes,
      
      stereoImage,
    };

    uint8_t getConstModParams() const override  {return 0b11000000;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case chordType:
          if(val != chordType1)
          {
            chordType1 = val;
            chordNeedsUpdate = true;
          }
          break;
        case inversion:
          if(val != inv1)
          {
            inv1 = val;
            chordNeedsUpdate = true;
          }
          break;
        case waveform:
          if(waveform1 != val)
          {
            waveform1 = val;
            osc[0].begin(wave_type[waveform1]);
            osc[1].begin(wave_type[waveform1]);
            osc[2].begin(wave_type[waveform1]);
            osc[3].begin(wave_type[waveform1]);
          }
          break;
        
        case envToFilt:
          ampFilt.gain(0, volumeTableBipolar[val]);
          break;
        case attack:
          env.attack(decayTable[val]); 
          break;
        case decay:
          env.release(decayTable[val]); 
          break;
        case filtFrq:
          dcFilt.amplitude((2 * val - 127) * (1.0f / 127.0f), 1.4);
          break;
        case filtRes:
          filt.resonance(val * (4.3f / 127.0f) + 0.7f);
          filt2.resonance(val * (4.3f / 127.0f) + 0.7f);
          break;

        case stereoImage:
          if(val != stereo)
          {
            stereo = val; // val va de 0 a 126
            float spread = (val - 63) / 63.0f; // pan va de -1.0 a +1.0
           
            // Posiciones base de cada oscilador
            const float positions[4] = {-0.9f, -0.3f, 0.3f, 0.9f};
        
            for(int i = 0; i < 4; i++)
            {
                float pan = positions[i] * spread; // -1.0 (L) a +1.0 (R)
                
                // Panning lineal simple
                float gainL = (1.0f - pan) * 0.25f; // 0.0 a 1.0
                float gainR = (1.0f + pan) * 0.25f; // 0.0 a 1.0
                
                mix.gain(i, gainL);   // canal izquierdo
                mix2.gain(i, gainR);  // canal derecho
            }
          }
          break;

        case slideTime__:
          slideTime_ = val * 8.0f;
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void makeTheChord()
    {
      notesOnChord = makeChord(root, chordType1, inv1, 0, notes);
      if(chordType1 != 0) chordNeedsUpdate = false; // chord track: se recalcula en cada nota

      if(notesOnChord > 1)
      {
        osc[1].amplitude(0.5);
        if(notesOnChord > 2)
        {
          osc[2].amplitude(0.5);
          if(notesOnChord > 3)
          {
            osc[3].amplitude(0.5);
          }
          else
          {
            osc[3].amplitude(0.0);
          }
        }
        else
        {
          osc[2].amplitude(0.0);
          osc[3].amplitude(0.0);
        }
      }
      else
      {
        osc[1].amplitude(0.0);
        osc[2].amplitude(0.0);
        osc[3].amplitude(0.0);


      }

    }

    chord4 getChord() const override
    {
      chord4 result;
      result.notesOnChord_ = notesOnChord;
      result.notes_[0] = notes[0];
      result.notes_[1] = notes[1];
      result.notes_[2] = notes[2];
      result.notes_[3] = notes[3];
      return result;
    }

    void noteOff(void){env.noteOff();};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO | IS_CHORDS; }

};

FLASHMEM Chords2::Chords2() :
cord1(osc[0], 0, mix, 0), 
cord2(osc[1], 0, mix, 1), 
cord3(osc[2], 0, mix, 2), 
cord4(osc[3], 0, mix, 3), 
cord5(mix, 0, filt, 0),
cord6(filt, 0, vca, 0),
cord7(dc, 0, env, 0),
cord8(env, 0, ampFilt, 0),
cord9(ampFilt, 0, filt, 1),
cord10(env, 0, ampAmp, 0),
cord11(ampAmp, 0, vca, 1),
cord12(osc[0], 0, mix2, 0), 
cord13(osc[1], 0, mix2, 1), 
cord14(osc[2], 0, mix2, 2), 
cord15(osc[3], 0, mix2, 3), 
cord16(mix2, 0, filt2, 0),
cord17(filt2, 0, vca2, 0),
cord18(ampFilt, 0, filt2, 1),
cord19(ampAmp, 0, vca2, 1),

cord20(dc1, 0, osc[0], 0),
cord21(dc2, 0, osc[1], 0),
cord22(dc3, 0, osc[2], 0),
cord23(dc4, 0, osc[3], 0),
cord24(dcFilt, 0, ampFilt, 1)

{
  osc[0].begin(0);
  osc[1].begin(0);
  osc[2].begin(0);
  osc[3].begin(0);

  osc[0].frequency(tuneTable[60]);
  osc[1].frequency(tuneTable[60]);
  osc[2].frequency(tuneTable[60]);
  osc[3].frequency(tuneTable[60]);

  osc[0].frequencyModulation(5);
  osc[1].frequencyModulation(5);
  osc[2].frequencyModulation(5);
  osc[3].frequencyModulation(5);
  
  osc[0].amplitude(0.5); // esto xq es la unica voz q siempre esta...
  dc.amplitude(1.0);

  filt.octaveControl(4.3);
  filt2.octaveControl(4.3);
  filt.frequency(500.0f);
  filt2.frequency(500.0f);

  env.sustain(1.0);
  env.hold(0.0);

  setParam(stereoImage, 0);
}

FLASHMEM Chords2::~Chords2(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 Chords2::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case chordType:
      result.defVal = 2; // auto3
      break;

    case envToFilt:
      result.defVal = 105; 
      break;
    case attack:
      result.defVal = 5; 
      break;
    case decay:
      result.defVal = 50; 
      break;
    case filtFrq:
      result.defVal = 50; 
      break;

    case waveform:
      result.defVal = 2; 
      break;
  }
  return result;
}

class AmbientPad final : public SynthVoice
{
  // Osciladores principales con detuning
  AudioSynthWaveform osc[4];
  AudioSynthWaveform subOsc[4]; // Sub-osciladores para riqueza armónica
  AudioSynthNoiseWhite noise;
  // mixers de osciladores (4 canales cada uno)
  AudioMixer4 mixOscL;   // osc[0-3] para L
  AudioMixer4 mixOscR;   // osc[0-3] para R
  AudioMixer4 mixSubL;   // subOsc[0-3] para L
  AudioMixer4 mixSubR;   // subOsc[0-3] para R
  // main mixer (combina osc + sub + noise)
  AudioMixer4 mixL;      // mixOscL + mixSubL + noise
  AudioMixer4 mixR;      // mixOscR + mixSubR + noise
  // modulation:
  AudioEffectPitchShift chorusL;
  AudioEffectPitchShift chorusR;
  AudioSynthWaveform lfo;
  AudioAmplifier inv;
  // mod mixers:
  AudioMixer4 chorusMixL;  // Dry/Wet L
  AudioMixer4 chorusMixR;  // Dry/Wet R
  // filters:
  AudioFilterStateVariable filtL;
  AudioFilterStateVariable filtR;
  // Control de amplitud
  AudioEffectMultiply vcaL;
  AudioEffectMultiply vcaR;
  // Envolventes
  AudioSynthWaveformDc ampDc;
  AudioSynthWaveformDc filtDc;
  AudioEffectExpEnvelope ampEnv;
  AudioEffectExpEnvelope filtEnv;
    
  private:

    AudioConnection cord1, cord2, cord3, cord4,
      cord5, cord6, cord7, cord8,
      cord9, cord10, cord11, cord12,
      cord13, cord14, cord15, cord16,
      cord17, cord18, cord19, cord20,
      cord21, cord22, cord23, cord24,
      cord25, cord26, cord27, cord28,
      cord29, cord30, cord31, cord32,
      cord33, cord34, cord35, cord36,
      cord37, cord38, cord39, cord40,
      cord41, cord42, cord43;

    // Variables de estado
    uint8_t notes[4];
    uint8_t oct;
    uint8_t root;
    uint8_t chordType1;
    uint8_t notesOnChord;
    uint8_t inv1;
    float detuneAmount = 0.003f;
    bool chordNeedsUpdate = true;

    #define MOD_DELAY_LENGTH (32 * AUDIO_BLOCK_SAMPLES) 
    short  modDelaylineL[MOD_DELAY_LENGTH];// Allocate the delay lines 
    short  modDelaylineR[MOD_DELAY_LENGTH];// Allocate the delay lines 

  public:
    ~AmbientPad();
    AudioStream& getOutputStream() {AudioStream& result {filtL}; return result;};
    AudioStream& getOutputStream2() override { return filtR; }
    
    AmbientPad();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
        (void)slide;
        if(MIDInote != root || chordNeedsUpdate == true)
        {
            root = MIDInote;
            makeTheChord();
        }

        ampDc.amplitude(volumeTable[MIDIvel]);
        ampEnv.noteOn();
        filtEnv.noteOn();
    }

    enum param_
    {
        chordType,
        inversion, 
        lfoRate,
        lfoToFilter, // lfo amp 
        
        attackTime,
        releaseTime,
        filtCutoff,
        filtEnvAmt,
    };

    void setParam(uint8_t param, uint8_t val)
    {
        switch(param)
        {
            case chordType:
                if(val != chordType1)
                {
                    chordType1 = val;
                    chordNeedsUpdate = true;
                }
                break;

            case inversion:
                if(val != inv1)
                {
                  inv1 = val;
                  chordNeedsUpdate = true;
                }
                break;
                
            case attackTime:
                {
                    const float attackMs = decayTable[val];
                    ampEnv.attack(attackMs);
                    filtEnv.attack(attackMs * 1.3f); // ojo, puede pasarse del maximo...
                }
                break;
                
            case releaseTime:
                {
                    const float releaseMs = decayTable[val];
                    ampEnv.release(releaseMs * 1.4f);
                    filtEnv.decay(releaseMs);
                    filtEnv.release(releaseMs);
                }
                break;
                
            case filtCutoff:
                {
                    const float freq = filterTable[val];
                    filtL.frequency(freq);
                    filtR.frequency(freq);
                }
                break;
                
            case filtEnvAmt:
                // Bipolar: 
                filtDc.amplitude(volumeTableBipolar[val]);
                break;
                
            case lfoRate:
                {
                    float rate = 0.05f + (val * 5.0f / 127.0f);
                    lfo.frequency(rate);
                }
                break;
                
            case lfoToFilter: // intensidad del lfo
            {
              const float x = val / 190.0f;
              lfo.amplitude(x);
            }
              break;
        }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void setupStereoImage(uint8_t width)
    {
        float spread = width / 127.0f;

        // Posiciones en el campo estéreo
        const float positions[4] = {-0.8f, -0.3f, 0.3f, 0.8f};

        for(int i = 0; i < 4; i++)
        {
            float pan = positions[i] * spread;
            float gainL = (1.0f - pan) * 0.35f;
            float gainR = (1.0f + pan) * 0.35f;

            // Osciladores principales
            mixOscL.gain(i, gainL);
            mixOscR.gain(i, gainR);
            // Sub-osciladores (invertido para más anchura)
            mixSubL.gain(i, gainR);
            mixSubR.gain(i, gainL);
        }
    }

    void makeTheChord()
    {
        notesOnChord = makeChord(root, chordType1, inv1, 0, notes);
        if(chordType1 != 0) chordNeedsUpdate = false; // chord track: se recalcula en cada nota
        
        // Configurar frecuencias con micro-detuning para calidez
        osc[0].frequency(tuneTable[notes[0]]);
        subOsc[0].frequency(tuneTable[notes[0]] * 0.5f);
        
        if(notesOnChord > 1)
        {
            osc[1].amplitude(0.35f);
            osc[1].frequency(tuneTable[notes[1]] * (1.0f + detuneAmount));
            subOsc[1].amplitude(0.25f);
            subOsc[1].frequency(tuneTable[notes[1]] * 0.5f);
            
            if(notesOnChord > 2)
            {
                osc[2].amplitude(0.35f);
                osc[2].frequency(tuneTable[notes[2]] * (1.0f - detuneAmount));
                subOsc[2].amplitude(0.25f);
                subOsc[2].frequency(tuneTable[notes[2]] * 0.5f);
                
                if(notesOnChord > 3)
                {
                    osc[3].amplitude(0.35f);
                    osc[3].frequency(tuneTable[notes[3]] * (1.0f + detuneAmount/*  * 1.5f */));
                    subOsc[3].amplitude(0.25f);
                    subOsc[3].frequency(tuneTable[notes[3]] * 0.5f);
                }
                else
                {
                    osc[3].amplitude(0.0);
                    subOsc[3].amplitude(0.0);
                }
            }
            else
            {
                osc[2].amplitude(0.0);
                osc[3].amplitude(0.0);
                subOsc[2].amplitude(0.0);
                subOsc[3].amplitude(0.0);
            }
        }
        else
        {
            osc[1].amplitude(0.0);
            osc[2].amplitude(0.0);
            osc[3].amplitude(0.0);
            subOsc[1].amplitude(0.0);
            subOsc[2].amplitude(0.0);
            subOsc[3].amplitude(0.0);
        }
    }

    chord4 getChord() const override
    {
      chord4 result;
      result.notesOnChord_ = notesOnChord;
      result.notes_[0] = notes[0];
      result.notes_[1] = notes[1];
      result.notes_[2] = notes[2];
      result.notes_[3] = notes[3];
      return result;
    }

    void noteOff(void)
    {
        ampEnv.noteOff();
        filtEnv.noteOff();
    };
    
    bool isPlaying(void) {return ampEnv.isActive();};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO | IS_CHORDS; }
};

FLASHMEM AmbientPad::AmbientPad() :
// Osciladores principales a mixOsc L/R
cord1(osc[0], 0, mixOscL, 0),
cord2(osc[1], 0, mixOscL, 1),
cord3(osc[2], 0, mixOscL, 2),
cord4(osc[3], 0, mixOscL, 3),

cord5(osc[0], 0, mixOscR, 0),
cord6(osc[1], 0, mixOscR, 1),
cord7(osc[2], 0, mixOscR, 2),
cord8(osc[3], 0, mixOscR, 3),

// Sub-osciladores a mixSub L/R
cord9(subOsc[0], 0, mixSubL, 0),
cord10(subOsc[1], 0, mixSubL, 1),
cord11(subOsc[2], 0, mixSubL, 2),
cord12(subOsc[3], 0, mixSubL, 3),

cord13(subOsc[0], 0, mixSubR, 0),
cord14(subOsc[1], 0, mixSubR, 1),
cord15(subOsc[2], 0, mixSubR, 2),
cord16(subOsc[3], 0, mixSubR, 3),

// Combinar en mixL/mixR: mixOsc + mixSub + noise
cord17(mixOscL, 0, mixL, 0),
cord18(mixSubL, 0, mixL, 1),
cord19(noise, 0, mixL, 2),

cord20(mixOscR, 0, mixR, 0),
cord21(mixSubR, 0, mixR, 1),
cord22(noise, 0, mixR, 2),

cord23(mixL, 0, vcaL, 0),
cord24(mixR, 0, vcaR, 0),
// Chorus
cord25(vcaL, 0, chorusL, 0),
cord26(vcaL, 0, chorusMixL, 0),   // Dry L
cord27(chorusL, 0, chorusMixL, 1),// Wet L
cord28(vcaR, 0, chorusR, 0),
cord29(vcaR, 0, chorusMixR, 0),   // Dry R
cord30(chorusR, 0, chorusMixR, 1),// Wet R

// filter env
cord31(filtDc, 0, filtEnv, 0),
cord32(filtEnv, 0, filtL, 1),     // ENV -> filt
cord33(filtEnv, 0, filtR, 1),     // ENV -> filt

// Audio y modulación a filtros
cord34(chorusMixL, 0, filtL, 0),
cord35(chorusMixR, 0, filtR, 0),

// VCAs env
cord36(ampEnv, 0, vcaL, 1),
cord37(ampEnv, 0, vcaR, 1),
cord38(ampDc, 0, ampEnv, 0),
// lfo
cord39(lfo, 0, chorusL, 1),
cord40(lfo, 0, inv, 0),
cord41(inv, 0, chorusR, 1)

{
    // Inicializar osciladores principales
    for(int i = 0; i < 4; i++) {
        osc[i].begin(WAVEFORM_BANDLIMIT_SAWTOOTH);
        osc[i].amplitude(0.35f);
        subOsc[i].begin(WAVEFORM_TRIANGLE);
        subOsc[i].amplitude(0.25f);
    }

    // Ganancias de los mixers principales (osc + sub + noise)
    mixL.gain(0, 1.0f);  // mixOscL
    mixL.gain(1, 1.0f);  // mixSubL
    mixL.gain(2, 1.0f);  // noise
    mixR.gain(0, 1.0f);  // mixOscR
    mixR.gain(1, 1.0f);  // mixSubR
    mixR.gain(2, 1.0f);  // noise

    chorusMixL.gain(0, 0.5f);
    chorusMixL.gain(1, 0.5f);
    chorusMixR.gain(0, 0.5f);
    chorusMixR.gain(1, 0.5f);

    chorusL.begin(modDelaylineL, MOD_DELAY_LENGTH);
    chorusR.begin(modDelaylineR, MOD_DELAY_LENGTH);
    chorusL.setPitchRange(1.0);
    chorusR.setPitchRange(1.0);
    chorusL.useLinearModulation(true);
    chorusR.useLinearModulation(true);
    
    // Configurar LFO
    lfo.begin(WAVEFORM_TRIANGLE);
    inv.gain(-1.0);
    
    // Configurar filtros
    filtL.octaveControl(6.0f);
    filtR.octaveControl(6.0f);
    filtL.resonance(1.5f);
    filtR.resonance(1.5f);
    
    // Envolventes lentas para pad cinematográfico
    ampEnv.hold(0.0f);
    ampEnv.sustain(1.0f); // 0.85f);
    
    filtEnv.hold(0.0f);
    filtEnv.sustain(0.0f); // 1.0f);
    
    noise.amplitude(0.05f);
    
    // Configurar imagen stereo inicial
    setupStereoImage(127);
}

FLASHMEM AmbientPad::~AmbientPad(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 AmbientPad::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
    modData2 result;
    switch(param)
    {
        case chordType:
            result.defVal = 2; // auto3
            break;
        case attackTime:
            result.defVal = 70;
            break;
        case releaseTime:
            result.defVal = 80;
            break;
        case filtCutoff:
            result.defVal = 60;
            break;
        case filtEnvAmt:
            result.defVal = 70;
            break;
        case lfoRate:
            result.defVal = 15;
            break;
        case lfoToFilter:
            result.defVal = 25;
            break;
    }
    return result;
}

class Envelope final : public SynthVoice
{
    AudioSynthWaveformDc dc; 
    AudioSynthWaveformDc dcOffset; 
    AudioEffectExpEnvelope env;
    AudioEffectEnvelope envLin;
    AudioMixer4 mix; 
    AudioSampleCapture capture;

  private:

    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    float expRatio;
    float linRatio;

  public:
    ~Envelope();
    AudioStream& getOutputStream(void) {AudioStream& result {mix}; return result;};

    Envelope();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel,  bool slide)
    {
      (void)MIDInote;
      (void)MIDIvel;
      (void)slide;
      env.noteOn();
      envLin.noteOn();
    }

    enum param_
    {
      attack,
      decay,
      sustain,
      release,
      amplitude,
      offset,
      expoLinear,
      envDelay
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case attack:
          env.attack(decayTable[val]);
          envLin.attack(decayTable[val]);
          break;
        case decay:
          env.decay(decayTable[val]);
          envLin.decay(decayTable[val]);
          break;
        case sustain:
          env.sustain(val * (1.0f / 127.0f));
          envLin.sustain(val * (1.0f / 127.0f));
          break;
        case release:
          env.release(decayTable[val]);
          envLin.release(decayTable[val]);
          break;
        case amplitude:
          dc.amplitude((127 - 2 * val) * (1.0f / 127.0f));
          break;
        case offset:
          dcOffset.amplitude(map(val, 0, 126, 100, -100) / 100.0f);
          break;
        case expoLinear:
          expRatio = val * (1.0f / 127.0f);
          linRatio = 1.0f - expRatio;
          mix.gain(0, expRatio);
          mix.gain(2, linRatio);
          break;
        case envDelay:
          env.delay(decayTable[val]);
          envLin.delay(decayTable[val]);
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(){
      env.noteOff();
      envLin.noteOff();
    };
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_CV | NO_SCOPE | ASSIGN_OUTPUT; }

    virtual int8_t getVal() const override {return capture.getLastSampleInt8();}

};

FLASHMEM Envelope::Envelope() :
cord1(dc, 0, env, 0),
cord2(env, 0, mix, 0),
cord3(dcOffset, 0, mix, 1),
cord4(envLin, 0, mix, 2),
cord5(dc, 0, envLin, 0),
cord6(mix, 0, capture, 0)
{
  env.hold(0.0);
  envLin.hold(0.0);
  // esto es xq no sonaba si no se le asignaba una salida...
  env.setClanActive(true);
}

FLASHMEM Envelope::~Envelope(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 Envelope::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case attack:
      result.defVal = 10;
      break;
    case decay:
      result.defVal = 30;
      break;
    case sustain:
      result.defVal = 75;
      break;
    case release:
      result.defVal = 80;
      break;
    case amplitude:
      result.defVal = 127;
      break;
    case offset:
      result.defVal = 63;
      break;
    
  }
  return result;
}

class CvRecorder final : public SynthVoice
{
    AudioSynthWaveformDc dc; 
    AudioSampleCapture capture;
    AudioConnection cord1;

  private:
    
    bool slewOn = true;
    float slewTime = 0;
    uint8_t channel;
    uint8_t input; // x si las calibramos
    uint8_t inOffset; // x si las calibramos
    uint8_t rangeFive;
    uint8_t output = 0;
    uint8_t outputCC = 0;
    uint8_t outCcPort = 0;

  public:
    ~CvRecorder();
    AudioStream& getOutputStream(void) {AudioStream& result {dc}; return result;};

    CvRecorder();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel,  bool slide)
    {
      (void)MIDInote;
      (void)MIDIvel;
      (void)slide;

    }

    enum param_
    {
      setInput,
      mode, // selw on/off
      inputRange,
      midiCcOut,
      ccOutPort,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case setInput:
          input = constrain(val, 0, 5);
          break;
        case mode:
          slewOn = (val == 1);
          break;
        case inputRange:
          inOffset = 60 * (val != 0); // 0 es bipolar
          rangeFive = 60 * (val == 1); // 1 es 5v
          break;
        case midiCcOut:
          outputCC = constrain(val, 0, 128);
          break;

        case update__:
        {
          // aqui tomamos el valor q nos mandan, que viene con offset de 60 porque es uint8 y no como cvVoct q es int8:
          
          // esto no vale porque quantize pone note_ entre 0 y 127, 
          uint8_t note_ = val; 
          int8_t offset_ = 60;
          if(chan[channel].followProjectScale != 0)
          {
            if(note_ > 115)
            {
              note_ -= 60;
              offset_ = 0;
            }
            note_ = quantize(note_, projectScale[chan[channel].followProjectScale]);
          }
          dc.amplitude((((note_ - offset_)
            * calibPlusFive[output] / 60) + calibZero[output]) * (1.0f / 32767.0f), slewTime * slewOn);

          if(outputCC != 0)
          {
            const uint8_t ccVal = constrain(map(val - inOffset, 0, 120 - rangeFive, 0, 127), 0, 127);
            storeCC(1, outputCC - 1, ccVal);
            midiOutCC(channel, outputCC - 1, ccVal);
          }
        }
          break;
        case output__:
          output = constrain(val, 0, 7);
          break;
        case tempo__:
          slewTime = 2500.0f / val;
          break;
        case track__:
          channel = val;
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_CV | IS_ONE_PAGE | NEEDS_TEMPO | NEEDS_UPDATE | NEEDS_OUT_NUMBER | DIRECT_PLOCKS | ASSIGN_OUTPUT; }
    uint8_t getConstModParams() const override { return 0b00001111; } // CONT en todos (sin notas)
    virtual int8_t getVal() const override {return capture.getLastSampleInt8();}
};

FLASHMEM CvRecorder::CvRecorder() 
{
  cord1.connect(dc, 0, capture, 0);
  slewTime = 2500.0f / tempo;
  dc.setClanActive(true); // solo este clan: setAllClansActive es global y actualiza objetos a medio construir
}

FLASHMEM CvRecorder::~CvRecorder(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 CvRecorder::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case mode:
      result.defVal = 1; // slew on x defecto ;-)
      channel = track;
      break;

  }
  return result;
}

class LfoDev final : public SynthVoice
{
    AudioSynthWaveformDc dc; 
    AudioSampleCapture capture;
    AudioConnection cord1;

  private:
    
    bool slewOn = true;
    float slewTime = 0;
    uint8_t channel;
    bool sampleAndHold = false;

  public:
    ~LfoDev();
    AudioStream& getOutputStream(void) {AudioStream& result {dc}; return result;};
    
    LfoDev();
    
    void noteOn(uint8_t MIDInote, uint8_t MIDIvel,  bool slide)
    {
      (void)MIDInote;
      (void)MIDIvel;
      (void)slide;
      if(sampleAndHold)
      {dc.amplitude(-lfo[channel] / 127.0f);}
    }

    enum param_
    {
      slew,
      chan, 
      mode,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case slew:
          slewOn = (val == 1);
          break;
        case chan:
          channel = val;
          #ifdef ARK_DEBUG
          Serial.printf("lfo channel: %d val: %d ", channel, val);
          Serial.println();
          #endif
          break;
        case mode:
          sampleAndHold = (val == 1);
          break;

        case update__:
          if(!sampleAndHold)
          {dc.amplitude(lfo[channel] * (-1.0f / 127.0f), slewTime * slewOn);}
          break;
        case tempo__:
          slewTime = 2500.0f / val;
          break; 
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_CV | IS_ONE_PAGE | NEEDS_TEMPO | NEEDS_UPDATE | DIRECT_PLOCKS | ASSIGN_OUTPUT; }
    uint8_t getConstModParams() const override { return 0b00000111; } // CONT en todos (sin notas)
    virtual int8_t getVal() const override {return capture.getLastSampleInt8();}

};

FLASHMEM LfoDev::LfoDev() 
{
  slewTime = 2500.0f / tempo;
  cord1.connect(dc, 0, capture, 0);
  dc.setClanActive(true); // solo este clan: setAllClansActive es global y actualiza objetos a medio construir
}

FLASHMEM LfoDev::~LfoDev(){
  DEVICE_DESTRUCTOR;
}

FLASHMEM modData2 LfoDev::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case chan:
      result.defVal = track;
      channel = track;
      break;
    case slew:
      result.defVal = 1;
      break;
  }
  return result;
}

class Voct final : public SynthVoice
{
    AudioSynthWaveformDcExp dc; 
    AudioSampleCapture capture;
    AudioMixer4 mix;
    AudioEffectEnvelope vibEnv;
    AudioSynthWaveformSine lfo;

    AudioConnection cord1, cord2, cord3, cord4;

  private:
    float slew1 = 0.0;
    uint16_t slideTime1 = 60;
    int8_t octave1;
    uint8_t source_;

    uint8_t output = 0;
    bool slewExp = false;

  public:
    ~Voct();
    AudioStream& getOutputStream(void) {AudioStream& result {mix}; return result;};

    enum source_
    {
      midi_note,
      midi_velocity,
      project_key,
      chords_root,
    };

    Voct();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel,  bool slide)
    {
      vibEnv.noteOn();
      switch(source_)
      {
        case midi_note:
          break;
        case midi_velocity:
          MIDInote = MIDIvel;
          break;
        case project_key:
          MIDInote = key;
          break;
        case chords_root:
          MIDInote = scaleNotes[CHORDS_SCALE][0];
          break;
      }
      dc.amplitude((((MIDInote - 60 + (octave1 * 12)) * calibPlusFive[output] / 60) + calibZero[output]) * (1.0f / 32767.0f), 
        slew1 + (slideTime1 * slide), slide || slewExp);

      #ifdef ARK_DEBUG
      // Serial.print("VOCT nota: ");
      // Serial.print(MIDInote - 60 + (octave1 * 12));
      // Serial.print(",  salida: ");
      // Serial.println(output);
      #endif
    }

    enum param_
    {
      octave,
      slew,
      Source,
      slewMode,
      vibrato_amount,
      vibrato_freq,
      vibrato_attack,
      vibrato_decay,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case octave:
          octave1 = constrain(val, 0, 10) - 5;
          break;
        case slew:
          slew1 = val * 8;
          break;
        case Source:
          source_ = val;
          break;
        case slewMode:
          slewExp = val;
          break;
        case vibrato_amount:
          mix.gain(1, val * (1.0f / 127.0f));
          break;
        case vibrato_freq:
          lfo.frequency(val / 4.0f);
          break;
        case vibrato_attack:
          vibEnv.attack(decayTable[val]);
          break;
        case vibrato_decay:
          if(val == 127)
          {
            vibEnv.sustain(1.0f);
            vibEnv.decay(0.0f);
          }
          else 
          {
            vibEnv.sustain(0.0f);
            vibEnv.decay(decayTable[val + 1]);
          }
          break;
        
        case output__:
          output = constrain(val, 0, 7);
          break;
        case slideTime__:
          slideTime1 = val * 8;
          break;


      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_CV | NEEDS_OUT_NUMBER | ASSIGN_OUTPUT; }
    virtual int8_t getVal() const override {return capture.getLastSampleInt8();}

};

FLASHMEM Voct::Voct() {
  cord1.connect(lfo, 0, vibEnv, 0);
  cord2.connect(dc, 0, mix, 0);
  cord3.connect(vibEnv, 0, mix, 1);
  cord4.connect(mix, 0, capture, 0);
  lfo.amplitude(0.01f);
  lfo.frequency(0.1f);
  vibEnv.delay(0.0f);
  vibEnv.release(0.0f);
  vibEnv.hold(0.0f);
  vibEnv.releaseNoteOn(0.0f);
  dc.setClanActive(true); // solo este clan: setAllClansActive es global y actualiza objetos a medio construir

}

FLASHMEM Voct::~Voct(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 Voct::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case octave:
      result.defVal = 5;
      break;
    case vibrato_decay:
      result.defVal = 127;
      break;

  }
  return result;
}

class LadderSynth final : public SynthVoice
{
    AudioSynthWaveformModulated osc1; 
    AudioSynthWaveformModulated osc2; 
    AudioMixer4 mix;
    AudioSynthWaveformDc dc; //, dcFilt;
    AudioSynthWaveformDcExp pitchDc;
    AudioFilterLadder filt;
    AudioEffectExpEnvelope modEnv; // filter & pitch
    AudioEffectExpEnvelope ampEnv; // waveformDecay

    const short wave_type1[4] = {
    WAVEFORM_SINE,
    WAVEFORM_TRIANGLE,
    WAVEFORM_BANDLIMIT_SAWTOOTH,
    WAVEFORM_BANDLIMIT_SQUARE,
    };

  private:

    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    AudioConnection cord7;
    AudioConnection cord8;

    uint8_t waveFormMemory = 2;
    int8_t octave = 0;
    int8_t note = 0;
    uint16_t slideTime_ = 60;

  public:
    ~LadderSynth();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};

    LadderSynth();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      note = constrain(MIDInote - 60 + (octave * 12), -60, 60);
      pitchDc.amplitude(note * semiTone, slideTime_ * slide, slide);
      osc1.amplitude(volumeTable[MIDIvel]);
      osc2.amplitude(volumeTable[MIDIvel]);
      modEnv.noteOn();
      ampEnv.noteOn();
    }

    enum param_
    {
      freq,
      waveform, 
      level, // sub level
      modToFilt,
      ampEnvAttack,
      ampEnvDecay,
      filtFrq,
      filtRes,
    };

    uint8_t getConstModParams() const override  {return 0b11000000;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case freq:
          octave = constrain(val, 0, 10) - 5;
          break;
        case waveform:
          if(val != waveFormMemory)
          {
            waveFormMemory = val;
            osc1.begin(wave_type1[waveFormMemory % 4]);
            osc2.begin(wave_type1[waveFormMemory % 4]);

            if (waveFormMemory < 8)
            {
              ampEnv.attack(3.0);
              ampEnv.release(30.0);
              modEnv.release(30.0);
            }
          }
          break;
        case level: // sub level
          if(bitRead(waveFormMemory, 2) == false)
          {
            mix.gain(1, val / 126.0f);
            osc2.frequency(tuneTable[48]);
          }
          else
          {
            mix.gain(1, 1.0f);
            const float detune = (val - 63) / 10.0f; 
            osc2.frequency(tuneTable[60] + detune);
          }
          break;
        case ampEnvAttack:
          modEnv.attack(decayTable[val]); 
          if(waveFormMemory > 7)
          ampEnv.attack(decayTable[val]); 
          break;
        case ampEnvDecay:
          modEnv.decay(decayTable[val]); 
          if(waveFormMemory > 7)
          ampEnv.release(decayTable[val]); 
          modEnv.release(decayTable[val]); 
          break;
        case filtFrq:
          filt.frequency(filterTableLadder[val]);
          break;
        case filtRes:
          filt.resonance(val * (1.8f / 127.0f));
          break;
        case modToFilt:
          dc.amplitude((val - 63) * (1.0f / 63.0f)); // así es más barato
        
          break;
        case slideTime__:
          slideTime_ = val * 8;
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(){
      ampEnv.noteOff();
      modEnv.noteOff();
    };
    
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM LadderSynth::LadderSynth() :
cord1(osc1, 0, mix, 0), 
cord2(osc2, 0, mix, 1), 
cord3(mix, 0, filt, 0), 
cord4(filt, 0, ampEnv, 0), 
cord5(dc, 0, modEnv, 0), 
cord6(modEnv, 0, filt, 1),
cord7(pitchDc, 0, osc1, 0),
cord8(pitchDc, 0, osc2, 0)
{
  osc1.begin(wave_type1[waveFormMemory]);
  osc1.frequency(tuneTable[60]);
  osc1.frequencyModulation(5);
  osc2.begin(wave_type1[waveFormMemory]);
  osc2.frequency(tuneTable[48]);
  osc2.frequencyModulation(5);

  filt.octaveControl(7.0);
  filt.inputDrive(1.8f); //  (2.5);
  filt.passbandGain(0.3);

  // new version:
  ampEnv.attack(3.0);
  ampEnv.hold(0.0);
  ampEnv.sustain(1.0);
  ampEnv.release(30.0);
  
  modEnv.hold(0);
  modEnv.sustain(0.0);
  modEnv.release(30.0);
}

FLASHMEM LadderSynth::~LadderSynth(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 LadderSynth::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case freq:
      result.defVal = 5; 
      break;
    case waveform:
      result.defVal = 2; // saw
      break;
    case level:
      result.defVal = 50;
      break;
    case ampEnvAttack:
      result.defVal = 5; 
      break;
    case ampEnvDecay:
      result.defVal = 60; 
      break;
    case filtFrq:
      result.defVal = 20; 
      break;
    case filtRes:
      result.defVal = 15; 
      break;
    case modToFilt:
      result.defVal = 95; 
      break;
  }
  return result;
}

// WAVETABLE: AudioSynthWavetableMorph plays the table (wt::Table, PSRAM) and WAVE moves its
// position, interpolating sample by sample between neighbour waves (no clicks between waves).
// The table slot is chan[t].mixOut; DEVICE CONFIG > Wavetable.
class WavetableSynth final : public SynthVoice
{
    AudioSynthWaveformDcExp pitchDc;
    AudioSynthWavetableMorph osc;
    AudioSynthWaveformDc posDc;
    AudioSynthWaveformDc envDc;     // 1.0 into the envelope
    AudioEffectExpEnvelope modEnv;  // attack / decay, times of the amp one
    AudioMixer4 posMix;
    AudioAmplifier filtCtl;         // envelope to the cutoff (gain = ENV>FILT)
    AudioFilterLadder filt;         // the one of LADDER: 4 poles, saturates round on its own
    AudioEffectExpEnvelope ampEnv;

  private:

    AudioConnection cord1, cord2, cord3, cord4, cord5, cord6, cord7, cord8, cord9;

    wt::Table* table = nullptr;
    uint16_t slideTime_ = 60;
    uint8_t initPos = 0;

  public:
    ~WavetableSynth();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};

    WavetableSynth(uint8_t slot);

    // load another table (DEVICE CONFIG > Wavetable); keeps the parameters
    void setTable(uint8_t slot)
    {
      wt::Table* t = wt::acquire(slot);
      AudioNoInterrupts();
      wt::Table* old = table;
      table = t;
      if(t) osc.table(t->data, t->waves);
      else osc.table(nullptr, 0);
      wt::release(old);
      AudioInterrupts();
    }
    const wt::Table* getTable() const { return table; }
    // for the display: the position that sounds, 16.16 (wave index . crossfade towards the next one)
    int32_t soundingPosition() const { return table && table->waves > 1 ? ((int32_t)osc.lastPosition() * (table->waves - 1)) << 1 : 0; }

    // WT.SCAN glides with the envelope times (posDc): up the table with RISE, down with FALL
    uint8_t attack_ = 14, decay_ = 74;

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      // up to note 120 (the +-5 octaves of the FM): higher notes go down whole octaves
      int16_t n = MIDInote;
      while(n > 120) n -= 12;
      while(n < 0) n += 12;
      const float p = (n - 60) * semiTone;
      pitchDc.amplitude(p, slideTime_ * slide, slide);
      osc.amplitude(volumeTable[MIDIvel]);
      ampEnv.noteOn();
      modEnv.noteOn();
    }

    enum param_
    {
      width,     // PWM (was OCTAVE; MORPH is gone: WT.SCAN glides with RISE / FALL)
      wave,
      envFilt,
      envScan,   // was LP.BP.HP (test): the filter is always low pass
      attack,
      decay,
      filtFrq,
      filtRes,
    };

    uint8_t getConstModParams() const override  {return 0b11001011;} // WIDTH, WT.SCAN, ENV>SCAN, CUTOFF, RES

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case width: // 0 = off (the whole cycle) .. 127 = the wave in 5% of the cycle
          osc.pulseWidth(1.0f - 0.95f * (val / 127.0f));
          break;

        case wave:
        {
          float glide = val > initPos ? decayTable[attack_] : decayTable[decay_];
          posDc.amplitude(val / 254.0f, glide);
          initPos = val;
        }
          break;  

        case envFilt: // bipolar: 63 = off, the envelope moves the cutoff up or down (up to 10 octaves)
          filtCtl.gain((val - 63) * (1.0f / 63.0f));
          break;

        case envScan: // bipolar: 63 = off, the envelope moves WT.SCAN up or down the whole table
          posMix.gain(0, (val - 63) * (1.0f / 63.0f));
          break;

        case attack:
          ampEnv.attack(decayTable[val]);
          modEnv.attack(decayTable[val]);
          attack_ = val;
          break;

        case decay:
          ampEnv.release(decayTable[val]);
          modEnv.decay(decayTable[val]);
          modEnv.release(decayTable[val]);
          decay_ = val;
          break;

        case filtFrq:
          filt.frequency(filterTableLadder[val]);
          break;
          
        case filtRes:
          filt.resonance(val * (1.8f / 127.0f));
          break;
        
        case slideTime__:
          slideTime_ = val * 8;
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(){
      ampEnv.noteOff();
      modEnv.noteOff();
    };

    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM WavetableSynth::WavetableSynth(uint8_t slot) :
cord1(pitchDc, 0, osc, 0),
cord2(osc, 0, filt, 0),
cord3(filt, 0, ampEnv, 0),
cord4(envDc, 0, modEnv, 0),
cord5(modEnv, 0, filtCtl, 0),
cord6(filtCtl, 0, filt, 1),
cord7(modEnv, 0, posMix, 0),
cord8(posDc, 0, posMix, 1),
cord9(posMix, 0, osc, 1)
{
  osc.frequency(tuneTable[60]);
  osc.frequencyModulation(5);

  // as LADDER; the envelope at full scale moves the cutoff 10 octaves (20 Hz to the top)
  filt.octaveControl(10.0f);
  filt.inputDrive(1.8f);
  filt.passbandGain(0.3f);
  filt.frequency(500.0f);

  ampEnv.attack(3.0);
  ampEnv.hold(0.0);
  ampEnv.sustain(1.0);
  ampEnv.release(30.0);

  // envelope for the filter and the scan: attack and decay to 0 (sustain 0), times from
  // ATTACK / DECAY
  modEnv.hold(0.0);
  modEnv.sustain(0.0);
  modEnv.attack(3.0);
  modEnv.decay(30.0);
  modEnv.release(30.0);
  envDc.amplitude(1.0f);
  filtCtl.gain(0.0f);

  setTable(slot);
}

FLASHMEM WavetableSynth::~WavetableSynth()
{
  DEVICE_DESTRUCTOR;
  AudioNoInterrupts();
  osc.table(nullptr, 0);
  wt::release(table);
  AudioInterrupts();
}

FLASHMEM modData2 WavetableSynth::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case envFilt:
      result.defVal = 96; // 75%
      break;
    case wave:
      result.defVal = 0;
      break;
    case width:
      result.defVal = 0; // OFF
      break;
    case attack:
      result.defVal = 14; // RISE 16.1 ms
      break;
    case decay:
      result.defVal = 74; // FALL 2.35 s
      break;
    case envScan:
      result.defVal = 126; // +101%
      break;
    case filtFrq:
      result.defVal = 60; // 492.7 Hz
      break;
    case filtRes:
      result.defVal = 0; // 0%
      break;
  }
  return result;
}

class Synth303 final : public SynthVoice
{
  AudioSynthAcid osc1;

  private:

    uint16_t slideTime_ = 60;
    int8_t oct1;

  public:
    ~Synth303();
    AudioStream& getOutputStream(void) {AudioStream& result {osc1}; return result;};


    Synth303();
    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      osc1.noteOn(tuneTable[constrain(MIDInote + (oct1 * 12), 0, 127)], AudioSynthAcid::accentFromVel(MIDIvel), slide, AudioSynthAcid::punchFromVel(MIDIvel), AudioSynthAcid::accentAmpFromVel(MIDIvel));
    }

    enum param_
    {
      octave,
      waveform, 
      overdrive,
      filtertype,

      modToFilt,
      EnvDecay,
      filtFrq,
      filtRes,
    };
    
    uint8_t getConstModParams() const override  {return 0b11000110;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case octave:
          oct1 = constrain(val, 0, 10) - 5;
          break;
        case waveform:
          osc1.setWaveform(val * (1.0f / 127.0f));
          break;
        case overdrive:
          osc1.setOverdrive(val * (1.0f / 127.0f));
          break;
        case filtertype:
          osc1.setFilterMorph(val * (2.0f / 127.0f));
          break;
        case modToFilt:
          osc1.setEnvMod(val * (1.0f / 127.0f));
          break;
        case EnvDecay:
          osc1.setDecay(val * (1.0f / 127.0f));
          break;
        case filtFrq:
          osc1.setCutoff(val * (1.0f / 152.4f)); // 139.7f)); //127.0f)); -10% cutoff 
          break;
        case filtRes:
          osc1.setResonance(val * (1.0f / 152.4f)); // 127.0f)); -20% de resonancia 
          break;
        

        case slideTime__:
          slideTime_ = val * 8;
          osc1.setSlideTime(slideTime_);
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);
    void noteOff(){
      osc1.noteOff();
    };
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }

};

FLASHMEM Synth303::Synth303() { }

FLASHMEM Synth303::~Synth303(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 Synth303::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case octave:
      result.defVal = 3; 
      break;
    case waveform:
      result.defVal = 100; 
      break;
    case EnvDecay:
      result.defVal = 34; 
      break;
    case filtFrq:
      result.defVal = 28; 
      break;
    case filtRes:
      result.defVal = 55; 
      break;
    case modToFilt:
      result.defVal = 81; 
      break;
    case overdrive:
      result.defVal = 0; 
      break;
  }
  return result;
}

class StereoSuperSaw final : public SynthVoice
{
  private:
    AudioSynthWaveformModulated osc1; 
    AudioSynthWaveformModulated osc2; 
    AudioSynthWaveformModulated osc3; 
    AudioSynthWaveformModulated osc4; 
    AudioSynthWaveformModulated osc5;
    AudioMixer4 mixL1, mixR1;  // osc1-4
    AudioMixer4 mixL, mixR;    // mixL1/R1 + osc5
    AudioMixer4 mix;
    AudioMixer4 mix2;
    AudioSynthWaveformDcExp pitchDc1;
    AudioSynthWaveformDcExp pitchDc2;
    AudioSynthWaveformDcExp pitchDc3;
    AudioSynthWaveformDcExp pitchDc4;
    AudioSynthWaveformDcExp pitchDc5;
    AudioFilterStateVariable filtL;
    AudioFilterStateVariable filtR;
    AudioEffectExpEnvelope ampEnv, ampEnv2; 
    AudioSynthWaveformDc dcFilt;

    const short wave_type[4] = {
    WAVEFORM_SINE,
    WAVEFORM_TRIANGLE,
    WAVEFORM_BANDLIMIT_SAWTOOTH,
    WAVEFORM_BANDLIMIT_SQUARE
    };

    AudioConnection cord1, cord2, cord3, cord4, cord5, cord6, cord7, cord8,
                    cord9, cord10, cord11, cord12, cord13, cord14, cord15,
                    cord16, cord17, cord18, cord19, cord20, cord21, cord22,
                    cord23, cord24, cord25, cord26, cord27, cord28, cord29,
                    cord30, cord31;

    uint8_t waveFormMemory = 2;
    int8_t octave = 0;
    int8_t note = 0;
    uint16_t slideTime_ = 60;
    float detune1 = 0.1;

  public:
    ~StereoSuperSaw();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};
    AudioStream& getOutputStream2(void) {AudioStream& result {ampEnv2}; return result;};

    StereoSuperSaw();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      note = constrain(MIDInote - 60 + (octave * 12), -60, 60);
      pitchDc1.amplitude(note * semiTone, slideTime_ * slide, slide);
      pitchDc2.amplitude((note * semiTone) + detune1, slideTime_ * slide, slide);
      pitchDc3.amplitude((note * semiTone) - detune1, slideTime_* slide, slide);
      pitchDc4.amplitude((note * semiTone) + (detune1 * 2), slideTime_* slide, slide);
      pitchDc5.amplitude((note * semiTone) - (detune1 * 2), slideTime_* slide, slide);
      osc1.amplitude(volumeTable[MIDIvel]);
      osc2.amplitude(volumeTable[MIDIvel]);
      osc3.amplitude(volumeTable[MIDIvel]);
      osc4.amplitude(volumeTable[MIDIvel]);
      osc5.amplitude(volumeTable[MIDIvel]);
      ampEnv.noteOn();
      ampEnv2.noteOn();
    }

    enum param_
    {
      freq,
      waveform, 
      detune,
      filtMode,
      ampEnvAttack,
      ampEnvDecay,
      filtFrq,
      filtRes,
    };
    uint8_t getConstModParams() const override  {return 0b11001000;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case freq:
          octave = constrain(val, 0, 10) - 5;
          break;
        case waveform:
          if(val != waveFormMemory)
          {
            waveFormMemory = val;
            osc1.begin(wave_type[waveFormMemory]);
            osc2.begin(wave_type[waveFormMemory]);
            osc3.begin(wave_type[waveFormMemory]);
            osc4.begin(wave_type[waveFormMemory]);
            osc5.begin(wave_type[waveFormMemory]);
          }
          break;
        case detune:
          detune1 = val * semiTone / 254.0f; // 127.0f; el rango era inusable en su mayoria...
          break;
        case ampEnvAttack:
          ampEnv.attack(decayTable[val]); 
          ampEnv2.attack(decayTable[val]); 
          break;
        case ampEnvDecay:
          ampEnv.release(decayTable[val]); 
          ampEnv2.release(decayTable[val]); 
          break;
        case filtFrq:
          dcFilt.amplitude((2 * val - 127) * (1.0f / 127.0f), 1.4);
          break;
        case filtRes:
          filtL.resonance(val * (4.3f / 127.0f) + 0.7f);
          filtR.resonance(val * (4.3f / 127.0f) + 0.7f);
          break;
        case filtMode:
          if (val <= 63) {
            // Transición de LP a BP (val: 0-63)
            float crossfade = val / 63.0f;
            mix.gain(0, 1.0f - crossfade);  // LP: de 1.0 a 0.0
            mix.gain(1, crossfade);         // BP: de 0.0 a 1.0
            mix.gain(2, 0.0f);              // HP: siempre 0

            mix2.gain(0, 1.0f - crossfade);  // LP: de 1.0 a 0.0
            mix2.gain(1, crossfade);         // BP: de 0.0 a 1.0
            mix2.gain(2, 0.0f);              // HP: siempre 0
          } else {
            // Transición de BP a HP (val: 63-126)
            float crossfade = (val - 63) / 63.0f;
            mix.gain(0, 0.0f);              // LP: siempre 0
            mix.gain(1, 1.0f - crossfade);  // BP: de 1.0 a 0.0
            mix.gain(2, crossfade);         // HP: de 0.0 a 1.0

            mix2.gain(0, 0.0f);              // LP: siempre 0
            mix2.gain(1, 1.0f - crossfade);  // BP: de 1.0 a 0.0
            mix2.gain(2, crossfade);         // HP: de 0.0 a 1.0
           }
          break;
        case slideTime__:
          slideTime_ = val * 8;
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(){
      ampEnv.noteOff();
      ampEnv2.noteOff();
    };
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO; }

};

FLASHMEM StereoSuperSaw::StereoSuperSaw()  :
cord1(pitchDc1, 0, osc1, 0),
cord2(pitchDc2, 0, osc2, 0),
cord3(pitchDc3, 0, osc3, 0),
cord4(pitchDc4, 0, osc4, 0),
cord5(pitchDc5, 0, osc5, 0),

cord6(osc1, 0, mixL1, 0),
cord7(osc2, 0, mixL1, 1),
cord8(osc3, 0, mixL1, 2),
cord9(osc4, 0, mixL1, 3),

cord10(osc1, 0, mixR1, 0),
cord11(osc2, 0, mixR1, 1),
cord12(osc3, 0, mixR1, 2),
cord13(osc4, 0, mixR1, 3),

cord14(mixL1, 0, mixL, 0),
cord15(osc5, 0, mixL, 1),

cord16(mixR1, 0, mixR, 0),
cord17(osc5, 0, mixR, 1),

cord18(mixL, 0, filtL, 0),
cord19(mixR, 0, filtR, 0),

cord20(filtL, 0, mix, 0), // lp
cord21(filtL, 1, mix, 1), // bp
cord22(filtL, 2, mix, 2), // hp

cord23(filtR, 0, mix2, 0), // lp
cord24(filtR, 1, mix2, 1), // bp
cord25(filtR, 2, mix2, 2), // hp

cord26(mix, 0, ampEnv, 0),
cord27(mix2, 0, ampEnv2, 0),
cord28(dcFilt, 0, filtL, 1),
cord29(dcFilt, 0, filtR, 1)

{
  osc1.begin(wave_type[waveFormMemory]);
  osc1.frequency(tuneTable[60]);
  osc1.frequencyModulation(5);
  
  osc2.begin(wave_type[waveFormMemory]);
  osc2.frequency(tuneTable[60]);
  osc2.frequencyModulation(5);
  
  osc3.begin(wave_type[waveFormMemory]);
  osc3.frequency(tuneTable[60]);
  osc3.frequencyModulation(5);
  
  osc4.begin(wave_type[waveFormMemory]);
  osc4.frequency(tuneTable[60]);
  osc4.frequencyModulation(5);
  
  osc5.begin(wave_type[waveFormMemory]);
  osc5.frequency(tuneTable[60]);
  osc5.frequencyModulation(5);

  // Oscilador central (osc1, sin detune extra): más centrado
  mixL1.gain(0, 0.25f);
  mixR1.gain(0, 0.25f);

  // Osciladores con detune simple (osc2/osc3): panorama medio
  mixL1.gain(1, 0.35f);  // osc2 (+detune1) más a la izquierda
  mixR1.gain(1, 0.15f);

  mixL1.gain(2, 0.15f);  // osc3 (-detune1) más a la derecha
  mixR1.gain(2, 0.35f);

  // osc4: panorama extremo derecho
  mixL1.gain(3, 0.05f);
  mixR1.gain(3, 0.45f);

  // Ganancias para mixL/R (mixL1/R1 + osc5)
  mixL.gain(0, 1.0f);  // mixL1
  mixR.gain(0, 1.0f);  // mixR1

  // osc5 (-detune1*2) extremo izquierdo
  mixL.gain(1, 0.45f);
  mixR.gain(1, 0.05f);

  ampEnv.sustain(1.0);
  ampEnv.hold(0.0);

  ampEnv2.sustain(1.0);
  ampEnv2.hold(0.0);

  filtL.octaveControl(4.3f);
  filtL.frequency(500.0f);
  filtR.octaveControl(4.3f);
  filtR.frequency(500.0f);


}

FLASHMEM StereoSuperSaw::~StereoSuperSaw(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 StereoSuperSaw::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case freq:
      result.defVal = 5; 
      break;
    case waveform:
      result.defVal = 2; // saw
      break;
    case detune:
      result.defVal = 30;
      break;
    case ampEnvAttack:
      result.defVal = 5; 
      break;
    case ampEnvDecay:
      result.defVal = 35; 
      break;
    case filtFrq:
      result.defVal = 77; 
      break;
    case filtRes:
      result.defVal = 50; 
      break;
    case filtMode:
      result.defVal = 63; 
      break;
  }
  return result;
}

class RubberSynth final : public SynthVoice
{
    AudioSynthWaveformModulated osc1; 
    AudioSynthWaveformDcExp pitchDc;
    AudioSynthWaveformDc shapeDc;
    AudioFilterStateVariable filtLP;
    AudioFilterStateVariable filtHP;
    AudioEffectExpEnvelope ampEnv; // waveformDecay
    AudioSynthWaveformDc dcFilt, dcAperture;
    AudioMixer4 mixLP, mixHP;
    
    AudioEffectWaveFolder folder;
    AudioMixer4 oscMix;

    const short wave_type[4] = {
    WAVEFORM_SINE,
    WAVEFORM_TRIANGLE,
    WAVEFORM_TRIANGLE_VARIABLE,
    WAVEFORM_BANDLIMIT_PULSE,
    };
  private:

    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    AudioConnection cord7;
    AudioConnection cord8;
    AudioConnection cord9;
    AudioConnection cord10;
    AudioConnection cord11, cord12, cord13, cord14, cord15;

    uint8_t waveFormMemory = 4;
    int8_t octave = 0;
    int8_t note = 0;
    uint16_t slideTime_ = 60;
    uint8_t timbre;
    float aperture = 1.0;

  public:
    ~RubberSynth();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};

    RubberSynth();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      note = constrain(MIDInote - 60 + (octave * 12), -60, 60);
      osc1.amplitude(volumeTable[MIDIvel]);
      pitchDc.amplitude(note * semiTone, slideTime_ * slide, slide);
      ampEnv.noteOn();
    }

    const float waveDc[4] = {0.10f, 0.10f, -1.0f, 0.0f};

    enum param_
    {
      oct,
      waveform, 
      envToShape, 
      filtAperture,

      ampEnvAttack,
      ampEnvDecay,
      filtFrq,
      filtRes,
    };

    uint8_t getConstModParams() const override  {return 0b11001100;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case oct:
          octave = constrain(val, 0, 10) - 5;
          break;
        case waveform:
          if(val != waveFormMemory)
          {
            waveFormMemory = constrain(val, 0, 3);
            osc1.begin(wave_type[waveFormMemory]);
            switch(waveFormMemory)
            {
              case 0: // size folded
              case 1: // tri folded
                oscMix.gain(0, 0.0);
                oscMix.gain(1, 1.0);
                break;
              case 2: // tri variable
              case 3: // pulse
                oscMix.gain(0, 1.0);
                oscMix.gain(1, 0.0);
                break;
            }
            shapeDc.amplitude((timbre / 130.0f) + waveDc[waveFormMemory], 1.4f);
          }
          break;
        case envToShape: // timbre
          if(val != timbre)
          {
            timbre = val;
            shapeDc.amplitude((timbre / 140.0f) + waveDc[waveFormMemory], 1.4f);
          }
          break;
        case ampEnvAttack:
          ampEnv.attack(decayTable[val]); 
          break;
        case ampEnvDecay:
          ampEnv.release(decayTable[val]); 
          break;
        case filtFrq:
          dcFilt.amplitude((2 * val - 127) * (1.0f / 127.0f), 1.4f);
          break;
        case filtAperture:
          dcAperture.amplitude(val * (1.0f / 127.0f), 1.4f);
          break;
        case filtRes:
        {
          float tempF = val * (4.3f / 127.0f) + 0.7f;
          filtLP.resonance(tempF);
          filtHP.resonance(tempF);
        }
          break;
        case slideTime__:
          slideTime_ = val * 8;
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);
    void noteOff(){
      ampEnv.noteOff();
    };
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }

};

FLASHMEM RubberSynth::RubberSynth() :
cord1(osc1, 0, oscMix, 0), 
cord2(filtLP, 0, filtHP, 0), 
cord3(filtHP, 2, ampEnv, 0), 
cord4(pitchDc, 0, osc1, 0),
cord5(shapeDc, 0, osc1, 1),
// filter con DC
cord6(dcFilt, 0, mixLP, 0),
cord7(dcFilt, 0, mixHP, 0),
cord8(dcAperture, 0, mixLP, 1),
cord9(dcAperture, 0, mixHP, 1),
cord10(mixLP, 0, filtLP, 1),
cord11(mixHP, 0, filtHP, 1),

cord12(osc1, 0, folder, 0),
cord13(folder, 0, oscMix, 1),
cord14(oscMix, 0, filtLP, 0),
cord15(shapeDc, 0, folder, 1)

{
  osc1.begin(WAVEFORM_TRIANGLE_VARIABLE);
  osc1.frequency(tuneTable[60]);
  osc1.frequencyModulation(5);

  ampEnv.sustain(1.0);
  ampEnv.hold(0.0);
   
  shapeDc.amplitude(1.0);

  filtHP.frequency(500.0f);
  filtHP.octaveControl(4.3f);
  filtLP.frequency(500.0f);
  filtLP.octaveControl(4.3f);
  mixHP.gain(1, -1.0f);
  
}

FLASHMEM RubberSynth::~RubberSynth(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 RubberSynth::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case oct:
      result.defVal = 5; 
      break;
    case waveform:
      result.defVal = 2; // saw
      break;
    
    case ampEnvAttack:
      result.defVal = 10; 
      break;
    case ampEnvDecay:
      result.defVal = 60; 
      break;
    case filtFrq:
      result.defVal = 70; 
      
      break;
    case filtRes:
      result.defVal = 33; 
      break;
    case filtAperture:
      result.defVal = 10; 
      break;
  }
  return result;
}

// FM: RATIO elige una pareja (ratio A, ratio B) sobre la nota. 64 valores con el centro en el 32 (1:1): hacia arriba,
// lo musical de lo más redondo a lo menos; hacia abajo, lo que no es musical, cada vez más estridente
// name: el intervalo o acorde que forman con la nota (solo las parejas que lo tienen)
struct FmPair { float a, b; char name[6]; };
static const FmPair fmPairs[] PROGMEM = {
    // 0..31: no musicales, de lo más estridente (0) a lo casi armónico (31)
    {1, 6.3f, ""}, {7.07f, 11, ""}, {3.5f, 11, ""}, {1.2f, 5.1f, ""}, {1, 14, ""}, {3.5f, 7, ""}, {2.7f, 4.3f, ""}, {1, 4.2f, ""},
    {3.5f, 4.5f, ""}, {2.76f, 5.4f, ""}, {1, 2.76f, ""}, {2.1f, 3.4f, ""}, {1, 10, ""}, {1.41f, 3.5f, ""}, {1, 3.5f, ""}, {2.5f, 3.5f, ""},
    {1.4f, 2.2f, ""}, {1, 2.4f, ""}, {1.59f, 2.14f, ""}, {1, 1.59f, ""}, {1.41f, 3, ""}, {1, 1.41f, ""}, {1, 7, ""}, {5, 9, ""},
    {4, 7, ""}, {2, 5, ""}, {3, 5, ""}, {2, 4.05f, ""}, {1, 1.51f, ""}, {1, 3.04f, ""}, {1, 2.03f, ""}, {1, 1.03f, ""},
    // 32: el centro
    {1, 1, "UNI"},
    // 33..63: musicales, de lo más redondo a lo menos (nombres únicos: intervalos como grados, acordes por su nombre)
    {1, 2, "OCT"}, {2, 1, "OCT-B"}, {1, 0.5f, "SUB"}, {0.5f, 1, "SUB-B"}, {0.5f, 1.5f, "SUB+5"}, {1, 1.5f, "5TH"}, {1.5f, 2, "PWR"}, {1, 3, "12TH"},
    {1, 4, "2OCT"}, {1, 1.3333f, "4TH"}, {1.3333f, 2, "SUS4"}, {1.25f, 1.5f, "MAJ"}, {1.2f, 1.5f, "MIN"}, {1.125f, 1.5f, "SUS2"}, {1, 1.25f, "3RD"}, {1, 1.2f, "b3"},
    {1.25f, 1.6667f, "MAJ6"}, {1.2f, 1.6667f, "MIN6"}, {1, 1.6667f, "6TH"}, {1, 1.6f, "b6"}, {1.25f, 1.75f, "DOM7"}, {1.2f, 1.8f, "MIN7"}, {1.25f, 1.875f, "MAJ7"}, {1, 1.75f, "b7"},
    {1, 2.25f, "9TH"}, {1, 2.5f, "10TH"}, {1, 1.875f, "7TH"}, {1, 1.125f, "2ND"}, {1.2f, 1.44f, "DIM"}, {1.25f, 1.5625f, "AUG"}, {1, 1.4142f, "b5"},
};
constexpr uint8_t FM_PAIRS = sizeof(fmPairs) / sizeof(fmPairs[0]);

// FM de 4 operadores monofónico: todo el DSP está en AudioSynthFM4; la envolvente de volumen, fuera
class FmSynth final : public SynthVoice
{
    AudioSynthFM4 osc;
    AudioEffectExpEnvelope ampEnv, ampEnvR;   // izquierda y derecha: la misma envolvente
    AudioConnection cord1, cord2;

    uint16_t slideTime_ = 60;

  public:
    ~FmSynth();
    AudioStream& getOutputStream(void) {AudioStream& result {ampEnv}; return result;};
    AudioStream& getOutputStream2() override { return ampEnvR; }

    FmSynth();

    // lo que hay en una posición de MODE
    // el algoritmo (el de la tabla del objeto) de cada posición, de más armónico a más inarmónico:
    // sin moduladores, un par, dos pares, un modulador para tres, y cadenas cada vez más largas
    static uint8_t modeAlgorithm(uint8_t val) {   // 4 bits por posición: 7, 6, 4, 5, 3, 2, 1, 0
      return (0x01235467u >> (((val >> 1) & 7) * 4)) & 15;
    }
    // los algoritmos donde las dos ratios suenan como portadoras: ahí RATIO es un intervalo musical
    static bool modeMusical(uint8_t val) { return modeAlgorithm(val) >= 6; }
    // la onda (la del objeto) de cada bloque de 16: SIN, HALF, ALT, SQR
    static uint8_t modeWave(uint8_t val) {   // 2 bits por bloque: SIN (0), HALF (1), ALT (3), SQR (2)
      return (0xB4u >> (((val >> 4) & 3) * 2)) & 3;
    }
    static bool modeLpg(uint8_t val) { return val & 1; }

    enum param_
    {
      ratio,        // pareja de fmPairs
      mode,         // 16 posiciones por onda: los 8 algoritmos, cada uno por el VCA (pares) y por el LPG (impares)
      detune,       // desafina la ratio B y abre el estéreo (dos copias, una más aguda y otra más grave)
      timbre,       // índice de modulación y, en la segunda mitad, feedback

      modAttack,    // ataque del índice
      modDecay,     // 127 = el índice se queda sostenido
      ampEnvAttack,
      ampEnvDecay,
    };

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      // el glide cubre en slideTime_ el 95% de la distancia
      constexpr float blockMs = AUDIO_BLOCK_SAMPLES * 1000.0f / AUDIO_SAMPLE_RATE_EXACT;
      float glide = 1.0f;
      if(slide && slideTime_ > 3.0f * blockMs) glide = 3.0f * blockMs / slideTime_;
      // la velocity también abre el timbre: del 40 % del índice (suave) al 100 % (127), lineal
      osc.note(tuneTable[MIDInote & 127], volumeTable[MIDIvel], glide, 0.40f + 0.60f * (MIDIvel * (1.0f / 127.0f)));
      ampEnv.noteOn();
      ampEnvR.noteOn();
    }

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case mode:
        {
          osc.mode(modeAlgorithm(val), modeWave(val), modeLpg(val));   // con LPG, la misma envolvente
        }
          break;
        case ratio:
          pair_ = min(val, uint8_t(FM_PAIRS - 1));
          setRatios();
          break;
        case detune:    // cuadrática: ratio B hasta un 3 % (medio semitono) por encima y estéreo hasta un 1,5 % a cada lado
          detune_ = val;
          setRatios();
          break;
        case timbre:
        {
          const float x = val * (1.0f / 127.0f);
          // índice (hasta 8 radianes): cuadrática hasta 0.4, frena sin esquina y llega al tope en 0.7
          float index = 1.0f;
          if(x < 0.4f) index = x * x * (1.0f / 0.28f);
          else if(x < 0.7f) index = 1.0f - (0.7f - x) * (0.7f - x) * (1.0f / 0.21f);
          // feedback (hasta 2.5 radianes): entra desde cero en 0.55, cúbico, muy poco a poco.
          // Sin moduladores, todo el recorrido
          const float fb = x > 0.55f ? (x - 0.55f) * (1.0f / 0.45f) : 0.0f;
          osc.timbre(index * 8.0f, fb * fb * fb * 2.5f, x * x * 2.5f);
        }
          break;
        case modAttack:
        {
          constexpr float blockMs = AUDIO_BLOCK_SAMPLES * 1000.0f / AUDIO_SAMPLE_RATE_EXACT;
          osc.indexAttack(val == 0 ? 1.0f : blockMs / decayTable[val]);
        }
          break;
        case modDecay:
        {
          // por bloque: cae al 5% en el tiempo de la tabla
          constexpr float blockMs = AUDIO_BLOCK_SAMPLES * 1000.0f / AUDIO_SAMPLE_RATE_EXACT;
          osc.indexDecay(val >= 127 ? 1.0f : expf(-3.0f * blockMs / decayTable[val]));
        }
          break;
        case ampEnvAttack:
          ampEnv.attack(decayTable[val]);
          ampEnvR.attack(decayTable[val]);
          break;
        case ampEnvDecay:
          ampEnv.release(decayTable[val]);
          ampEnvR.release(decayTable[val]);
          break;
        case slideTime__:
          slideTime_ = val * 8;
          break;
      }
    }

    uint8_t getConstModParams() const override { return 0b00001000; } // TIMBRE
    modData2 defParamSet(uint8_t track, uint8_t param);
    void noteOff() { ampEnv.noteOff(); ampEnvR.noteOff(); };
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO; }
    float soundingFreq() const { return osc.soundingFreq(); }

  private:
    uint8_t pair_ = 44, detune_ = 55;
    void setRatios() {
      const float x = detune_ * detune_ * (1.0f / (127.0f * 127.0f));
      osc.ratios(fmPairs[pair_].a, fmPairs[pair_].b * (1.0f + 0.03f * x));
      osc.spread(0.04f * x * (detune_ * (1.0f / 127.0f)));   // cúbica: poco abajo, hasta un 4 % a cada lado arriba
    }
};

FLASHMEM FmSynth::FmSynth() : cord1(osc, 0, ampEnv, 0), cord2(osc, 1, ampEnvR, 0)
{
  osc.gate(&ampEnv);
  ampEnv.sustain(1.0f);
  ampEnv.hold(0.0f);
  ampEnvR.sustain(1.0f);
  ampEnvR.hold(0.0f);
}

FLASHMEM FmSynth::~FmSynth(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 FmSynth::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case mode:
      result.defVal = 9;   // senoidal, (4>3 + 2)>1, LPG
      break;
    case ratio:
      result.defVal = 44;   // MAJ
      break;
    case detune:
      result.defVal = 55;  // ratio B 0,6 % arriba, estéreo 0,33 % a cada lado
      break;
    case timbre:
      result.defVal = 62;  // índice casi al tope, sin feedback
      break;
    case modAttack:
      result.defVal = 0;   // el índice entra de golpe
      break;
    case modDecay:
      result.defVal = 64;
      break;
    case ampEnvAttack:
      result.defVal = 8;
      break;
    case ampEnvDecay:
      result.defVal = 68;
      break;
  }
  return result;
}

class ComplexRaw final : public SynthVoice
{
  private:
    AudioSynthWaveformModulated osc1; 
    AudioSynthWaveformModulated osc2; 
    AudioEffectMultiply vca;
    AudioSynthWaveformDc modDc;
    AudioSynthWaveformDc ampDc;
    AudioEffectWaveFolder folder;
    AudioMixer4 pitchMix; // 0: mod env, 1: pitchDc (nota)
    AudioAmplifier shapeModAmp;
    AudioMixer4 outMix;
    AudioMixer4 modMix;
    AudioMixer4 ampMix;
    AudioEffectEnvelope modEnv; 
    AudioSynthWaveformDcExp pitchDc, pitchDc2;
    AudioAmplifier muteAmp; // IS_RAW: corta la salida en mute (con slew)

    const short wave_type[4] = {
    WAVEFORM_SINE,
    WAVEFORM_TRIANGLE,
    WAVEFORM_TRIANGLE_VARIABLE,
    WAVEFORM_BANDLIMIT_PULSE,
    };

    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5;
    AudioConnection cord6;
    AudioConnection cord7;
    AudioConnection cord8;
    AudioConnection cord9;
    AudioConnection cord10;
    AudioConnection cord11;
    AudioConnection cord12;
    AudioConnection cord13;
    AudioConnection cord14;
    AudioConnection cord15;
    AudioConnection cord16, cord17, cord18;

    uint8_t waveFormMemory = 2;
    int8_t octave = 0;
    int8_t note = 0;
    uint8_t lastMIDInote = 60;
    uint8_t index1 = 0;
    uint8_t modType1 = 0;
    uint8_t attack_, decay_;
    bool envTriggered = false;
    uint16_t slideTime_ = 60;
    int8_t osc2pitch_ = 7;

  public:
    ~ComplexRaw();
    AudioStream& getOutputStream(void) {AudioStream& result {muteAmp}; return result;};

    ComplexRaw();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDIvel;
      lastMIDInote = MIDInote;
      updatePitch(slide);
      if(envTriggered == false)
      {
        modEnv.noteOn();
        if((attack_ == 0 && decay_ == 127))
        {
          envTriggered = true;
        }
      }
    }

    enum param_
    {
      oct,
      waveform,
      osc2Pitch,
      index,
      timbre,
      modType,
      modAttack,
      modDecay
    };

    uint8_t getConstModParams() const override  {return 0b00011000;}

    enum modTypes
    {
      pitch_modulation,
      phase_modulation,
      timbre_modulation,
      ring_modulation,
    };

    void updatePitch(bool slide)
    {
      note = constrain(lastMIDInote - 60 + (octave * 12), -60, 60);
      // en phase modulation la entrada 0 es fase, afinamos directamente (sin slide)
      if(modType1 == phase_modulation)
        osc1.frequency(tuneTable[note + 60]);
      pitchDc.amplitude(note * semiTone, float(slideTime_ * slide), slide);
      pitchDc2.amplitude((note + osc2pitch_) * semiTone, float(slideTime_ * slide), slide);
    }

    void setFmMode()
    {
      osc1.frequencyModulation(5.0);
      osc1.frequency(tuneTable[60]);
      pitchMix.gain(1, 1.0); // nota via pitchDc
    }

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case oct:
        {
          int8_t newOctave = constrain(val, 0, 10) - 5;
          if(newOctave != octave)
          {
            octave = newOctave;
            updatePitch(false);
          }
          break;
        }
        case waveform:
          val = constrain(val, 0, 3);
          if(val != waveFormMemory)
          {
            waveFormMemory = val;
            osc1.begin(wave_type[waveFormMemory]);
            switch(waveFormMemory)
            {
              case 0: // size folded
              case 1: // tri folded
                outMix.gain(0, 0.0);
                outMix.gain(1, 1.0);
                break;
              case 2: // tri variable
              case 3: // pulse
                outMix.gain(0, 1.0);
                outMix.gain(1, 0.0);
                break;
            }
          }
          break;
        case osc2Pitch:
          osc2pitch_ = val - 60;
          break;
        case index:
          index1 = val;
          osc2.amplitude(volumeTable[index1]);
          break;
        case timbre:
          modDc.amplitude(volumeTable[val], 1.4f); 
          break;
        case modType:
          if(val != modType1)
          {
            switch(val)
            {
              case pitch_modulation:
                setFmMode();
                pitchMix.gain(0, 1.0); // on
                modMix.gain(1, 0.0);
                ampMix.gain(1, 0.0);
                ampDc.amplitude(1.0);
                break;
              case phase_modulation:
                osc1.phaseModulation(1800.0);
                pitchMix.gain(0, 1.0); // on
                pitchMix.gain(1, 0.0); // pitchDc sumaría fase, no afinación
                modMix.gain(1, 0.0);
                ampMix.gain(1, 0.0);
                ampDc.amplitude(1.0);
                break;
              case timbre_modulation:
                setFmMode();
                pitchMix.gain(0, 0.0);
                modMix.gain(1, 1.0); // on
                ampMix.gain(1, 0.0);
                ampDc.amplitude(1.0);
                break;
              case ring_modulation:
                setFmMode();
                pitchMix.gain(0, 0.0);
                modMix.gain(1, 0.0);
                ampMix.gain(1, 1.0);  // on!
                ampDc.amplitude(1.0f - volumeTable[index1]);
                break;
            }
            modType1 = val;
            if(modType1 == phase_modulation) updatePitch(false);
          }
          break;
        case modAttack:
          attack_ = val;
          modEnv.attack(decayTable[val]);
          if(val != 0) envTriggered = false;
          break;
        case modDecay:
          decay_ = val;
          if(val == 127)
          modEnv.sustain(1.0f);
          else
          {
            modEnv.sustain(0.0f);
            modEnv.decay(decayTable[val + 1]);
            envTriggered = false;
          }
          break;

        case slideTime__:
          slideTime_ = val * 8;
          break;
        case mute__:
          muteAmp.gain(val ? 0.0f : 1.0f);
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);
    void noteOff(){
    };
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | ASSIGN_OUTPUT | IS_RAW; }

};

FLASHMEM ComplexRaw::ComplexRaw() :

// clean
cord2(osc1, 0, outMix, 0),  
// folder
cord3(osc1, 0, folder, 0),  
cord4(folder, 0, outMix, 1),  
// salida
cord5(outMix, 0, vca, 0),  

cord6(ampDc, 0, ampMix, 0),  
cord7(modEnv, 0, ampMix, 1),  
cord8(ampMix, 0, vca, 1),  
// timbre
cord9(modDc, 0, modMix, 0),  
cord10(modEnv, 0, modMix, 1),
cord11(modMix, 0, osc1, 1), // shape
cord12(modMix, 0, folder, 1), 

// pitch: una entrada solo admite un cable, así que sumamos mod + nota
cord13(modEnv, 0, pitchMix, 0),
cord14(pitchDc, 0, pitchMix, 1),
cord15(osc2, 0, modEnv, 0),
cord16(pitchMix, 0, osc1, 0), // fm & pm
cord17(pitchDc2, 0, osc2, 0),
cord18(vca, 0, muteAmp, 0)

{
  muteAmp.gain(1.0f);
  muteAmp.slew(true);
  osc1.begin(1.0, tuneTable[60], wave_type[waveFormMemory]);
  osc1.amplitude(1.0);
  osc1.frequencyModulation(5);
  
  osc2.begin(1.0f, tuneTable[60], WAVEFORM_SINE);
  osc2.frequencyModulation(5);

  ampDc.amplitude(1.0);

  modEnv.hold(0.0);
}

FLASHMEM ComplexRaw::~ComplexRaw(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 ComplexRaw::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case oct:
      result.defVal = 5; 
      break;
    case waveform:
      result.defVal = 2; // saw
      break;
    case osc2Pitch:
      result.defVal = 60 + 7;
      break;
    case index:
      result.defVal = 100;
      break;
    case timbre:
      result.defVal = 10;
      break;
    case modType:
      result.defVal = 2; // timbre_modulation;
      break;
    case modAttack:
      result.defVal = 0;
      break;
    case modDecay:
      result.defVal = 127;
      break;
  }
  return result;
}

class RawOscillator final : public SynthVoice
{
    AudioSynthWaveformModulated osc1, osc2, osc3; 
    AudioSynthWaveformDcExp pitchDc;
    AudioMixer4 mix;
    AudioAmplifier muteAmp; // IS_RAW: corta la salida en mute (con slew)
    const short wave_type[4] = {
    WAVEFORM_SINE,
    WAVEFORM_TRIANGLE,
    WAVEFORM_BANDLIMIT_SAWTOOTH,
    WAVEFORM_BANDLIMIT_SQUARE
    };
  private:

    AudioConnection cord1, cord2, cord3, cord4, cord5, cord6, cord7;

    uint8_t waveFormMemory = 2;
    uint8_t waveFormMemory2 = 2;
    uint8_t waveFormMemory3 = 2;
    int8_t octave = 0;
    int8_t note = 0;
    uint16_t slideTime_ = 60;
    uint8_t slew = 60;

  public:
    ~RawOscillator();
    AudioStream& getOutputStream(void) {AudioStream& result {muteAmp}; return result;};

    RawOscillator();
    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDIvel;
      note = constrain(MIDInote - 60 + (octave * 12), -60, 60);
      pitchDc.amplitude(note * semiTone, (slideTime_ * slide) + slew, slide);
    }

    enum param_
    {
      oct,
      waveform,
      slewTime,
      pitch2,

      level2,
      waveform2,
      level3,
      waveform3,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case oct:
          octave = constrain(val, 0, 10) - 5;
          break;
        case waveform:
          // val = constrain(val, 0, 3);
          if(val != waveFormMemory)
          {
            waveFormMemory = val;
            osc1.begin(wave_type[waveFormMemory]);
          }
          break;
        case slewTime:
          slew = val * 2;
          break;
        case pitch2:
          osc2.frequency(tuneTable[48 + val]);
          break;
        case level2:
          mix.gain(1, volumeTable[val]);
          break;
        case waveform2:
          if(val != waveFormMemory2)
          {
            waveFormMemory2 = val;
            osc2.begin(wave_type[waveFormMemory2]);
          }
          break;
        case level3:
          mix.gain(2, volumeTable[val]);
          break;
        case waveform3:
          if(val != waveFormMemory3)
          {
            waveFormMemory3 = val;
            osc3.begin(wave_type[waveFormMemory3]);
          }
          break;
        
        case slideTime__:
          slideTime_ = val * 8;
          break;
        case mute__:
          muteAmp.gain(val ? 0.0f : 1.0f);
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);
    void noteOff(){
    };

    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | ASSIGN_OUTPUT | IS_RAW; }

};

FLASHMEM RawOscillator::RawOscillator() :
cord1(osc1, 0, mix, 0),  
cord2(osc2, 0, mix, 1),  
cord3(osc3, 0, mix, 2),  
cord4(pitchDc, 0, osc1, 0),
cord5(pitchDc, 0, osc2, 0),
cord6(pitchDc, 0, osc3, 0),
cord7(mix, 0, muteAmp, 0)
{
  muteAmp.gain(1.0f);
  muteAmp.slew(true);
  osc1.begin(0.5, tuneTable[60], wave_type[waveFormMemory]);
  osc1.frequencyModulation(5);
  
  osc2.begin(0.5, tuneTable[48], wave_type[waveFormMemory]);
  osc2.frequencyModulation(5);
  
  osc3.begin(0.5, tuneTable[48], wave_type[waveFormMemory]);
  osc3.frequencyModulation(5);

}

FLASHMEM RawOscillator::~RawOscillator(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 RawOscillator::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case oct:
      result.defVal = 5; 
      break;
    case waveform:
    case waveform2:
    case waveform3:
      result.defVal = 2; // saw
      break;
    case level2:
    case level3:
      result.defVal = 63;
      break;
    case slewTime:
      result.defVal = 10; 
      break;
    case pitch2:
      result.defVal = 19; 
      break;
  }
  return result;
}

class PluckSynth2 final : public SynthVoice
{
  
  private:
  
    AudioSynthKarplusStrong2 osc1; 
    AudioSynthKarplusStrong2 osc2; 
    AudioMixer4 mixL, mixR;
    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;

    uint8_t harmonicN;
    // float harmonic;
    float harmonicLvl;
    uint8_t velo;
    int8_t octave = 0;
    int note = 0;
    int8_t mode1 = 0;
    bool firstVoice = true;
    // float const harmonics[17] = 
    float const harmonics[31] = 
        // FOLDED
        {1.005f, 1.5f, 2.0f, /* 2.25f, */ 2.5f,/*  2.75f, */ 3.0f, /* 3.25f, */ 3.5f, /* 3.75f, */ 
        4.0f,  4.5f, 5.0f, 5.5f, 6.0f, 6.5f, 7.0f, 7.5f, 8.0f, 8.5f, 9.0f, 9.5f, 10.0f, 10.5f, 
        11.0f, 11.5f, 12.0f, 12.5f, 13.0f, 13.5f, 14.0f, 14.5f, 15.0f, 15.5f, 16.0f};
        // {1.005f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f, 
        // 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f};

  public:
    ~PluckSynth2();
    AudioStream& getOutputStream(void) { return mixL;};
    AudioStream& getOutputStream2(void) { return mixR;};

    PluckSynth2();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)slide;
      note = MIDInote + (octave * 12);
      if(note < 24) {
        note = 24 + (note % 12);
      }
      else if(note > 127) {
        note = 108 + (note % 12);
      }

      if(mode1 == 0) // duophonic
      {
        if(firstVoice == true)
        {
          osc1.noteOn(tuneTable[note], volumeTable[MIDIvel]);
          firstVoice = false;
        }
        else
        {
          osc2.noteOn(tuneTable[note], volumeTable[MIDIvel]);
          firstVoice = true;
        } 
      }
      else
      {
        osc1.noteOn(tuneTable[note], volumeTable[MIDIvel]);
        osc2.noteOn(tuneTable[note] * harmonics[harmonicN], volumeTable[MIDIvel] * harmonicLvl);
      }
    }

    enum param_
    {
      oct,
      mode,
      stereo,
      damp, 
      
      decay,
      release,
      harmonicNumber, 
      HarmonicLevel,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case oct:
          octave = constrain(val, 0, 10) - 5;
          break;
        
        case mode:
          mode1 = val;
          // 0 duaophonic
          // 1 harmonic
          // 2 harmonic gated 
          break;

        case decay:
          osc1.setDecayTime(decayTable[val] * 5.0f);
          osc2.setDecayTime(decayTable[val] * 5.0f);
          break;
        
        case damp:
          osc1.setBrightness(val * (1.0f / 127.0f));
          osc2.setBrightness(val * (1.0f / 127.0f));
          break;

        case stereo:
          mixL.gain(1, val / 126.0f);
          mixL.gain(0, (126 - val) / 126.0f);
          mixR.gain(1, (126 - val) / 126.0f);
          mixR.gain(0, val / 126.0f);
          break;
        
        case harmonicNumber:
          harmonicN = val;
          break;

        case release:
          osc1.setReleaseTime(decayTable[val]);
          osc2.setReleaseTime(decayTable[val]);
          break;

        case HarmonicLevel:
          harmonicLvl = val * (1.0f / 127.0f);
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);
    void noteOff(){
      if(mode1 == 2)
      {
        osc1.noteOff(0.0f);
        osc2.noteOff(0.0f);
      }
    };
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO; }

};

FLASHMEM PluckSynth2::PluckSynth2():
cord1(osc1, 0, mixL, 0),
cord2(osc1, 0, mixR, 0),
cord3(osc2, 0, mixL, 1),
cord4(osc2, 0, mixR, 1)
{
  mixL.gain(0, 0.5f);
  mixR.gain(1, 0.5f);
}

FLASHMEM PluckSynth2::~PluckSynth2(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 PluckSynth2::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case oct:
      result.defVal = 5; 
      break;
    case harmonicNumber:
      result.defVal = 2;
      break;
    case HarmonicLevel:
      result.defVal = 127;
      break;
    case decay:
      result.defVal = 100;
      break;
    case release:
      result.defVal = 50;
      break;
    case damp:
      result.defVal = 100;
      break;
    case stereo:
      result.defVal = 15;
      break;
  }
  return result;
}

class samplePlayer final : public SynthVoice
{
    AudioPlaySdResmp wave;
    AudioFilterStateVariable filtL, filtR;
    AudioMixer4 mixL, mixR;
    AudioAmplifier amp, amp2;
    AudioEffectExpEnvelope envL, envR;
    AudioConnection cord1, cord2, cord3, cord4, 
      cord5, cord6, cord7, cord8, cord9, cord10,
      cord11, cord12;

  private:

    char sampleName[40] = "";
    uint8_t bank = 0;
    uint8_t sample;
    uint8_t decay = 128; // fuerza actualzación
    uint8_t mode = 0;      // modeType_ (MODE): con %3 sale el tipo (one shot, gate, loop); >= REVERSE, hacia atrás
    uint8_t pitchIdx = 60; // para aplicar el signo de la velocidad en noteOn
    uint32_t start;

    void updateEnv(); // DECAY como decay (one shot) o como release (gate y loop)

  public:
    ~samplePlayer();

    enum modeType_ { ONE_SHOT, GATE, LOOP, REVERSE, REV_GATE, REV_LOOP };

    AudioStream& getOutputStream(void) {AudioStream& result {envL}; return result;};
    AudioStream& getOutputStream2() override { return envR; }

    // los samples de la SD han cambiado: soltar el fichero abierto (lo llama releaseSdPlayers)
    void forgetFile() { wave.forgetFile(); }
    // stop y mute (stopSdOneShots): en one shot, fundido corto con el release (en gate y loop ya lo hace el noteOff)
    void stopOneShot() { if(mode % 3 == ONE_SHOT) { envL.noteOff(); envR.noteOff(); } }

    samplePlayer( );

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)MIDIvel;
      (void)slide;
      // en los dos sentidos suena el tramo de START al final; hacia atrás, del final a START
      const uint32_t size = audioTable[bank][sample].size;
      const bool rev = mode >= REVERSE;
      const bool loop = mode % 3 == LOOP;
      wave.setPlaybackRate(rev ? -pitch[pitchIdx] : pitch[pitchIdx]);
      wave.setPlayStart(play_start_arbitrary, rev ? (size ? size - 1 : 0) : start);
      if(loop) // un solo cabezal, sin crossfade
      {
        wave.setLoopType(looptype_repeat);
        wave.setLoopStart(start);
        wave.setLoopFinish(size);
      }
      else wave.setLoopType(looptype_none);
      envL.noteOn();
      envR.noteOn();
      #ifdef ARK_DEBUG
      Serial.print("SD player: ");
      Serial.println(sampleName);
      #endif

      wave.playRaw(sampleName, audioTable[bank][sample].channels);
      // sin loop, playRaw pone el tramo en todo el fichero: hacia atrás, el final es START
      if(rev && !loop) wave.setLoopStart(start);
    }

    enum param_
    {
      setSample,
      setSampleBank,
      setPitch,
      setStart,

      setAmp,
      setDecay,
      setCutoff,
      setMode,
    };

    uint8_t getConstModParams() const override  {return 0b01000000;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case setSample:
          sample = val;          
          break;
        case setSampleBank:
          if(val < MAX_SAMPLE_BANKS) bank = val;

          sample = constrain(sample, 0, maxWav[bank] - 1);
          sprintf(sampleName, "%s/%d/%s", "SAMPLES", bank + 1, audioTable[bank][sample].fileName);
          break;
        case setPitch:
          if(val > 120) val = 120;
          pitchIdx = val;
          wave.setPlaybackRate(mode >= REVERSE ? -pitch[val] : pitch[val]);
          break;
        case setStart:
          {
            start = (audioTable[bank][sample].size * val) / 127;
          }  
          break;
        case setDecay:
          if(val != decay)
          {
            decay = val;
            updateEnv();
          }
          break;
        case setMode: // se aplica en la siguiente nota
          if(val > REV_LOOP) val = REV_LOOP;
          if(val != mode)
          {
            mode = val;
            updateEnv();
          }
          break;
        case setAmp:
          amp.gain(volumeTable[val]);
          amp2.gain(volumeTable[val]);
          break;
        case setCutoff:
          if(val < 63)  // LP
          {
            mixL.gain(0, 1.0f);
            mixL.gain(1, 0.0f);
            mixL.gain(2, 0.0f);

            mixR.gain(0, 1.0f);
            mixR.gain(1, 0.0f);
            mixR.gain(2, 0.0f);

            filtL.frequency(filterTable[(val * 2) + 3]);
            filtR.frequency(filterTable[(val * 2) + 3]);
          }
          else if(val > 63) // HP
          {
            mixL.gain(0, 0.0f);
            mixL.gain(1, 0.0f);
            mixL.gain(2, 1.0f);

            mixR.gain(0, 0.0f);
            mixR.gain(1, 0.0f);
            mixR.gain(2, 1.0f);
            filtL.frequency(filterTable[(val - 64) * 2]);
            filtR.frequency(filterTable[(val - 64) * 2]);
          }
          else // val == 63 bypass
          {
            mixL.gain(0, 0.0f);
            mixL.gain(1, 1.0f);
            mixL.gain(2, 0.0f);
            mixR.gain(0, 0.0f);
            mixR.gain(1, 1.0f);
            mixR.gain(2, 0.0f);
          }
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void)
    {
      if(mode % 3 == ONE_SHOT) return;
      envL.noteOff();
      envR.noteOff();
      // el loop se suelta: el sample sigue hasta su final y deja de leer la SD
      if(mode % 3 == LOOP) wave.setLoopType(looptype_none);
    };
    bool isPlaying(void) {return wave.isPlaying();};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO; }
};

FLASHMEM samplePlayer::samplePlayer( ): 
cord1(wave, 0, filtL, 0),  
cord2(wave, 1, filtR, 0),

cord3(filtL, 0, mixL, 0), //lp L
cord4(wave, 0, mixL, 1),
cord5(filtL, 2, mixL, 2), //hp L

cord6(filtR, 0, mixR, 0), //lp R
cord7(wave, 1, mixR, 1),  
cord8(filtR, 2, mixR, 2), //hp R

cord9(mixL, 0, amp, 0),
cord10(mixR, 0, amp2, 0),

cord11(amp, 0, envL, 0),
cord12(amp2, 0, envR, 0)
{
  wave.enableInterpolation(true);
  wave.stopWhenSilent(&envL); // deja de leer la SD cuando la envolvente acaba
  AudioEventResponder::setForceResponse(true); 
  wave.setLoopType(loop_type::looptype_none);
  envL.attack(0.0f);
  envR.attack(0.0f);
  envL.hold(0.0f);
  envR.hold(0.0f);
}

FLASHMEM void samplePlayer::updateEnv()
{
  if(decay > 127) return; // aún sin DECAY
  if(mode % 3 != ONE_SHOT) // gate y loop: suena mientras dure la nota, DECAY = release
  {
    envL.sustain(1.0f);
    envR.sustain(1.0f);
    envL.release(decayTable[decay]);
    envR.release(decayTable[decay]);
  }
  else
  {
    // en one shot el release solo lo usa la parada de stop y mute (stopOneShot)
    envL.release(10.0f);
    envR.release(10.0f);
    if(decay < 127)
    {
      envL.decay(decayTable[decay + 1]);
      envR.decay(decayTable[decay + 1]);
      envL.sustain(0.0f);
      envR.sustain(0.0f);
    }
    else
    {
      envL.sustain(1.0f);
      envR.sustain(1.0f);
    }
  }
}

FLASHMEM samplePlayer::~samplePlayer(){
  DEVICE_DESTRUCTOR;
}

FLASHMEM modData2 samplePlayer::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case setSample:
      result.defVal = 0; // no es 60 para que suene el sample seleccionado con C4!
      result.source = TRACK_NOTE_1 + track;
      result.amount = 100;
      break;
    case setSampleBank:
      result.defVal = 0;
      break;
    case setPitch:
      result.defVal = 60;
      result.amount = 100;
      break;
    case setStart:
      break;
    case setCutoff:
      result.defVal = 63;
      break;
    case setAmp:
      result.defVal = 64;
      result.source = TRACK_VELOCITY_1 + track;
      result.amount = 50;
      break;
    case setDecay:
      result.defVal = 127;
      break;

  }
  return result;
} 

class samplePlayerMelodic final : public SynthVoice
{
  public:
    SamplePoolManager myPool;
    AudioPlayArrayResmp wave;
  private:

    AudioAmplifier amp;
    AudioAmplifier amp2;
    AudioEffectExpEnvelope env;
    AudioEffectExpEnvelope env2;
    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    uint8_t poolSlot = 0;  // Solo esto!
    uint8_t channels;  // Solo esto!
    uint32_t loopStart;
    uint32_t loopEnd;
    uint8_t loopType;
    uint32_t loopCrossfade;
    uint8_t loopPos;
    uint8_t loopSize = 1;

    int16_t* buffer;
    uint32_t audio_samples;

  public:
    
    bool ready = false;

    ~samplePlayerMelodic();

    AudioStream& getOutputStream(void) {AudioStream& result {amp}; return result;};
    AudioStream& getOutputStream2() override { return amp2; }


    samplePlayerMelodic( );
    
    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)slide;
      if(ready){
        amp.gain(volumeTable[MIDIvel]);
        amp2.gain(volumeTable[MIDIvel]);
        env.noteOn();
        env2.noteOn();

        if(loopType > 3) wave.setPlayStart(play_start_arbitrary, loopStart);
        else wave.setPlayStart(play_start_sample);
        // modos 4 y 5 (sin loop): el tamaño "efectivo" acaba en loopEnd, así la librería para ahí.
        // solo en estos modos: en 6 y 7 _file_samples se usa para el crossfade y debe ser el real
        wave.playRaw(buffer, (loopType == 4 || loopType == 5) ? loopEnd : audio_samples, channels);
        wave.setLoopStart(loopStart);
        wave.setLoopFinish(loopEnd);
      }

    }

    enum param_
    {
      setSample,
      setPitch,
      attack, //
      decay, //
      setLoopType,
      setCrossfade,
      setLoopStart, // LOOP POS
      setLoopEnd,   // LOOP SIZE
    };

    uint8_t getConstModParams() const override  {return 0b11100000;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case setSample:
          val = constrain(val, 0, 15);
          if(poolSlot != val || ready == false)
          {
            bool ready2 = ready;
            poolSlot = val;
            ready = myPool.isSlotLoaded(poolSlot);
            if(ready) {
              channels = myPool.getChannels(poolSlot);

              audio_samples = myPool.getSamples(poolSlot);  // ✓ (sin dividir)

              buffer = myPool.getBuffer(poolSlot);
            }

          }
          break;
        case attack:
          env.attack(decayTable[val]);
          env2.attack(decayTable[val]);
          break;
        case decay:
          env.release(decayTable[val]);
          env2.release(decayTable[val]);
          break;
        case setPitch:
          if(val > 120) val = 0;
          wave.setPlaybackRate(pitch[val]);
          break;
        case setLoopType:
          loopType = constrain(val, 0, 7);
          switch(loopType)
          {
            case 0:
            case 1:
            case 4:
            case 5:
              wave.setLoopType(looptype_none);
              wave.setUseDualPlaybackHead(false);
              break;
            case 2:
            case 6:
              wave.setLoopType(looptype_repeat);
              wave.setUseDualPlaybackHead(true);
              break;
            case 3:
            case 7:
              wave.setLoopType(looptype_pingpong);
              wave.setUseDualPlaybackHead(true);
              break;
          }
          break;

        case setLoopStart:   // loop pos (val ≤ 126 garantizado fuera)
          loopPos = val;
          loopStart = (audio_samples * loopPos) / 127;
          loopEnd   = (audio_samples * constrain(loopPos + loopSize, loopPos + 1, 127)) / 127;
          // primero el marcador que se aleja, luego el que se acerca, para no
          // pasar por un estado transitorio con start >= finish
          if (loopStart >= (uint32_t)wave.getLoopFinish()) {
              wave.setLoopFinish(loopEnd);
              wave.setLoopStart(loopStart);
          } else {
              wave.setLoopStart(loopStart);
              wave.setLoopFinish(loopEnd);
          }
          break;
        case setLoopEnd:     // loop size (val ≤ 127 garantizado fuera)
          if(val == loopSize) break;
          loopSize = val;                     // tamaño RELATIVO, tal cual
          loopEnd = (audio_samples * constrain(loopPos + loopSize, loopPos + 1, 127)) / 127;
          wave.setLoopFinish(loopEnd);
          break;
        case setCrossfade:
          // el crossfade máximo es la mitad de la muestra...
          wave.setCrossfadeDurationInSamples((audio_samples * val) / 254);
          break;
        case reload__: // el sample pool ha recargado un slot: se vuelve a leer en el próximo setSample
          ready = false;

          break;
      }
    }

private:


public:
    uint32_t getPosition()
    {
      uint32_t pos = 0;
      if(ready == true)
      {
        pos = wave.positionMillis() * 158 / ((audio_samples * 10 * channels) / 441); 
      }
      return pos;
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void)
    {
      if(loopType != 0 && loopType != 4)
      {
        env.noteOff();
        env2.noteOff();

      }
    };
    
    bool isPlaying(void) {return wave.isPlaying();}
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO | IS_PSRAM_SAMPLER | NO_SCOPE; }

};

FLASHMEM samplePlayerMelodic::samplePlayerMelodic( ): 
cord1(wave, 0, env, 0), // cord2(env, 0, amp, 0)
cord2(wave, 1, env2, 0),
cord3(env, 0, amp, 0),  
cord4(env2, 0, amp2, 0)
{
  wave.enableInterpolation(true);
  wave.stopWhenSilent(&env); // en loop, deja de repetir cuando acaba el release
  env.sustain(1.0);
  env.hold(0.0);
  env2.sustain(1.0);
  env2.hold(0.0);
}

FLASHMEM samplePlayerMelodic::~samplePlayerMelodic() {
  DEVICE_DESTRUCTOR;

}

FLASHMEM modData2 samplePlayerMelodic::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case setPitch:
      result.defVal = 60;
      result.source = TRACK_NOTE_1 + track;
      result.amount = 100;
      break;
    case attack:
      result.defVal = 5;
      break;
    case decay:
      result.defVal = 20;
      break;
    case setLoopStart:
      result.defVal = 0;
      break;
    case setLoopEnd:
      result.defVal = 127;
      break;
    case setLoopType:
      result.defVal = 0;  
      break;
  }
  return result;
}

class samplePlayerGranular : public SynthVoice
{
  public:
    SamplePoolManager myPool;
    AudioSynthGranular wave;
  protected:

    AudioAmplifier amp;
    AudioAmplifier amp2;
    AudioConnection cord1;
    AudioConnection cord2;
    uint8_t poolSlot = 0;  // Solo esto!
    uint8_t channels;  // Solo esto!

    int16_t* buffer;
    uint32_t audio_samples;

    
  public:
    
    bool ready = false;

    ~samplePlayerGranular();

    AudioStream& getOutputStream(void) {AudioStream& result {amp}; return result;};
    AudioStream& getOutputStream2() override { return amp2; }


    samplePlayerGranular( );
    
    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)slide;
      if(ready){
        amp.gain(volumeTable[MIDIvel]);
        amp2.gain(volumeTable[MIDIvel]);

        if(MIDInote > 91) MIDInote -= 12;
        if(MIDInote > 91) MIDInote -= 12;
        if(MIDInote > 91) MIDInote -= 12;
        wave.noteOn(pitch[MIDInote]);
      }
    }

    enum param_
    {
      setSample,
      grainSize,
      density, 
      texture,  

      attack, 
      decay, 
      position,
      spray, 
    };

    uint8_t getConstModParams() const override  {return 0b11001111;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case setSample: // 0..15 slot, 16..31 el mismo slot con los granos en los tics (SYNC)
          wave.setSync(val > 15);
          val &= 15;
          if(poolSlot != val || ready == false)
          {
            poolSlot = val;
            ready = myPool.isSlotLoaded(poolSlot);
            if(ready) {
              channels = myPool.getChannels(poolSlot);
              audio_samples = myPool.getSamples(poolSlot);  // ✓ (sin dividir)
              buffer = myPool.getBuffer(poolSlot);
            }

            wave.setSource(buffer, audio_samples, channels);
          }
          break;

        case spray:
          wave.setSpray(val);
          break;
        case position:
          wave.setPosition(val);
          break;
        case grainSize:   
          wave.setGrainSize(val);
          break;
        case density:    
          wave.setDensity(val);
          break;
        case texture:
          wave.setTexture(val);
          break;
        case attack:
          wave.setAttack(decayTable[val]);

          break;
        case decay:
          wave.setRelease(decayTable[val]);
          break;
        case reload__: // el sample pool ha recargado un slot: se vuelve a leer en el próximo setSample
          ready = false;

          break;
        case update__: // tic del secuenciador, 1..72 (ciclo de 3 negras), para SYNC
          wave.tic(val);
          break;
      }
    }

private:


public:


    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void)
    {
      wave.noteOff();
      // env.noteOff();
      // env2.noteOff();
    };
    
    bool isPlaying(void) {return wave.isPlaying();}
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO | IS_PSRAM_SAMPLER | NO_SCOPE | NEEDS_UPDATE; } // NEEDS_UPDATE: tics para SYNC

};

FLASHMEM samplePlayerGranular::samplePlayerGranular( ): 
cord1(wave, 0, amp, 0), 
cord2(wave, 1, amp2, 0)

{

}

FLASHMEM samplePlayerGranular::~samplePlayerGranular() {
  DEVICE_DESTRUCTOR;
  
}

FLASHMEM modData2 samplePlayerGranular::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case attack:
      result.defVal = 10;
      break;
    case decay:
      result.defVal = 65;
      break;
    case spray:
      result.defVal = 60;
      break;
    case position:
      result.defVal = 10;
      break;
    case grainSize:
      result.defVal = 115;
      break;
    case density:
      result.defVal = 110;
      break;
    case texture:
      result.defVal = 80;  
      break;
  }
  return result;
}

// granular polifónico: el mismo motor que samplePlayerGranular, pero cada nota es un acorde
// (hasta 4 afinaciones) y los granos van alternando entre las notas del acorde.
// Hereda de samplePlayerGranular para compartir el sample pool y las pantallas del granular.
class PolyGrains final : public samplePlayerGranular
{
  public:
    // granos de hasta 800 ms (el granular normal, 200 ms): su sweet spot es SIZE y TEXTURE al máximo
    // DENSITY al cuadrado: con granos largos, la cúbica deja una zona muerta grande en el centro
    PolyGrains() { wave.setMaxGrainMs(800.0f); wave.setDensitySquare(true); }

  private:
    uint8_t notes[4] = {0, 0, 0, 0};
    uint8_t notesOnChord = 1;
    uint8_t root = 255;
    uint8_t chordType1 = 0;
    bool chordNeedsUpdate = true;

    // pitch[] tiene 121 entradas y el granular recorta la velocidad a x32: igual que
    // samplePlayerGranular, las notas agudas bajan de octava
    static uint8_t foldNote(uint8_t n)
    {
      while(n > 91) n -= 12;
      return n;
    }

  public:
    enum param_
    {
      chordType,
      setSample,
      grainSize,
      density,
      texture,
      envelope, // attack + release en un solo mando
      position,
      spray,
    };

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide) override
    {
      (void)slide;
      if(!ready) return;

      if(MIDInote != root || chordNeedsUpdate == true)
      {
        root = MIDInote;
        makeTheChord();
      }

      amp.gain(volumeTable[MIDIvel]);
      amp2.gain(volumeTable[MIDIvel]);

      const float r0 = pitch[foldNote(notes[0])];
      const float r1 = pitch[foldNote(notes[1])];
      const float r2 = pitch[foldNote(notes[2])];
      const float r3 = pitch[foldNote(notes[3])];
      switch(notesOnChord)
      {
        case 1:  wave.noteOn(r0);             break;
        case 2:  wave.noteOn(r0, r1);         break;
        case 3:  wave.noteOn(r0, r1, r2);     break;
        default: wave.noteOn(r0, r1, r2, r3); break;
      }
    }

    // izquierda: ataque y release cortos. En la primera mitad crece solo el release,
    // hasta ~4 s en el centro (decayTable[89]); en la segunda mitad crece también el
    // ataque y el release sigue hasta el final de la tabla (11,9 s)
    // índices de decayTable del ataque y del release para un valor de ENVELOPE (también los usa la pantalla)
    static uint8_t envAttackIndex(uint8_t val) { return (val < 64) ? 0 : (val - 64) << 1; }
    static uint8_t envReleaseIndex(uint8_t val) { return (val < 64) ? (val * 89) >> 6 : 89 + ((val - 64) * 38) / 63; }

    void setEnvelope(uint8_t val)
    {
      wave.setAttack(decayTable[envAttackIndex(val)]);
      wave.setRelease(decayTable[envReleaseIndex(val)]);
    }

    void setParam(uint8_t param, uint8_t val) override
    {
      switch(param)
      {
        case chordType:
          if(val != chordType1)
          {
            chordType1 = val;
            chordNeedsUpdate = true;
          }
          break;
        case setSample: // 16..31 = SYNC: lo resuelve samplePlayerGranular
          samplePlayerGranular::setParam(samplePlayerGranular::param_::setSample, val);
          break;
        case grainSize:
          wave.setGrainSize(val);
          break;
        case density:
          wave.setDensity(val);
          #ifdef GRANULAR_DETUNE
          // último 1/8 del mando (112..127): desafinación aleatoria de los granos, de 0 a +-30 cents (chorus)
          wave.setDetune(val > 111 ? (val - 111) * (30.0f / 16.0f) : 0.0f);
          #endif
          break;
        case texture:
          wave.setTexture(val);
          break;
        case envelope:
          setEnvelope(val);
          break;
        case position:
          wave.setPosition(val);
          break;
        case spray:
        {
          // un mando para spray y reverse:
          //   spray: sube de 0 a su máximo en 64 (mitad), cae a 0 en 96 (3/4) y sigue a 0 hasta 127
          //   reverse: empieza en 32 (1/4), 50 % en 96 (tantos al revés como hacia delante), 100 % en 127
          const uint8_t s = (val <= 64) ? (val * 127) / 64 : (val < 96 ? ((96 - val) * 127) / 32 : 0);
          wave.setSpray(s);
          float r = 0.0f;
          if(val > 96) r = 0.5f + (val - 96) * (0.5f / 31.0f);
          else if(val > 32) r = (val - 32) * (0.5f / 64.0f);
          wave.setReverse(r);
          break;
        }
        default: // update__ (tics de SYNC), reload__ y demás parámetros internos de SynthVoice
          samplePlayerGranular::setParam(param, val);
          break;
      }
    }

    void makeTheChord()
    {
      notesOnChord = makeChord(root, chordType1, 0, 0, notes);
      if(chordType1 != 0) chordNeedsUpdate = false; // chord track: se recalcula en cada nota
    }

    chord4 getChord() const override
    {
      chord4 result;
      result.notesOnChord_ = notesOnChord;
      for(int i = 0; i < 4; i++) result.notes_[i] = notes[i];
      return result;
    }

    // CONT: todo menos el selector de acorde y la envolvente (se fijan en la nota)
    uint8_t getConstModParams() const override { return 0b11011110; }

    modData2 defParamSet(uint8_t track, uint8_t param);

    uint16_t getInfo() const override
    {
      return IS_DEVICE | NEEDS_NOTES | IS_STEREO | IS_CHORDS | IS_PSRAM_SAMPLER | NO_SCOPE | NEEDS_UPDATE; // NEEDS_UPDATE: tics para SYNC
    }
};

FLASHMEM modData2 PolyGrains::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case chordType:
      result.defVal = 2; // auto3, como Chords2
      break;
    case envelope:
      result.defVal = 66;
      break;
    case spray:
      result.defVal = 30; // el mismo spray que antes con 60, sin reverse
      break;
    case position:
      result.defVal = 10;
      break;
    case grainSize:
      result.defVal = 115;
      break;
    case density:
      result.defVal = 110;
      break;
    case texture:
      result.defVal = 80;
      break;
  }
  return result;
}

class loopPlayer final : public SynthVoice
{

  public:
    SamplePoolManager myPool;
    AudioPlayArrayResmp wave;

  private:

    AudioAmplifier amp;
    AudioAmplifier amp2;
    AudioEffectExpEnvelope env;
    AudioEffectExpEnvelope env2;
    AudioFilterStateVariable filtL, filtR;
    AudioMixer4 mixL, mixR;
    AudioConnection cord1;
    AudioConnection cord2;
    AudioConnection cord3;
    AudioConnection cord4;
    AudioConnection cord5, cord6, cord7, cord8, cord9, cord10, cord11, cord12;

    uint8_t poolSlot = 0;
    uint8_t channels;
    uint8_t decay1;
    float pitchRate = 1.0f;

    int16_t* buffer;
    uint32_t audio_samples;

    // estos serían los marcadores de transients o slices de cada muestra 
    float sliceSize = 0;
    int8_t selSlice; // current selected slice
    uint8_t initSlice; // first slice to play
    uint8_t loopPlayMode; // como se reproduciran los slices
    uint8_t totalSlices;
    enum loopPlayMode
    {
      LOOP_STOP,
      LOOP_FORWARD,
      LOOP_BACKWARD,
      LOOP_RANDOM,
      LOOP_HOLD
    };

  public:
    
    bool ready = false;

    ~loopPlayer();

    AudioStream& getOutputStream(void) {AudioStream& result {amp}; return result;};
    AudioStream& getOutputStream2() override { return amp2; }


    loopPlayer( );
    
    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)slide;
      if(ready){
        switch(loopPlayMode)
        {
          case LOOP_STOP:
            selSlice = initSlice;
            break;
          case LOOP_FORWARD:
            selSlice++;
            if(selSlice >= totalSlices) selSlice = initSlice;
            break;
          case LOOP_BACKWARD:
            selSlice--;
            if(selSlice < 0) selSlice = initSlice;
            break;
          case LOOP_RANDOM:
            selSlice = random(totalSlices);
            break;
          case LOOP_HOLD:
            // selSlice = selSlice;
            break;
        }

        amp.gain(volumeTable[MIDIvel]);
        amp2.gain(volumeTable[MIDIvel]);


        // Conversión directa a milisegundos (ajustado por pitch)
        const float slice_ms = (sliceSize * 1000.0f) / (AUDIO_SAMPLE_RATE_EXACT * pitchRate);

        float hold_ms, decay_ms;
        if(decay1 <= 50)
        {
            // 0-50: decay crece de 0% a 100%, hold = 0
            hold_ms = 0.0f;
            decay_ms = slice_ms * decay1 / 50.0f;
        }
        else
        {
            // 50-100: hold crece de 0% a 90%, decay decrece de 100% a 10%
            const float t = (decay1 - 50) / 50.0f;  // 0.0 a 1.0
            hold_ms = slice_ms * t * 0.90f;
            decay_ms = slice_ms * (1.0f - t * 0.90f);
        }

        env.hold(hold_ms);
        env2.hold(hold_ms);
        env.decay(decay_ms);
        env2.decay(decay_ms);
        env.noteOn();
        env2.noteOn();
        uint32_t playStart = uint32_t(sliceSize * selSlice);
        uint32_t playEnd = uint32_t(sliceSize * (selSlice + 1));
        // nunca más allá del final del sample
        if(playEnd > audio_samples) playEnd = audio_samples;
        if(channels == 2)
        {
          playStart &= ~1;  // Forzar a par para no intercambiar canales
          playEnd &= ~1;  // Forzar a par para no intercambiar canales
        }
        if(playStart >= playEnd) return;

        wave.setPlayStart(play_start_arbitrary, playStart);
        wave.playRaw(buffer, playEnd, channels);

      }

    }

    enum param_
    {
      setSample,
      setMaxSlices,
      selectSlice,
      selectLoopPlayMode,
      
      attack, 
      decay, // decay ok
      setPitch,
      djFilter
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case setSample:
          val = constrain(val, 0, 15);
          if(poolSlot != val || ready == false)
          {
            bool ready2 = ready;
            poolSlot = val;
            ready = myPool.isSlotLoaded(poolSlot);
            if(ready) {
              channels = myPool.getChannels(poolSlot);

              audio_samples = myPool.getSamples(poolSlot);
              buffer = myPool.getBuffer(poolSlot);
              // los slices son del sample nuevo: con el tamaño del anterior, uno más corto se leería fuera de su buffer
              if(totalSlices > 0) sliceSize = audio_samples / totalSlices;
            }

          }
          break;
        
        case setMaxSlices:

          {
            totalSlices = val + 1;
            sliceSize = audio_samples / totalSlices; 
   
          }
          break;
        
        case selectSlice:
          initSlice = constrain(val, 0, totalSlices - 1);
          break;
        case selectLoopPlayMode:
          loopPlayMode = constrain(val, 0, LOOP_HOLD);
          break;
           
        case setPitch:
          if(val > 120) val = 120;
          pitchRate = pitch[val];
          wave.setPlaybackRate(pitchRate);
          break;
        case attack:
          env.attack(val / 2.0f);
          env2.attack(val / 2.0f);
          break;
        case decay:
          decay1 = constrain(val, 0, 100);
          break;
        case djFilter:
          if(val < 63)  // LP
          {
            mixL.gain(0, 1.0f);
            mixL.gain(1, 0.0f);
            mixL.gain(2, 0.0f);

            mixR.gain(0, 1.0f);
            mixR.gain(1, 0.0f);
            mixR.gain(2, 0.0f);

            filtL.frequency(filterTable[(val * 2) + 3]);
            filtR.frequency(filterTable[(val * 2) + 3]);
          }
          else if(val > 63) // HP
          {
            mixL.gain(0, 0.0f);
            mixL.gain(1, 0.0f);
            mixL.gain(2, 1.0f);

            mixR.gain(0, 0.0f);
            mixR.gain(1, 0.0f);
            mixR.gain(2, 1.0f);
            filtL.frequency(filterTable[(val - 64) * 2]);
            filtR.frequency(filterTable[(val - 64) * 2]);
          }
          else // val == 63 bypass
          {
            mixL.gain(0, 0.0f);
            mixL.gain(1, 1.0f);
            mixL.gain(2, 0.0f);
            mixR.gain(0, 0.0f);
            mixR.gain(1, 1.0f);
            mixR.gain(2, 0.0f);
          }
          break;
        case reload__: // el sample pool ha recargado un slot: se vuelve a leer en el próximo setSample
          ready = false;
   
          break;
      }
    }

private:


public:
    int getPosition()
    {
      // if(previewReady == false) generatePreview();
      int pos = 0;
      if(ready == true)
      {
        pos = wave.positionMillis() * 158 / ((audio_samples * 10 * channels) / 441); 
      }
      return pos;
    }


    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void)
    {
    };
    
    bool isPlaying(void) {return wave.isPlaying();};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES | IS_STEREO | IS_PSRAM_SAMPLER | NO_SCOPE; }
};

FLASHMEM loopPlayer::loopPlayer( ): 
cord1(wave, 0, env, 0), // cord2(env, 0, amp, 0)
cord2(wave, 1, env2, 0),
cord3(env, 0, filtL, 0),
cord4(env2, 0, filtR, 0),

cord5(filtL, 0, mixL, 0), // lp L
cord6(env, 0, mixL, 1),
cord7(filtL, 2, mixL, 2), // hp L

cord8(filtR, 0, mixR, 0), // lp R
cord9(env2, 0, mixR, 1),
cord10(filtR, 2, mixR, 2), // hp R

cord11(mixL, 0, amp, 0),
cord12(mixR, 0, amp2, 0)
{
  
  wave.enableInterpolation(true);
  wave.stopWhenSilent(&env); // deja de leer la slice cuando acaba el decay
  env.sustain(0.0);
  env.release(0.0);
  env.attack(0.0);
  env2.sustain(0.0);
  env2.release(0.0);
  env2.attack(0.0);

}

FLASHMEM loopPlayer::~loopPlayer() {
  DEVICE_DESTRUCTOR;

}

FLASHMEM modData2 loopPlayer::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case setMaxSlices:
      result.defVal = 31;
      break;
    case selectLoopPlayMode:
      result.defVal = 1;
      break;
    case setPitch:
      result.defVal = 60;
      result.source = TRACK_NOTE_1 + track;
      result.amount = 100;
      break;
    case djFilter:
      result.defVal = 63;
      break;

    case decay:
      result.defVal = 90;
      break;
  }
  return result;
}

class ModalVoiceSynth final : public SynthVoice
{
  private:
    AudioSynthModalVoice modalVoice;
    AudioAmplifier amp;
    AudioConnection cord1;
    
    // Variables para optimización (solo calculamos si cambia)
    uint8_t lastStructure = 255;
    int8_t octave = 0;
    uint8_t res = 0; // QUALITY actual: el objeto de audio arranca al mínimo (4 modos)

    float currentFreq = 440.0f;

  public:
    ~ModalVoiceSynth();
    
    AudioStream& getOutputStream(void) {
      AudioStream& result {amp}; 
      return result;
    };

    ModalVoiceSynth();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDIvel;
      (void)slide;
      // Accent basado en velocity (más velocity = más accent)

      // Frecuencia base desde MIDI note
      const uint8_t note = constrain(MIDInote + (octave * 12), 0, 127);
      currentFreq = tuneTable[note];
      modalVoice.frequency(currentFreq);

      // Trigger la nota
      modalVoice.noteOn();
    }

    // Parámetros disponibles:
    enum param_
    {
      pitchOffset,    // 3: Desafinación respecto a nota MIDI (-64 a +63 semitonos aprox)
      structure,      // 0: Carácter armónico (0=inarmónico/metálico, 127=armónico)
      brightness,     // 1: Brillo del sonido
      damping,        // 2: Tiempo de decay
      
      mode,           // 6: Tipo de excitación (0-63=percusivo, 64-127=sustain)
      velSens,
      resolution,
      accent
    };

    uint8_t getConstModParams() const override  {return 0b00011110;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case pitchOffset:
          octave = constrain(val - 5, -5, 5);
          break;
        case structure:
          if (val != lastStructure) {
            // 0-127 -> 0.0-1.0
            modalVoice.structure(val * (1.0f / 127.0f));
            lastStructure = val;
          }
          break;
        case brightness:
            // 0-127 -> 0.0-1.0
            modalVoice.brightness(val * (1.0f / 127.0f));
          break;
        case damping:
            // 0-127 -> 0.0-1.0
            modalVoice.damping(val * (1.0f / 127.0f));
          break;
        case mode: // SCRAP 0-127: cantidad de raspado mientras suena la nota
          modalVoice.scrape(val * (1.0f / 127.0f));
          break;
        case velSens:
          amp.gain(volumeTable[val]);
          break;
        case resolution:
          if(val != res)
          {
            res = val;
            modalVoice.setResolution(4 * constrain(res + 1, 1, 6));
          }
          break;
        case accent:
          modalVoice.accent(val * (1.0f / 127.0f));
          break;
          
      }
    }


    void noteOff(void) {
      // cierra la puerta: para el raspado (SCRAP), el resonador se apaga solo
      modalVoice.noteOff();
    };
    
    bool isPlaying(void) {
      // Este tipo de instrumento siempre responde
      return true;
    };
    
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
    
    modData2 defParamSet(uint8_t track, uint8_t param);
};

FLASHMEM ModalVoiceSynth::ModalVoiceSynth() : cord1(modalVoice, 0, amp, 0)
{
  amp.gain(0.0f);
}

FLASHMEM ModalVoiceSynth::~ModalVoiceSynth(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 ModalVoiceSynth::defParamSet(uint8_t track, uint8_t param) {
  // Valores por defecto para cada parámetro
  modData2 result;
  
  switch(param) {
    case structure:
      result.defVal = 76;  // ~0.6 (armónico)
      break;
    case brightness:
      result.defVal = 102; // ~0.8 (brillante)
      break;
    case damping:
      result.defVal = 76;  // ~0.6 (medio)
      break;
    case pitchOffset:
      result.defVal = 5;  // Sin offset
      break;
    case mode:
      result.defVal = 0;  // Percusivo
      break;
    case velSens:
      result.source = TRACK_VELOCITY_1 + track;
      result.amount = 50;
      result.defVal = 50;  // Neutral
      break;
    case resolution:
      result.defVal = 3;
      break;
    case accent:
      result.source = TRACK_VELOCITY_1 + track;
      result.amount = 100;
      break;
  }
  
  return result;
}

/* VosimSynth - Síntesis de formantes tipo Plaits
 * Adaptado para tu arquitectura SynthVoice
 * Parámetros fieles a la implementación original de Emilie Gillet
 */

class VosimSynth final : public SynthVoice
{
  private:
    AudioSynthVosim vosim;
    AudioEffectEnvelope envelope;
    AudioConnection cord1;
    
    // Variables para optimización
    uint8_t lastFormantFreq = 255;
    uint8_t lastFormantRatio = 255;
    uint8_t lastFormantShape = 255;
    int8_t lastOctave = 0;
    
    float baseFreq = 440.0f;
    float currentFormant1 = 1390.0f;
    float currentFormant2 = 817.0f;
    
    // Calcula formantes según parámetros de Plaits
    void updateFormants(uint8_t baseFreq, uint8_t ratio);
    
  public:
    ~VosimSynth();
    
    AudioStream& getOutputStream(void) {
      AudioStream& result {envelope};  // Output directo desde envelope
      return result;
    };

    VosimSynth();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDIvel;
      (void)slide;

      // Frecuencia base desde MIDI note
      baseFreq = tuneTable[constrain(MIDInote + (lastOctave * 12), 0, 127)];
      vosim.frequency(baseFreq);

      // Trigger envelope
      envelope.noteOn();
    }

    enum param_
    {
      octave,          // 0: Offset de octava (0-10, donde 5=neutro)
      formantFreq,     // 1: Frecuencia base de formantes (escala ambos)
      formantRatio,    // 2: Ratio F2/F1 (spacing armónico)
      formantShape,    // 3: Shape de la ventana (waveshaping)
      attackTime,      // 5: Tiempo de attack
      releaseTime,     // 6: Tiempo de release
      amp,
    };
    uint8_t getConstModParams() const override  {return 0b00000010;}

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case octave:
          lastOctave = constrain(val - 5, -5, 5);
          break;

        case formantFreq:
          if (val != lastFormantFreq) {
            updateFormants(val, lastFormantRatio);
            lastFormantFreq = val;
          }
          break;
          
        case formantRatio:
          if (val != lastFormantRatio) {
            updateFormants(lastFormantFreq, val);
            lastFormantRatio = val;
          }
          break;
          
        case formantShape:
          if (val != lastFormantShape) {
            lastFormantShape = val;
            float shapeVal = (val - 63) / 63.0f; // 0.63f;
            vosim.shape(shapeVal);
          }
          break;
          
        case attackTime:
          envelope.attack(decayTable[val]);
          break;
          
        case releaseTime:
          envelope.release(decayTable[val]);
          break;

        case amp:
          vosim.amplitude(volumeTable[val]);
          break;
          
          
      }
    }

    void noteOff(void) {
      envelope.noteOff();
    };
    
    bool isPlaying(void) {
      return envelope.isActive();
    };
    
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
    
    modData2 defParamSet(uint8_t track, uint8_t param);
};

FLASHMEM VosimSynth::VosimSynth() : cord1(vosim, 0, envelope, 0)
{
  vosim.Init();
  
  // Envelope: attack y release desde tabla, sustain fijo a 1.0
  envelope.decay(0);
  envelope.sustain(1.0);
  
  // Formantes iniciales (tipo vocal neutral)
  vosim.formant1(1000.0);
  vosim.formant2(1500.0);
}

FLASHMEM VosimSynth::~VosimSynth(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 VosimSynth::defParamSet(uint8_t track, uint8_t param) {
  modData2 result;
  
  switch(param) {
    case octave:
      result.defVal = 5;     // Octava 0 (sin offset)
      break;
    case formantFreq:
      result.defVal = 64;    // Frecuencia media (1000-1500 Hz)
      break;
    case formantRatio:
      result.defVal = 64;    // Ratio neutral (~1.5x)
      break;
    case formantShape:
      result.defVal = 64;    // Shape neutral (0.0)
      break;
    case attackTime:
      result.defVal = 10;    // Attack rápido
      break;
    case releaseTime:
      result.defVal = 20;    // Release medio
      break;
    case amp:
      result.amount = 100;
      result.source = TRACK_VELOCITY_1 + track;
      break;
  }
  
  return result;
}

// Implementación de updateFormants
void VosimSynth::updateFormants(uint8_t freqVal, uint8_t ratioVal)
{
  // formantFreq: 0-127 -> 100-2000 Hz (frecuencia base)
  float baseFreq1 = 100.0f + (freqVal / 127.0f) * 1900.0f;
  
  // formantRatio: 0-127 -> 0.5 a 4.0 (ratio F2/F1)
  // val=64 es ratio ~1.5 (neutral)
  float ratio = 0.5f + (ratioVal / 127.0f) * 3.5f;
  
  // Calcula F1 y F2
  currentFormant1 = baseFreq1;
  currentFormant2 = baseFreq1 * ratio;
  
  // Limita a rango válido del VOSIM
  currentFormant1 = constrain(currentFormant1, 100.0f, 3000.0f);
  currentFormant2 = constrain(currentFormant2, 100.0f, 3000.0f);
  
  // Actualiza oscilador
  vosim.formant1(currentFormant1);
  vosim.formant2(currentFormant2);
}

class BassDrumVoice final : public SynthVoice
{
  private:
    AudioSynthBassDrum osc1;
    AudioAmplifier amp;
    AudioConnection cord1;
    
    uint8_t last_freq_val;
    
  public:
    ~BassDrumVoice();
    
    AudioStream& getOutputStream(void) {
      AudioStream& result {amp}; 
      return result;
    };

    BassDrumVoice();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)slide;
      amp.gain(volumeTable[MIDIvel]);
      osc1.noteOn();
    }

    enum param_
    {
      freq,           // frecuencia base del bombo (valores MIDI)
      tone,           // tono/brillo
      dirtiness,      // cantidad de distorsión
      accent,
      decay,          // tiempo de decay
      pitchMod,       // cantidad de FM envelope
      pitchDecay,     // decay del FM envelope
      click           // nivel del transitorio (click + ruido de ataque)
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case freq:
          if (val != last_freq_val) {
            // Usamos la tabla de afinación MIDI estándar
            osc1.frequency(tuneTable[val]);
            last_freq_val = val;
          }
          break;
          
        case tone:
          osc1.tone(val * (1.0f / 127.0f));
          break;

        case dirtiness:
          osc1.dirtiness(val * (1.0f / 127.0f));
          break;

        case accent:
          osc1.accent(val * (1.0f / 127.0f));
          break;

        case decay:
          osc1.decay(val * (1.0f / 127.0f));
          break;

        case pitchMod:
          osc1.pitchMod(val * (1.0f / 127.0f));
          break;

        case pitchDecay:
          osc1.pitchDecay(val * (1.0f / 127.0f));
          break;

        case click:
          osc1.click(val * (1.0f / 127.0f));
          break;
          
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    
    bool isPlaying(void) {
      return true;
    };
    
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM BassDrumVoice::BassDrumVoice() :
  cord1(osc1, 0, amp, 0),
  last_freq_val(255) // valor inicial imposible para forzar primer cálculo
{
  osc1.begin();
}

FLASHMEM BassDrumVoice::~BassDrumVoice(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 BassDrumVoice::defParamSet(uint8_t track, uint8_t param)
{
  modData2 result;
  switch(param)
  {
    case freq:
      result.defVal = 36; // C1 - típico para bass drum
      break;
      
    case tone:
      result.defVal = 76; // ~60% (0.6 * 127)
      break;
      
    case decay:
      result.defVal = 89; // ~70% (0.7 * 127)
      break;
      
    case dirtiness:
      result.defVal = 38; // ~30% (0.3 * 127)
      break;
      
    case pitchMod:
      result.defVal = 76; // ~60% (0.6 * 127)
      break;
      
    case pitchDecay:
      result.defVal = 38; // ~30% (0.3 * 127)
      break;

    case click:
      result.defVal = 25; // ~20% (0.2 * 127), equivale al click original
      break;
  }
  return result;
}

// -------------------------------------------------------
// AnalogSnareDrum - SynthVoice
// Inspired by the snare drums of Mutable Instruments Plaits (own code)
// -------------------------------------------------------
// Body: two resonant sine oscillators (f0 + f0*1.47)
// Noise: filtered white noise (snare wires)
// -------------------------------------------------------

class AnalogSnareDrum final : public SynthVoice
{

private:
    AudioAmplifier amp;
    AudioSynthAnalogSnare snare;
    AudioConnection cord1;
    float accent1;
    uint8_t freq1 = 128, tone1 = 128, snappy1 = 128;
    uint8_t decay1 = 128, noiseDecay1 = 128, pitchEnv1 = 128, noiseColor1 = 128;

public:
    ~AnalogSnareDrum();
    AudioStream& getOutputStream(void) { AudioStream& result{amp}; return result; };

    AnalogSnareDrum();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)slide;
      amp.gain(volumeTable[MIDIvel]); // por alguna razón esto no se aplica a tiempo...

      // accent proporcional a velocity: más vel = más pitch sweep
      // float accent = 0.5f + (MIDIvel / 254.0f);
      snare.noteOn(accent1);
    }

    enum param_
    {
        freq,        // afinación base del cuerpo
        decay,       // decay del cuerpo (tonal)
        tone,        // balance entre los dos modos resonantes
        pitchEnv,    // profundidad del pitch envelope

        accent,
        noiseDecay,  // decay del ruido
        snappy,      // cantidad de ruido (snare wires)
        noiseColor,  // frecuencia del filtro de ruido
    };

    void setParam(uint8_t param, uint8_t val)
    {
        switch (param)
        {
        case freq:
            if(val != freq1)
            {
              freq1 = val;
              snare.frequency(tuneTable[val]);
            }
            break;

        case tone:
            if(val != tone1)
            {
              tone1 = val;
              snare.setTone(val * (1.0f / 127.0f));
            }
            break;

        case snappy:
            if(val != snappy1)
            {
              snappy1 = val;
              snare.setSnappy(val * (1.0f / 127.0f));
            }
            break;

        case decay: {
            // 20ms a 2000ms
            if(val != decay1)
            {
              decay1 = val;
              float ms = 20.0f + val * (1980.0f / 127.0f);
              float samples = ms * (AUDIO_SAMPLE_RATE_EXACT / 1000.0f);
              snare.setBodyDecay(powf(0.001f, 1.0f / samples));
            }
            break;
        }

        case noiseDecay: {
            // 10ms a 800ms
            if(val != noiseDecay1)
            {
              noiseDecay1 = val;
              float ms = 10.0f + val * (790.0f / 127.0f);
              float samples = ms * (AUDIO_SAMPLE_RATE_EXACT / 1000.0f);
              snare.setNoiseDecay(powf(0.001f, 1.0f / samples));
            }
            break;
        }

        case pitchEnv: {
            if(val != pitchEnv1)
            {
              pitchEnv1 = val;
              snare.setPitchEnvAmount(val * (1.0f / 127.0f));
              // pitch env decay: más amount = decay ligeramente más largo
              float ms = 3.0f + val * (25.0f / 127.0f); // 3ms a 28ms
              float samples = ms * (AUDIO_SAMPLE_RATE_EXACT / 1000.0f);
              snare.setPitchEnvDecay(powf(0.001f, 1.0f / samples));
            }
            break;
        }

        case noiseColor: {
            // 800Hz a 16kHz
            if(val != noiseColor1)
            {
              noiseColor1 = val;
              float fc = 800.0f + val * (15200.0f / 127.0f);
              snare.setNoiseFilterFreq(fc);
            }
            break;
        }

        case accent:
            accent1 = val / 63.0f;
            break;
        }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOff(void){};
    bool isPlaying(void) { return true; };
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

// device solo midi: 4 CC (número + valor), en cada update__ manda los valores que han cambiado
class MidiCC final : public SynthVoice
{
  private:
    uint8_t channel;
    uint8_t ccNumber[4] = {0}; // 0 = off, 1-128 = cc 0-127
    uint8_t ccValue[4] = {0};
    uint8_t lastSent[4] = {255, 255, 255, 255}; // 255 = mandarlo en el próximo update__

    // de parámetro a cc (0-3): primera página los 4 valores, segunda los 4 números
    static uint8_t ccIndex(uint8_t param) { return param & 3; }

  public:
    MidiCC(uint8_t track) : channel(track) {};
    ~MidiCC(){DEVICE_DESTRUCTOR;};
    AudioStream& getOutputStream(void) {return audioNull;};

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote;
      (void)MIDIvel;
      (void)slide;
    }

    enum param_
    {
      cc1Value,
      cc2Value,
      cc3Value,
      cc4Value,
      cc1Number,
      cc2Number,
      cc3Number,
      cc4Number,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case cc1Number:
        case cc2Number:
        case cc3Number:
        case cc4Number:
          ccNumber[ccIndex(param)] = constrain(val, 0, 128);
          lastSent[ccIndex(param)] = 255; // cc nuevo: manda el valor actual
          break;
        case cc1Value:
        case cc2Value:
        case cc3Value:
        case cc4Value:
          ccValue[ccIndex(param)] = constrain(val, 0, 127);
          break;
        case update__:
          for(int i = 0; i < 4; i++)
          {
            if(ccNumber[i] != 0 && ccValue[i] != lastSent[i])
            {
              midiOutCC(channel, ccNumber[i] - 1, ccValue[i]);
              lastSent[i] = ccValue[i];
            }
          }
          break;
        case track__:
          channel = val;
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param)
    {
      (void)track;
      (void)param;
      modData2 result; // todo a 0: cc off
      return result;
    }

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_MIDI_ONLY | NEEDS_UPDATE | DIRECT_PLOCKS | NO_SCOPE; }
    uint8_t getConstModParams() const override { return 0b11111111; } // CONT en todos (sin notas)
};

// generador de acordes solo midi: con cada nota calcula el acorde y el secuenciador
// lo manda por midi (IS_CHORDS, getChord), como Acordes y Pad. Además 2 CC, como MidiCC
class ChordMidi final : public SynthVoice
{
  private:
    uint8_t channel;
    uint8_t ccNumber[2] = {0}; // 0 = off, 1-128 = cc 0-127
    uint8_t ccValue[2] = {0};
    uint8_t lastSent[2] = {255, 255}; // 255 = mandar el próximo valor aunque no cambie
    chord4 chord = {};
    uint8_t root = 255;       // nota (con octava) del último acorde calculado
    uint8_t chordType1 = 0;
    uint8_t inv1 = 0;
    uint8_t voicing1 = 0;
    int8_t oct = 0;
    bool chordNeedsUpdate = true;

  public:
    ChordMidi(uint8_t track) : channel(track) {};
    ~ChordMidi(){DEVICE_DESTRUCTOR;};
    AudioStream& getOutputStream(void) {return audioNull;};

    enum param_
    {
      chordType,
      inversion,
      octave,
      voicing,
      cc1Number,
      cc2Number,
      cc1Value,
      cc2Value,
    };

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDIvel;
      (void)slide;
      const uint8_t note = constrain(MIDInote + (oct * 12), 0, 127);
      if(note != root || chordNeedsUpdate == true)
      {
        root = note;
        makeTheChord();
      }
    }

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case chordType:
          if(val != chordType1)
          {
            chordType1 = val;
            chordNeedsUpdate = true;
          }
          break;
        case inversion:
          if(val != inv1)
          {
            inv1 = val;
            chordNeedsUpdate = true;
          }
          break;
        case octave:
          oct = constrain(val, 0, 10) - 5;
          break;
        case voicing:
          if(val != voicing1)
          {
            voicing1 = val;
            chordNeedsUpdate = true;
          }
          break;
        case cc1Number:
        case cc2Number:
        {
          // solo guarda el número: el valor se manda cuando llegue su cc val
          // (en playSynth llega justo después, en orden de parámetro)
          const uint8_t i = param - cc1Number;
          const uint8_t number = constrain(val, 0, 128);
          if(number != ccNumber[i])
          {
            ccNumber[i] = number;
            lastSent[i] = 255; // cc nuevo: forzar el envío del próximo valor aunque no cambie
          }
          break;
        }
        case cc1Value:
        case cc2Value:
        {
          // manda el cc en el momento (nota, plock CONT, continuousMod o UI) si ha cambiado
          const uint8_t i = param - cc1Value;
          ccValue[i] = constrain(val, 0, 127);
          if(ccNumber[i] != 0 && ccValue[i] != lastSent[i])
          {
            midiOutCC(channel, ccNumber[i] - 1, ccValue[i]);
            lastSent[i] = ccValue[i];
          }
          break;
        }
        case track__:
          channel = val;
          break;
      }
    }

    void makeTheChord()
    {
      chord.notesOnChord_ = makeChord(root, chordType1, inv1, voicing1, chord.notes_);
      if(chordType1 != 0) chordNeedsUpdate = false; // chord track: se recalcula en cada nota
    }

    chord4 getChord() const override { return chord; }

    modData2 defParamSet(uint8_t track, uint8_t param)
    {
      (void)track;
      modData2 result;
      switch(param)
      {
        case chordType:
          result.defVal = 2; // auto3, como Chords2
          break;
        case octave:
          result.defVal = 5; // 0
          break;
      }
      return result;
    }

    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_MIDI_ONLY | NEEDS_NOTES | IS_CHORDS | NO_SCOPE; }
    uint8_t getConstModParams() const override { return 0b11000000; } // CONT solo en los valores de los CC
};

FLASHMEM AnalogSnareDrum::AnalogSnareDrum() :
    cord1(snare, 0, amp, 0)
{
    snare.setNoiseFilterFreq(5000.0f);
}

FLASHMEM AnalogSnareDrum::~AnalogSnareDrum(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 AnalogSnareDrum::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
    modData2 result;
    switch (param)
    {
    case freq:
        result.defVal = 52; // E
        break;
    case tone:
        result.defVal = 100; // bastante segundo armónico
        break;
    case snappy:
        result.defVal = 50;
        break;
    case decay:
        result.defVal = 20; // decay medio-corto
        break;
    case noiseDecay:
        result.defVal = 30;
        break;
    case pitchEnv:
        result.defVal = 100; // pitch sweep moderado
        break;
    case noiseColor:
        result.defVal = 40; // brillante pero no extremo
        break;
    case accent:
        result.defVal = 60;
        break;
    }
    return result;
}


class Bitcrusher final : public SynthVoice
{
  private:
    AudioEffectBitcrusher fx, fx2;
    AudioFilterBiquad_DF2T filt, filt2;
    AudioConnection cord1, cord2;
  public:
    ~Bitcrusher();
    
    AudioStream& getOutputStream(void) {
      return filt;
    };

    AudioStream& getOutputStream2(void) {
      return filt2;
    };

    AudioStream& getInputStream(void) {
      return fx;
    };

    AudioStream& getInputStream2(void) {
      return fx2;
    };

    Bitcrusher();

    enum param_
    {
      bitRed,           
      freqRed,    
      filtFreqHp,
      filtFreq,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case bitRed:
          val++;
          fx.bits(val);
          fx2.bits(val);
          break;

        case freqRed:
          fx.sampleRate(sample_rate_table[val]);
          fx2.sampleRate(sample_rate_table[val]);
          break;

        case filtFreq:
          if(val != 127)
          {
            filt.setCoefficients(0, LP_COEFS_F32[val]);
            filt2.setCoefficients(0, LP_COEFS_F32[val]);
          }
          else
          {
            filt.setPassThru(0);
            filt2.setPassThru(0);
          }
          break;

        case filtFreqHp:
          if(val != 0)
          {
            filt.setCoefficients(1, HP_COEFS_F32[val]);
            filt2.setCoefficients(1, HP_COEFS_F32[val]);
          }
          else
          {
            filt.setPassThru(1);
            filt2.setPassThru(1);
          }
          break;

      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){(void)MIDInote;(void)MIDIvel;(void)slide;};
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE; }
};

FLASHMEM Bitcrusher::Bitcrusher() : cord1(fx, 0, filt, 0), cord2(fx2, 0, filt2, 0) 
{

}

FLASHMEM Bitcrusher::~Bitcrusher(){
  DEVICE_DESTRUCTOR;
}

FLASHMEM modData2 Bitcrusher::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case bitRed:
      result.defVal = 15;
      break;
      
    case freqRed:
      result.defVal = 50;
      break;
      
    case filtFreq:
      result.defVal = 121;
      break;

    case filtFreqHp:
      result.defVal = 5;
      break;
  }
  return result;
}

class EffectCut final : public SynthVoice
{
  private:
    AudioFilterBiquad_DF2T fxL, fxL2, fxR, fxR2;
    AudioConnection cord1, cord2;
  public:
    uint8_t polesLp, polesHp, freqLp, freqHp;
    bool needsUpdate = false;

    ~EffectCut();
    
    AudioStream& getOutputStream(void) {
      return fxL2;
    };

    AudioStream& getOutputStream2(void) {
      return fxR2;
    };

    AudioStream& getInputStream(void) {
      return fxL;
    };

    AudioStream& getInputStream2(void) {
      return fxR;
    };

    EffectCut();

    enum param_
    {
      filtFreqHp,
      filtFreqLp,
      HpPoles,           
      LpPoles,    
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case filtFreqHp:
          if(val != freqHp)
          {
            freqHp = val;
            needsUpdate = true;
          }
          break;

        case filtFreqLp:
          if(val != freqLp)
          {
            freqLp = val;
            needsUpdate = true;
          }
          break;

        case HpPoles:
          if(val != polesHp)
          {
            polesHp = val;
            needsUpdate = true;
          }
          break;

        case LpPoles:
          if(val != polesLp)
          {
            polesLp = val;
            needsUpdate = true;
          }
          break;
      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){
      (void)MIDInote;
      (void)MIDIvel;
      (void)slide;
      if(needsUpdate == true)
      {
        needsUpdate = false;
        for(int i = 0; i < 4; i++)
        {
          if(freqHp != 0 && polesHp > i)
          {
            fxL.setCoefficients(i, HP_COEFS_F32[freqHp]);
            fxR.setCoefficients(i, HP_COEFS_F32[freqHp]);
          }
          else
          {
            fxL.setPassThru(i);
            fxR.setPassThru(i);
          }

          if(freqLp != 127 && polesLp > i)
          {
            fxL2.setCoefficients(i, LP_COEFS_F32[freqLp]);
            fxR2.setCoefficients(i, LP_COEFS_F32[freqLp]);
          }
          else
          {
            fxL2.setPassThru(i);
            fxR2.setPassThru(i);
          }
        }
      }
    };
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE; }
};

FLASHMEM EffectCut::EffectCut() : cord1(fxL, 0, fxL2, 0), cord2(fxR, 0, fxR2, 0)
{
  
}

FLASHMEM EffectCut::~EffectCut(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 EffectCut::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case HpPoles:
      result.defVal = 4;
      break;

    case LpPoles:
      result.defVal = 4;
      break;

    case filtFreqHp:
      result.defVal = 24;
      break;

    case filtFreqLp:
      result.defVal = 127;
      break;
  }
  return result;
}

class SideChain final : public SynthVoice
{
  private:
    AudioEffectMultiply fx, fx2;
    AudioEffectExpEnvelope env;
    AudioMixer4 mix;
    AudioSynthWaveformDc dc;
    AudioConnection cord1, cord2, cord3, cord4, cord5;
  public:
    ~SideChain();
    
    AudioStream& getOutputStream(void) {
      return fx;
    };

    AudioStream& getOutputStream2(void) {
      return fx2;
    };

    AudioStream& getInputStream(void) {
      return fx;
    };

    AudioStream& getInputStream2(void) {
      return fx2;
    };

    SideChain();

    enum param_
    {
      setDelay,           
      setAttack,          
      setAmount,
      setTrack_,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case setDelay:
          env.hold(decayTable[val]);
          break;

        case setAttack:
          env.decay(decayTable[val]);
          break;
        
        case setAmount:
          mix.gain(0, -val * (1.0f / 127.0f));
          break;

        case update__:
          if(val > 0)
          env.noteOn();
          break;

      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){
      (void)MIDInote;(void)MIDIvel;(void)slide;
    };
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM SideChain::SideChain() : 
  cord1(dc, 0, env, 0), 
  cord2(env, 0, mix, 0), 
  cord3(dc, 0, mix, 1), 
  cord4(mix, 0, fx, 1), 
  cord5(mix, 0, fx2, 1) 
{
  env.sustain(0.0f);
  env.attack(0.0f);
  dc.amplitude(1.0f);
  mix.gain(0, -1.0f);
}

FLASHMEM SideChain::~SideChain(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 SideChain::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case setDelay:
      result.defVal = 15;
      break;
      
    case setAttack:
      result.defVal = 20;
      break;
    
    case setAmount:
      result.defVal = 127;
      break;

  }
  return result;
}

class Gater final : public SynthVoice
{
  private:
    AudioEffectMultiply fx, fx2;
    AudioSynthWaveformDc dc;
    AudioConnection cord1, cord2;
    float slew1;
    float amount1;
    uint8_t mode = 0;
    uint8_t trk;
  public:
    ~Gater();
    
    AudioStream& getOutputStream(void) {
      return fx;
    };

    AudioStream& getOutputStream2(void) {
      return fx2;
    };

    AudioStream& getInputStream(void) {
      return fx;
    };

    AudioStream& getInputStream2(void) {
      return fx2;
    };

    Gater();

    enum param_
    {
      polarity,           
      slew,          
      setAmount,
      setTrack,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case polarity:
          mode = val;
          break;
        
        case slew:
          slew1 = 1.4f * val;
          break;

        case setAmount:
          amount1 = volumeTable[127 - val];          
          break;

        case setTrack:
          trk = val;
          break;

        case update__:
          if((val > 0 && mode == 0) || (val == 0 && mode == 2)) // open
          dc.amplitude(1.0f, slew1);
          else if(val > 0 && mode == 1)
          dc.amplitude((volumeTable[val] * (1.0f - amount1))  + amount1, slew1);
          else
          dc.amplitude(amount1, slew1);
          break;

      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){
      (void)MIDInote;(void)MIDIvel;(void)slide;
    };
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM Gater::Gater() : 
  cord1(dc, 0, fx, 1), 
  cord2(dc, 0, fx2, 1)
{

}

FLASHMEM Gater::~Gater(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 Gater::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {  
    case setAmount:
      result.defVal = 127;
      break;

  }
  return result;
}

class DelPanner final : public SynthVoice
{
  private:
    AudioEffectDelay fx, fx2;
    const float MAX_DELAY_MS = 12.6f; // 5.0 milisegundos Máximo delay para panner
  public:
    ~DelPanner();
    
    AudioStream& getOutputStream(void) {
      return fx;
    };

    AudioStream& getOutputStream2(void) {
      return fx2;
    };

    AudioStream& getInputStream(void) {
      return fx;
    };

    AudioStream& getInputStream2(void) {
      return fx2;
    };

    DelPanner();

    enum param_
    {
      setPan,           
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case setPan:
          if(val < 63)
          {
            fx.delay(0, 0.0f);
            fx2.delay(0, (63 - val) / MAX_DELAY_MS);
          }
          else if(val > 63)
          {
            fx.delay(0, (val - 63) / MAX_DELAY_MS);
            fx2.delay(0, 0.0f);
          }
          else // val == 63, centro
          {
            fx.delay(0, 0.0f);
            fx2.delay(0, 0.0f);
          }
          break;
      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){
      (void)MIDInote;(void)MIDIvel;(void)slide;
    };
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_STEREO; }
};

FLASHMEM DelPanner::DelPanner() 
{
}

FLASHMEM DelPanner::~DelPanner(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 DelPanner::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case setPan:
      result.defVal = 63;
      break;

  }
  return result;
}

class CombFilter final : public SynthVoice
{
  private:
    // delay maximo 26,85 ms (1185 samples) + crossfade de 64
    #define COMB_BUFFER_SIZE (20 * AUDIO_BLOCK_SAMPLES)
    int16_t delayBuffL[COMB_BUFFER_SIZE]; 
    int16_t delayBuffR[COMB_BUFFER_SIZE]; 
    AudioEffectPitchShift fx, fx2;
    AudioAmplifier amp, amp2;
    AudioMixer4 mixIn, mixIn2, mixOut, mixOut2;
    AudioConnection cord1, cord2, cord3, cord4, cord5, cord6, cord7, cord8, cord9, cord10;

  public:
    ~CombFilter();
    
    AudioStream& getOutputStream(void) {  return mixOut;};
    AudioStream& getOutputStream2(void) {  return mixOut2;};
    AudioStream& getInputStream(void) {  return amp;};
    AudioStream& getInputStream2(void) {  return amp2;};
    
    CombFilter();

    enum param_
    {
      delayTime,
      feedback,
      param3, // libre         
      dryWet,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case delayTime:
          fx.setDelayTime(1.45f + 0.2f * val);
          fx2.setDelayTime(1.45f + 0.2f * val);
          break;
        case feedback:
          mixIn.gain(1, val * (1.0f / 127.0f));
          mixIn2.gain(1, val * (1.0f / 127.0f));
          break;
        case dryWet:
          mixOut.gain(0, 0.5f + (127 - val) / 254.0f);   // dry: 1.0 → 0.5
          mixOut2.gain(0, 0.5f + (127 - val) / 254.0f);
          mixOut.gain(1, val / 254.0f);                   // wet: 0.0 → 0.5
          mixOut2.gain(1, val / 254.0f);
          break;
      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){
      (void)MIDInote;(void)MIDIvel;(void)slide;
    };
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE; }
};

FLASHMEM CombFilter::CombFilter() : 
  cord1(amp, 0, mixOut, 0), // dry
  cord2(mixIn, 0, fx, 0),     // delay
  cord3(fx, 0, mixOut, 1),    // wet
  cord4(fx, 0, mixIn, 1),     // feedback
  cord5(amp, 0, mixOut2, 0), 
  cord6(mixIn2, 0, fx2, 0),
  cord7(fx2, 0, mixOut2, 1),
  cord8(fx2, 0, mixIn2, 1),     // feedback 2

  cord9(amp, 0, mixIn, 0),
  cord10(amp2, 0, mixIn2, 0)
{
  if (delayBuffL && delayBuffR) {

    fx.begin(delayBuffL, COMB_BUFFER_SIZE);
    fx2.begin(delayBuffR, COMB_BUFFER_SIZE);
    fx.setCrossfadeLength(64);
    fx2.setCrossfadeLength(64);
  }
}

FLASHMEM CombFilter::~CombFilter(){
  DEVICE_DESTRUCTOR;
  fx.end();
  fx2.end();

}

FLASHMEM modData2 CombFilter::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case delayTime:
      result.defVal = 30;
      break;
    case feedback:
      result.defVal = 30;
      break;
    case dryWet:
      result.defVal = 63;
      break;
  }
  return result;
}

class StereoMaker final : public SynthVoice
{ // crossover + ping ponog delay 
  
  private:
  // delay maximo 39,55 ms (1745 samples) + crossfade de 64
  #define STEREOMAKER_BUFFER_SIZE (30 * AUDIO_BLOCK_SAMPLES)
    int16_t delayBuffL[STEREOMAKER_BUFFER_SIZE];
    int16_t delayBuffR[STEREOMAKER_BUFFER_SIZE];
    
    AudioFilterStateVariable crossOver, crossOver2;
    AudioEffectPitchShift fx, fx2;
    AudioMixer4 mixIn, mixOut, mixOut2;
    AudioConnection cord1, cord2, cord3, cord4, cord5,
      cord6, cord7, cord8, cord9, cord10, cord11;

  public:
    ~StereoMaker();
    
    AudioStream& getOutputStream(void) {return mixOut;};
    AudioStream& getOutputStream2(void) {return mixOut2;};
    AudioStream& getInputStream(void) {return crossOver;};
    AudioStream& getInputStream2(void) {return crossOver2;};

    StereoMaker();

    enum param_
    {
      delayTime,
      freq,
      feedback,
      dryWet,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case delayTime:
          fx.setDelayTime(1.45f + (0.3f * val));
          fx2.setDelayTime(1.45f + (0.3f * val));
          break;
        case freq: // corte del crossOver
          crossOver.frequency(filterTable[val]);
          crossOver2.frequency(filterTable[val]);
          break;
        case feedback:
          mixIn.gain(2, val * (1.0f / 127.0f));
          break;
        case dryWet:
          mixOut.gain(2, val * (1.0f / 127.0f));
          mixOut2.gain(2, val * (1.0f / 127.0f));
          break;
      }
    }

    // esta funcion es para los valores de parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){
      (void)MIDInote;(void)MIDIvel;(void)slide;
    };
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_STEREO; }
};

FLASHMEM StereoMaker::StereoMaker() :
  cord1(crossOver, 0, mixOut, 0), // low
  cord2(crossOver, 2, mixIn, 0),  // feedback mixer
  cord3(crossOver, 2, mixOut, 1), // high
  cord4(mixIn, 0, fx, 0),         // ping
  cord5(fx, 0, fx2, 0),           // pong
  cord6(fx2, 0, mixIn, 2),        // feedBack
  cord7(fx, 0, mixOut, 2),        // ping out
  cord8(crossOver2, 0, mixOut2, 0),
  cord9(crossOver2, 2, mixOut2, 1),
  cord10(crossOver2, 2, mixIn, 3),
  cord11(fx2, 0, mixOut2, 2)      // pong out
{


  if (delayBuffL && delayBuffR) {

    fx.begin(delayBuffL, STEREOMAKER_BUFFER_SIZE);
    fx2.begin(delayBuffR, STEREOMAKER_BUFFER_SIZE);
    fx.setCrossfadeLength(64);
    fx2.setCrossfadeLength(64);

  }
  // pongo estos a la mitad xq se suman los valores
  // del canal L y el R
  mixIn.gain(0, 0.5f);
  mixIn.gain(3, 0.5f);
}

FLASHMEM StereoMaker::~StereoMaker(){
  DEVICE_DESTRUCTOR;
  fx.end();
  fx2.end();

}

FLASHMEM modData2 StereoMaker::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case delayTime:
      result.defVal = 30;
      break;
    case feedback:
      result.defVal = 30;
      break;
    case dryWet:
      result.defVal = 63;
      break;
  }
  return result;
}

class LowPassGate final : public SynthVoice
{ // crossover + ping ponog delay 
  
  private:
    AudioFilterStateVariable filt1, filt2;
    AudioEffectMultiply vca1, vca2;
    AudioSynthWaveformDc dc, dc2;
    AudioEffectExpEnvelope env;
    AudioMixer4 mix;
    
    AudioConnection cord1, cord2, cord3, cord4, cord5, cord6, cord7, cord8, cord9;


  public:
    ~LowPassGate();
    
    AudioStream& getOutputStream(void) {return filt1;};
    AudioStream& getOutputStream2(void) {return filt2;};
    AudioStream& getInputStream(void) {return vca1;};
    AudioStream& getInputStream2(void) {return vca2;};

    LowPassGate();

    enum param_
    {
      attack,
      decay,
      cutoff,
      envToFilt,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case attack:
          env.attack(decayTable[val]);
          break;
        case decay: 
          env.decay(decayTable[val]);
          break;
        case cutoff:
          dc2.amplitude((2 * val - 127) * (1.0f / 127.0f), 1.4f);
          break;
        case envToFilt:
          mix.gain(1, val * (1.0f / 127.0f));
          break;
      }
    }

    // esta funcion es para los valores de parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){
      (void)MIDInote;(void)MIDIvel;(void)slide;
      env.noteOn();
    };
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_STEREO; }
};

FLASHMEM LowPassGate::LowPassGate() :
  cord1(dc, 0, env, 0), 
  cord2(vca1, 0, filt1, 0),  
  cord3(vca2, 0, filt2, 0), 
  cord4(env, 0, vca1, 1),        
  cord5(env, 0, vca2, 1),          
  cord6(env, 0, mix, 1),        
  cord7(dc2, 0, mix, 0),
  cord8(mix, 0, filt1, 1),
  cord9(mix, 0, filt2, 1)
{
  dc.amplitude(1.0);
  env.sustain(0.0f);
  env.release(0.0f);
  env.hold(0.0f);
  filt1.octaveControl(4.3f);
  filt1.frequency(500.0f);
  filt2.octaveControl(4.3f);
  filt2.frequency(500.0f);
}

FLASHMEM LowPassGate::~LowPassGate(){DEVICE_DESTRUCTOR;  }

FLASHMEM modData2 LowPassGate::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case attack:
      result.defVal = 10;
      break;
    case decay:
      result.defVal = 30;
      break;
    case cutoff:
      result.defVal = 20;
      break;
    case envToFilt:
      result.defVal = 25;
      break;
  }
  return result;
}

// ============================================================
// Decapitator - Analog saturation effect
// Add this class to voice.h (after the other effects)
// Also add: #include "AudioEffectSaturation.h" at the top
// ============================================================

class Decapitator final : public SynthVoice
{
  private:
    AudioEffectSaturation fx, fx2;
    AudioAmplifier filtPre, filtPre2;     // HP pre-filter (remove sub-bass before saturation)
    AudioFilterBiquad_DF2T filtPost, filtPost2;   // LP/HP tone shaping post-saturation
    AudioMixer4 mixOut, mixOut2;             // dry/wet mix
    AudioConnection cord1, cord2, cord3, cord4, cord5, cord6, cord7, cord8;


  public:
    ~Decapitator();
    
    AudioStream& getOutputStream(void) {
      return mixOut;
    };

    AudioStream& getOutputStream2(void) {
      return mixOut2;
    };

    // Input goes to both dry path (mixOut ch0) and saturation chain
    AudioStream& getInputStream(void) {
      return filtPre;
    };

    AudioStream& getInputStream2(void) {
      return filtPre2;
    };

    Decapitator();

    enum param_
    {
      setDrive,     // 0: Drive amount (gain into saturation)
      setStyle,     // 1: Saturation style (0-4 mapped from 0-127)
      setTone,      // 2: Post-saturation tone (dark ↔ bright)
      setMix,       // 3: Dry/Wet mix
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case setDrive:
        {
          // Exponential mapping: 0→1.0, 64→~5, 100→~18, 127→~55
          // This gives fine control at low drive and extreme range at high
          float d = 1.0f + (expf(val * 0.031f) - 1.0f) * 1.0f;
          // val=0:  1.0  (clean)
          // val=32: 2.7  (warm)  
          // val=64: 6.2  (crunchy)
          // val=96: 18.8 (distorted)
          // val=127: 52  (destroyed)
          
          fx.setDrive(d);
          fx2.setDrive(d);
          
          // Auto-gain compensation: reduce output as drive increases
          float autoGain = 1.0f / (1.0f + logf(d) * 0.35f);
          fx.setOutputGain(autoGain);
          fx2.setOutputGain(autoGain);
          break;
        }
        
        case setStyle:
        {
          // Map 0-127 to 5 styles (0-4)
          // uint8_t s = val / 26;  // 0-25→0, 26-51→1, 52-77→2, 78-103→3, 104-127→4
          // if (s > 4) s = 4;
          fx.setStyle(val);
          fx2.setStyle(val);
          break;
        }
        
        case setTone:
        {
          // Tilt EQ: val=0 dark, val=64 neutral, val=127 bright
          // Implemented as LP frequency sweep + gentle resonance
          // Dark (0):   LP at 800Hz   → very muffled
          // Neutral (64): LP at ~8kHz → balanced  
          // Bright (127): LP at 18kHz → open/airy
          /*
          // Exponential frequency mapping
          float freq = 800.0f * powf(22.5f, val / 127.0f); // 800 → 18000
          if (freq > 18000.0f) freq = 18000.0f;
          
          filtPost.setLowpass(0, freq, 0.707f);
          filtPost2.setLowpass(0, freq, 0.707f);
          
          // Add subtle high shelf boost at high tone values
          // using second biquad stage
          if (val > 80) {
            float boost = (val - 80) / 47.0f; // 0→1
            filtPost.setHighShelf(1, 4000.0f, 0.5f + boost * 2.0f);
            filtPost2.setHighShelf(1, 4000.0f, 0.5f + boost * 2.0f);
          } else {
            filtPost.setPassThru(1);
            filtPost2.setPassThru(1);
          }
          */

          filtPost.setCoefficients(1, LP_COEFS_F32[val]);
          filtPost2.setCoefficients(1, LP_COEFS_F32[val]);
        
          break;
        }
        
        case setMix:
        {
          // Dry/wet: 0=full dry, 127=full wet
          float wet = val * (1.0f / 127.0f);
          float dry = 1.0f - wet;
          mixOut.gain(0, dry);
          mixOut.gain(1, wet);
          mixOut2.gain(0, dry);
          mixOut2.gain(1, wet);
          break;
        }
      }
    }

    // valores por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){(void)MIDInote;(void)MIDIvel;(void)slide;};
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE; }
};

FLASHMEM Decapitator::Decapitator() : 
  cord1(filtPre, 0, fx, 0),           // pre-filter → saturation L
  cord2(fx, 0, filtPost, 0),           // saturation → post-filter L
  cord3(filtPost, 0, mixOut, 1),       // post-filter → wet mix L
  cord4(filtPre, 0, mixOut, 0),        // dry path L (pre-filtered for clean)
  cord5(filtPre2, 0, fx2, 0),          // pre-filter → saturation R
  cord6(fx2, 0, filtPost2, 0),         // saturation → post-filter R
  cord7(filtPost2, 0, mixOut2, 1),     // post-filter → wet mix R
  cord8(filtPre2, 0, mixOut2, 0)       // dry path R
{
  // Default: subtle warm tube saturation
  fx.setDrive(2.0f);
  fx2.setDrive(2.0f);
  fx.setStyle(0);
  fx2.setStyle(0);

  // Pre-filter: gentle HP at ~30Hz to prevent sub-bass mud
  // filtPre.setHighpass(0, 30.0f, 0.707f);
  // filtPre2.setHighpass(0, 30.0f, 0.707f);

  // Post-filter: start neutral
  filtPost.setLowpass(0, 16000.0f, 0.707f);
  filtPost2.setLowpass(0, 16000.0f, 0.707f);
  
  // Default mix: 100% wet
  mixOut.gain(0, 0.0f);   // dry
  mixOut.gain(1, 1.0f);   // wet
  mixOut2.gain(0, 0.0f);
  mixOut2.gain(1, 1.0f);
}

FLASHMEM Decapitator::~Decapitator(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 Decapitator::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case setDrive:
      result.defVal = 40;    // moderate warm drive
      break;
      
    case setStyle:
      result.defVal = 0;     // Tube A (warmest)
      break;
      
    case setTone:
      result.defVal = 75;    // slightly bright (natural presence)
      break;

    case setMix:
      result.defVal = 127;   // full wet by default
      break;
  }
  return result;
}

// ============================================================
// RingMod - ring modulator FX
// input L/R × (oscillator · amount + DC · (1 - amount))
// AMOUNT 0 = dry (× DC), 127 = full ring modulation (× oscillator)
// ============================================================

class RingMod final : public SynthVoice
{
  private:
    AudioEffectMultiply mult, mult2;   // L, R: in 0 = audio, in 1 = modulator
    AudioSynthWaveformModulated osc;            // modulator (non band-limited waves, cheaper)
    AudioSynthWaveformDc dc, pitchDc;           // dry part of the modulator
    AudioMixer4 modMix;                // ch0 = osc, ch1 = dc
    AudioConnection cord1, cord2, cord3, cord4, cord5;

    const short wave_type[4] = {
      WAVEFORM_SINE,
      WAVEFORM_TRIANGLE,
      WAVEFORM_SAWTOOTH,
      WAVEFORM_SQUARE
    };
    uint8_t waveMemory = 0;
    float slew_ = 1.4f;

  public:
    ~RingMod();

    AudioStream& getOutputStream(void) { return mult; };
    AudioStream& getOutputStream2(void) { return mult2; };
    AudioStream& getInputStream(void) { return mult; };
    AudioStream& getInputStream2(void) { return mult2; };

    RingMod();

    enum param_
    {
      amount,
      wave,
      slew,
      pitch,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case amount:
        {
          const float a = lineal[val];
          modMix.gain(0, a);
          modMix.gain(1, 1.0f - a);
          break;
        }

        case wave:
          if(val > 3) val = 3;
          if(val != waveMemory)
          {
            waveMemory = val;
            osc.begin(wave_type[waveMemory]);
          }
          break;
        
        case slew:
          slew_ = val * 8.0f;
          break;
        
        case pitch: // su máximo debe ser 127 para que haga tracking correcto si lo modulamos con note!
          const int8_t note = constrain(val - 60, -60, 60);// y aquí lo limitamos 120
          pitchDc.amplitude(note * semiTone, slew_);
          break;
        
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){(void)MIDInote;(void)MIDIvel;(void)slide;};
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE; }
    uint8_t getConstModParams() const override { return 0b00001001; } // CONT en AMOUNT y PITCH
};

FLASHMEM RingMod::RingMod() :
  cord1(pitchDc, 0, osc, 0),
  cord2(osc, 0, modMix, 0),
  cord3(dc, 0, modMix, 1),
  cord4(modMix, 0, mult, 1),
  cord5(modMix, 0, mult2, 1)
{
  osc.begin(1.0f, tuneTable[60], wave_type[0]);
  osc.frequencyModulation(5.0f);
  dc.amplitude(1.0f);
  modMix.gain(0, 0.0f);
  modMix.gain(1, 1.0f);
}

FLASHMEM RingMod::~RingMod(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 RingMod::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case amount:
      result.defVal = 127;
      break;
    case pitch:
      result.defVal = 60;    // C4
      break;
    case wave:
      result.defVal = 0;     // sine
      break;
    case slew:
      result.defVal = 50;
      break;
  }
  return result;
}

// ============================================================
// Folder - wave folder FX
// One AudioEffectWaveFolder per channel; one DC sets the fold gain of both
// (input 1 of the folder: DC 1/16 = x1, DC 1.0 = x16).
// AMOUNT: fold gain x1..x16. SYMMETRY: 0 = normal folder, 1..127 = symmetry
// mode from -1 (triangle) to +1 (hard clipper).
// DECAY + ENV>FOLD: envelope with attack 0 and no sustain, fired by the
// track's noteOn (envDc jumps and falls linearly to 0), added to AMOUNT in
// ctrlMix. ENV>FOLD is bipolar: + adds folds up to x16, - removes them down to x1.
// ============================================================

class Folder final : public SynthVoice
{
  private:
    AudioEffectWaveFolder fold, fold2;
    AudioSynthWaveformDc gainDc, envDc;   // AMOUNT, envolvente
    AudioMixer4 ctrlMix;                  // ch0 = gainDc, ch1 = envDc -> control de los dos folders
    AudioConnection cord1, cord2, cord3, cord4;
    float amountCtrl = 1.0f / 16.0f;      // nivel de gainDc (x1..x16 = 1/16..1)
    float envAmt = 0.0f;                  // ENV>FOLD, -1..1
    float decayMs = 100.0f;

  public:
    ~Folder();

    AudioStream& getOutputStream(void) { return fold; };
    AudioStream& getOutputStream2(void) { return fold2; };
    AudioStream& getInputStream(void) { return fold; };
    AudioStream& getInputStream2(void) { return fold2; };

    Folder();

    enum param_
    {
      amount,
      symmetry,
      decay,
      envFold,     // bipolar 0..126, 63 = 0
    };

    // también los usa tft.h para mostrar los valores
    static float gainOf(uint8_t val) { return 1.0f + lineal[val] * 15.0f; }
    static float symmetryOf(uint8_t val) { return -1.0f + (val - 1) * (2.0f / 126.0f); } // val 1..127

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case amount:
          amountCtrl = gainOf(val) * (1.0f / 16.0f);
          gainDc.amplitude(amountCtrl, 1.45f); // slew de un bloque (64 muestras)
          break;
        case symmetry:
          if(val == 0)
          {
            fold.mode(WAVEFOLDER_NORMAL);
            fold2.mode(WAVEFOLDER_NORMAL);
          }
          else
          {
            const float s = symmetryOf(val);
            fold.symmetry(s);
            fold2.symmetry(s);
            fold.mode(WAVEFOLDER_SYMMETRY);
            fold2.mode(WAVEFOLDER_SYMMETRY);
          }
          break;
        case decay:
          decayMs = decayTable[val];
          break;
        case envFold:
          envAmt = (val - 63) * (1.0f / 63.0f);
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    // la envolvente salta y cae a 0 en DECAY ms; su pico es una fracción de lo que le queda a AMOUNT
    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      (void)MIDInote; (void)MIDIvel; (void)slide;
      if(envAmt == 0.0f) return;
      const float room = envAmt > 0.0f ? 1.0f - amountCtrl : amountCtrl - (1.0f / 16.0f);
      envDc.amplitude(envAmt * room);
      envDc.amplitude(0.0f, decayMs);
    }
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE; }
    uint8_t getConstModParams() const override { return 0b00001011; } // CONT en AMOUNT, SYMMETRY y ENV>FOLD
};

FLASHMEM Folder::Folder() :
  cord1(gainDc, 0, ctrlMix, 0),
  cord2(envDc, 0, ctrlMix, 1),
  cord3(ctrlMix, 0, fold, 1),
  cord4(ctrlMix, 0, fold2, 1)
{
  gainDc.amplitude(1.0f / 16.0f); // x1
}

FLASHMEM Folder::~Folder(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 Folder::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case amount:
      result.defVal = 32;    // ~x4.8
      break;
    case symmetry:
      result.defVal = 0;     // normal folder
      break;
    case decay:
      result.defVal = 40;
      break;
    case envFold:
      result.defVal = 63;    // sin envolvente
      break;
  }
  return result;
}

// ============================================================
// NotchFx - stereo notch filter modulated by a sine oscillator
// One state variable filter per channel, LP + HP mixed (= notch).
// Frequency input of each filter = MANUAL (DC with slew) + sine: modMix
// adds them for L, modMix2 for R with the sine at negative gain (the notches
// move opposite). Filters centred at NOTCH_CENTER, 7 octaves per ±1.
// MODE morphs between the scenes of notchScenes (gains of the output mixers).
// ============================================================

// Escenas de MODE: ganancias de mix (L) y mix2 (R), canales
// 0 = LP propio, 1 = HP propio, 2 = BP del contrario, 3 = HP del contrario;
// la última columna es la resonancia (Q 0.7..5) de los dos filtros
const uint8_t NOTCH_SCENES = 4;
const uint8_t NOTCH_SCENE_RES = 8;   // columna de la resonancia
PROGMEM const float notchScenes[NOTCH_SCENES][9] = {
  //  L: LP   HP   BPo  HPo    R: LP   HP   BPo  HPo    RES
  {      1.f, 1.f, 0.f, 0.f,      1.f, 1.f, 0.f, 0.f,   0.7f },   // notch
  {      0.f, 1.f, 1.f, 0.f,      0.f, 1.f, 1.f, 0.f,   1.1f },   // HP + BP contrario
  {      0.9f, 0.f, 0.9f, 0.f,    0.9f, 0.f, 0.9f, 0.f, 1.7f },   // LP + BP contrario
  {      0.f, 0.f, 1.f, 0.f,      0.f, 0.f, 1.f, 0.f,   2.5f },   // solo BP contrario
  // {      1.f, 0.f, 0.f, 1.f,      1.f, 0.f, 0.f, 1.f,   1.0f },   // LP propio + HP contrario (tipo autopan)
  // {      1.f, 0.f, 0.f, 0.f,      0.f, 1.f, 0.f, 0.f,   0.7f },   // L solo LP, R solo HP (tipo autopan)
  // {      0.f, 1.f, 0.f, 0.f,      1.f, 0.f, 0.f, 0.f,   0.7f },   // L solo HP, R solo LP (tipo autopan)
};

class NotchFx final : public SynthVoice
{
  private:
    static constexpr float NOTCH_CENTER = 443.1f;          // = filterTable[63.5]: 20 Hz * 1.05^63.5
    static constexpr float MANUAL_STEP = 0.0100557f;       // log2(1.05) / 7: un paso de filterTable en el control
    static constexpr float MOD_DEPTH = 4.0f / 7.0f;        // seno a amplitud 1 = ±4 octavas

    AudioSynthWaveformSine osc;
    AudioSynthWaveformDc dc;           // MANUAL
    AudioMixer4 modMix, modMix2;       // control L, R: ch0 = dc, ch1 = osc (R invertido)
    AudioFilterStateVariable filt, filt2;
    AudioMixer4 mix, mix2;             // ch0 = LP, ch1 = HP, ch2 = BP del otro lado, ch3 = HP del otro lado
    AudioConnection cord1, cord2, cord3, cord4, cord5, cord6, cord7, cord8, cord9, cord10, cord11, cord12, cord13, cord14;

  public:
    ~NotchFx();

    AudioStream& getOutputStream(void) { return mix; };
    AudioStream& getOutputStream2(void) { return mix2; };
    AudioStream& getInputStream(void) { return filt; };
    AudioStream& getInputStream2(void) { return filt2; };

    NotchFx();

    enum param_
    {
      freq,
      amount,
      manual,
      mode,        // morph entre las escenas de notchScenes (0 = notch)
    };

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case freq:
          osc.frequency(tuneTable[val] / 32.0f);
          break;
        case amount:
          osc.amplitude(volumeTable[val]);
          break;
        case manual:   // igual que filterTable[val], con slew de un bloque
          dc.amplitude((val - 63.5f) * MANUAL_STEP, 1.4f);
          break;
        case mode:   // morph lineal entre escenas vecinas de notchScenes
        {
          const float pos = val * ((NOTCH_SCENES - 1) / 127.0f);
          uint8_t s = (uint8_t)pos;
          if(s > NOTCH_SCENES - 2) s = NOTCH_SCENES - 2;
          const float x = pos - s;
          const float* a = notchScenes[s];
          const float* b = notchScenes[s + 1];
          for(uint8_t ch = 0; ch < 4; ch++)
          {
            mix.gain(ch, a[ch] + (b[ch] - a[ch]) * x);
            mix2.gain(ch, a[ch + 4] + (b[ch + 4] - a[ch + 4]) * x);
          }
          const float res = a[NOTCH_SCENE_RES] + (b[NOTCH_SCENE_RES] - a[NOTCH_SCENE_RES]) * x;
          filt.resonance(res);
          filt2.resonance(res);
          break;
        }
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){(void)MIDInote;(void)MIDIvel;(void)slide;};
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_STEREO; }
    uint8_t getConstModParams() const override { return 0b00001111; } // CONT en FREQ, AMOUNT, MANUAL y MODE
};

FLASHMEM NotchFx::NotchFx() :
  cord1(dc, 0, modMix, 0),
  cord2(osc, 0, modMix, 1),
  cord3(dc, 0, modMix2, 0),
  cord4(filt, 0, mix, 0),        // LP L
  cord5(filt, 2, mix, 1),        // HP L
  cord6(filt2, 0, mix2, 0),      // LP R
  cord7(filt2, 2, mix2, 1),       // HP R
  cord8(filt2, 1, mix, 2),       // BP R -> L (MODE)
  cord9(filt, 1, mix2, 2),       // BP L -> R (MODE)
  cord10(osc, 0, modMix2, 1),
  cord11(modMix, 0, filt, 1),
  cord12(modMix2, 0, filt2, 1),
  cord13(filt2, 2, mix, 3),      // HP R -> L (MODE)
  cord14(filt, 2, mix2, 3)       // HP L -> R (MODE)
{
  osc.frequency(tuneTable[24]);
  osc.amplitude(0.0f);
  modMix.gain(0, 1.0f);
  modMix.gain(1, MOD_DEPTH);
  modMix2.gain(0, 1.0f);
  modMix2.gain(1, -MOD_DEPTH);
  filt.frequency(NOTCH_CENTER);
  filt2.frequency(NOTCH_CENTER);
  filt.octaveControl(7.0f);      // control ±1 = ±7 octavas
  filt2.octaveControl(7.0f);
  mix.gain(0, 1.0f);
  mix.gain(1, 1.0f);
  mix2.gain(0, 1.0f);
  mix2.gain(1, 1.0f);
  mix.gain(2, 0.0f);
  mix2.gain(2, 0.0f);
  mix.gain(3, 0.0f);
  mix2.gain(3, 0.0f);
}

FLASHMEM NotchFx::~NotchFx(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 NotchFx::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case freq:
      result.defVal = 24;    // C1, ~33 Hz
      break;
    case amount:
      result.defVal = 64;
      break;
    case manual:
      result.defVal = 64;
      break;
    case mode:
      result.defVal = 0;
      break;
  }
  return result;
}

// ============================================================
// FreqShifter - frequency shifter FX
// One AudioEffectFreqShift per channel (Hilbert + quadrature osc, feedback
// and dry/wet inside the object: no mixers). STEREO MIRROR shifts R the
// opposite way (from a mono device: L up, R down).
// ============================================================

class FreqShifter final : public SynthVoice
{
  private:
    AudioEffectFreqShift fs, fs2;
    float hz = 0.0f;
    bool mirror = true;

    void applyShift() {
      fs.frequency(hz);
      fs2.frequency(mirror ? -hz : hz);
    }

  public:
    ~FreqShifter();

    AudioStream& getOutputStream(void) { return fs; };
    AudioStream& getOutputStream2(void) { return fs2; };
    AudioStream& getInputStream(void) { return fs; };
    AudioStream& getInputStream2(void) { return fs2; };

    FreqShifter();

    enum param_
    {
      shift,
      feedback,
      dryWet,
      stereo,
    };

    // 64 = 0 Hz; cubic curve up to ±2 kHz, fine near zero. Also used by tft.h
    static float shiftOf(uint8_t val) {
      const float d = ((int)val - 64) * (1.0f / 63.0f);
      return 2000.0f * d * d * d;
    }

    void setParam(uint8_t param, uint8_t val)
    {
      switch(param)
      {
        case shift:
          hz = shiftOf(val);
          applyShift();
          break;
        case feedback:
          fs.feedback(lineal[val] * 0.98f);
          fs2.feedback(lineal[val] * 0.98f);
          break;
        case dryWet:
          fs.mix(lineal[val]);
          fs2.mix(lineal[val]);
          break;
        case stereo:
          mirror = val;
          applyShift();
          break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){(void)MIDInote;(void)MIDIvel;(void)slide;};
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_STEREO; }
    uint8_t getConstModParams() const override { return 0b00000111; } // CONT en SHIFT, FEEDBACK y DRY / WET
};

FLASHMEM FreqShifter::FreqShifter() {}

FLASHMEM FreqShifter::~FreqShifter(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 FreqShifter::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case shift:
      result.defVal = 80;    // ~+33 Hz
      break;
    case feedback:
      result.defVal = 0;
      break;
    case dryWet:
      result.defVal = 127;
      break;
    case stereo:
      result.defVal = 1;     // mirror
      break;
  }
  return result;
}

// ============================================================
// FdnReverb - reverb FDN estereo con dry/wet interno (lib/Audio/EffectReverbFDN.h)
// Entrada L/R -> FDN (suma mono hacia dentro), el dry de cada canal se mezcla
// con la salida estereo de la reverb dentro del propio objeto.
// ============================================================
class FdnReverb final : public SynthVoice
{
  private:
    AudioEffectReverbFDN fdn;
    AudioFDNPort inL, inR, outL, outR;   // puertos simetricos: L y R pasan por las mismas etapas
    AudioConnection cord1, cord2, cord3, cord4;

  public:
    ~FdnReverb();

    AudioStream& getOutputStream(void) { return outL; }
    AudioStream& getOutputStream2(void) { return outR; }
    AudioStream& getInputStream(void) { return inL; }
    AudioStream& getInputStream2(void) { return inR; }

    FdnReverb();

    // false si la FDN se quedó sin RAM2 al reservar sus buffers (lo comprueba la creación del FX)
    bool ready() const { return fdn.ready(); }

    enum param_
    {
      decay,
      room,
      tone,        // bipolar 0..126: oscuro (agudos) <- 63 -> brillante (graves)
      dryWet,
    };

    void setParam(uint8_t param, uint8_t val)
    {
      const float n = val / 127.0f;
      switch(param)
      {
        case decay:  fdn.size(n);   break;
        case room:   fdn.room(n);   break;
        case tone:
        {
          // centro (63): sin damp de agudos y lodamp 0.15; izquierda: mas damp de agudos;
          // derecha: mas damp de graves (lodamp de 0.15 a 0.65). Los extremos no llegan
          // al limite del objeto: hidamp max 0.75 (~1.5 kHz), lodamp max 0.65 (~630 Hz)
          const float t = ((int)val - 63) / 63.0f;
          if(t <= 0.0f) { fdn.hidamp(-t * 0.75f); fdn.lodamp(0.15f); }
          else          { fdn.hidamp(0.0f); fdn.lodamp(0.15f + 0.5f * t); }
          break;
        }
        case dryWet: fdn.mix(n);    break;
      }
    }

    modData2 defParamSet(uint8_t track, uint8_t param);

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide){(void)MIDInote;(void)MIDIvel;(void)slide;};
    void noteOff(void){};
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | IS_STEREO; }
};

// fdn(1.0f): sala de 0.5x a 1x, la mitad de RAM2 que la reverb del mixer (que llega a 2x)
FLASHMEM FdnReverb::FdnReverb() : fdn(1.0f), cord1(inL, 0, fdn, 0), cord2(inR, 0, fdn, 1), cord3(fdn, 0, outL, 0), cord4(fdn, 1, outR, 0)
{
  fdn.hidamp(0.0f);    // tone al centro
  fdn.lodamp(0.15f);
  fdn.mod(0.5f);   // fijo: no cabe en los 4 parametros
}

FLASHMEM FdnReverb::~FdnReverb(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 FdnReverb::defParamSet(uint8_t track, uint8_t param)
{
  (void)track;
  modData2 result;
  switch(param)
  {
    case decay:  result.defVal = 70; break;
    case room:   result.defVal = 60; break;
    case tone:   result.defVal = 63; break;
    case dryWet: result.defVal = 40; break;
  }
  return result;
}

#endif