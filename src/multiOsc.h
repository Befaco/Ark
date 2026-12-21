#ifndef harmonic_oscillator 
#define harmonic_oscillator 

const uint8_t MOVoices = 8;
const uint8_t maxPos = MOVoices - 1;

class MultiOsc final : public SynthVoice
{

  private:
    AudioSynthWaveformModulated osc[MOVoices];
    AudioEffectMultiply vca[MOVoices];
    AudioMixer4 ampMix[MOVoices];
    AudioSynthWaveformDc ampDc[MOVoices]; // solo necesitamos uno porq los niveles quedan en el mixer...[MOVoices];
    AudioSynthWaveformDcExp dc; // pitch
    AudioSynthWaveformDc dcEnv; // campana
    AudioEffectExpEnvelope env;
    AudioEffectExpEnvelope finalEnv;
    AudioMixer4 mix1;      // vca[0-3]
    AudioMixer4 mix2;      // vca[4-7]
    AudioMixer4 mix;       // mix1 + mix2
    AudioConnection cordDc[MOVoices];
    AudioConnection cordVca[MOVoices];
    AudioConnection cordMix[MOVoices];
    AudioConnection cordAmpDc[MOVoices];
    AudioConnection cordEnvMix[MOVoices];
    AudioConnection cordAmpMix[MOVoices];
    AudioConnection cord1, cord2, cord3, cord4;

    bool updateScanner = false;
    float scannerPosition;  
    float scannerWidth;    
    uint8_t lastVelo = 128;
    /*
    Mínimo útil: 0.5 - muy estrecho, casi solo una voz suena
    Rango típico: 1.0 a 3.0 - balance entre foco y suavidad
    Máximo útil: voices / 2 - muy amplio, muchas voces suenan simultáneamente 
    */
    float scannerAmount; 
    uint8_t slideTime_;
    int8_t octave = 5;
    int8_t note;

  public:
    ~MultiOsc();
    AudioStream& getOutputStream(void) {; return finalEnv;};

    MultiOsc();

    void noteOn(uint8_t MIDInote, uint8_t MIDIvel, bool slide)
    {
      if(updateScanner == true) updateVoiceGains(MOVoices);
      note = constrain(MIDInote - 60 + (octave * 12), -60, 60);
      if(lastVelo != MIDIvel)
      {
        lastVelo = MIDIvel;
        osc[0].amplitude(volumeTable[lastVelo]);
        osc[1].amplitude(volumeTable[lastVelo]);
        osc[2].amplitude(volumeTable[lastVelo]);
        osc[3].amplitude(volumeTable[lastVelo]);
        osc[4].amplitude(volumeTable[lastVelo]);
        osc[5].amplitude(volumeTable[lastVelo]);
        osc[6].amplitude(volumeTable[lastVelo]);
        osc[7].amplitude(volumeTable[lastVelo]);
      }
      dc.amplitude(note * semiTone, slideTime_ * slide, slide);
      env.noteOn();
      finalEnv.noteOn();
    }

    // máximo 8 parámetros:
    enum param_
    {
      oct,
      pos,
      amount,
      width,

      attack, 
      decay, 
      envLevel,
      harmonics,
      
    };

    const float harmSer[11][MOVoices] = {
        // natural
        {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f},
        // odd
        {1.0f, 3.0f, 5.0f, 7.0f, 9.0f, 11.0f, 13.0f, 15.0f},
        // odd folded
        {1.0f, 1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 6.5f, 7.5f},
        // odd ULTRA FOLDED
        {1.0f, 1.5f, 2.25f, 2.5f, 2.75f, 3.25f, 3.5f, 3.75f},
        // Fibonacci
        {1.0f, 1.0f, 2.0f, 3.0f, 5.0f, 8.0f, 13.0f, 21.0f},
        // Stretched /  strings
        {1.0f, 2.02f, 3.06f, 4.12f, 5.20f, 6.30f, 7.42f, 8.56f},
        // Octaves + fifth
        {1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f, 16.0f},
        // Bell
        {1.0f, 2.76f, 5.40f, 8.93f, 13.34f, 18.64f, 24.83f, 31.92f},
        // Primes
        {1.0f, 2.0f, 3.0f, 5.0f, 7.0f, 11.0f, 13.0f, 17.0f},
        // Powers of 1.5
        {1.0f, 1.5f, 2.25f, 3.375f, 5.06f, 7.59f, 11.39f, 17.09f},
        // Randomized slight
        {1.0f, 2.03f, 2.97f, 4.05f, 4.92f, 6.08f, 6.95f, 8.02f}
    };

    void setParam(uint8_t param, uint8_t val)
    {
        switch(param)
        {
            case oct:
                octave = constrain(val, 0, 10) - 5;
                break;
            case pos:
                scannerPosition = (val * maxPos) / 127.0f;
                updateScanner = true;
                break;
            case amount:
                scannerAmount = (2 * val - 127) * (1.0f / 127.0f); // de -1.0 a +1.0
                updateScanner = true;
                break;
            case width:
                // rango de 0.5 a MOVoices / 2.0f
                scannerWidth = 0.5f + ((3.5f * val) / 127.0f);
                updateScanner = true;
                break;
            case attack:
                env.attack(decayTable[val]);
                break; 
            case decay: 
                env.decay(decayTable[val]);
                break; 
            case envLevel:
                dcEnv.amplitude(val * (1.0f / 127.0f));
                break;
            case harmonics:
                if(val > 10) val = 10;
                for(int i = 0; i < MOVoices; i++)
                {
                    osc[i].frequency(tuneTable[60] * harmSer[val][i]);
                }
                break;
            case update__:
                if(updateScanner == true) updateVoiceGains(MOVoices);
                break;
      }
    }

    // esta funcion es para los parámetros por defecto
    modData2 defParamSet(uint8_t track, uint8_t param);

    // Calcula el gain para cada voz basado en scanner position y width
    // voice_index: índice de la voz (0 a voices-1)
    // position: posición del scanner (0.0 a voices-1, puede ser flotante)
    // width: ancho de la campana (mayor = más voces activas simultáneamente)
    // amount: profundidad del efecto (0.0 = todas las voces igual, 1.0 = efecto completo)
    float calculateScannerGain(uint8_t voice_index) {
        float distance = fabsf((float)voice_index - scannerPosition);
        float normalized_distance = distance / scannerWidth;
        
        float gain;
        if (normalized_distance > 1.0f) {
            gain = 0.0f;
        } else {
            // Dentro del ancho, usar curva de coseno (suave)
            // gain = (cosf(normalized_distance * M_PI) + 1.0f) * 0.5f;
            // O si prefieres triangular (lineal):
            gain = 1.0f - normalized_distance;
        }
        
        // amount ahora va de -1.0 a 1.0
        // amount = -1: scanner invertido (1 - gain) con compensación 1.0
        // amount = 0: todas las voces a 0.5 (punto medio)
        // amount = 1: scanner normal con gain original
        
        float effective_gain = (scannerAmount >= 0.0f) ? gain : (1.0f - gain);
        return 0.5f + (effective_gain - 0.5f) * fabsf(scannerAmount);
    }

    // Uso:
    void updateVoiceGains(uint8_t voices) {
        // float scannerPosition = 3.5f;  // ejemplo: entre voz 3 y 4
        // float scannerWidth = 2.0f;     // ejemplo: afecta ~2 voces a cada lado
        // float scannerAmount = 0.8f;    // ejemplo: 80% de efecto
#ifdef ARK_DEBUG
        // Serial.print("scannerPosition: ");
        // Serial.println(scannerPosition);
        // Serial.print("scannerAmount: ");
        // Serial.println(scannerAmount);
        // Serial.print("scannerWidth: ");
        // Serial.println(scannerWidth);
#endif
        float voiceGains[MOVoices];
        float totalGain = 0.0f;
        for (uint8_t i = 0; i < voices; i++) {
            voiceGains[i] = calculateScannerGain(i);
            // Aplicar gain al VCA de la voz i
            totalGain += voiceGains[i];
            
#ifdef ARK_DEBUG

        // Serial.print(" osc");
        // Serial.print(i);
        // Serial.print(" gain: ");
        // Serial.print(voiceGains[i]);
        // Serial.print(", envGain: ");
        // Serial.println(1.0f - (voiceGains[i] * 2));
#endif
        }
        // Segundo paso: calcular compensación
        // Normalizar para mantener suma constante igual a 'voices'
        // float compensation = (totalGain > 0.0f) ? (voices / totalGain) : 1.0f;
        float compensation =  voices / totalGain;
        float ratio2 = voices / (voices - totalGain);
         // Tercer paso: aplicar ganancias compensadas
        for (uint8_t i = 0; i < voices; i++) {
            float gain = voiceGains[i] * compensation / voices;
            ampDc[i].amplitude(gain, 1.4f);
            gain = 1.0f - (voiceGains[i] * 2.0f);
            gain = (gain < 0.0 ) ? (gain * compensation / voices) : (gain * ratio2 / voices);
            ampMix[i].gain(1, gain);
        }
        updateScanner = false;
    }

    void noteOff(void){
        finalEnv.noteOff();
    };
    bool isPlaying(void) {return true;};
    uint16_t getInfo() const override { return IS_DEVICE | NEEDS_NOTES; }
};

FLASHMEM MultiOsc::MultiOsc()
{
    // aqui ajustes o inicializaciones si fueran necesarias
    for(int i = 0; i < MOVoices; i++)
    {
        cordDc[i].connect(dc, 0, osc[i], 0); // pitch
        cordVca[i].connect(osc[i], 0, vca[i], 0);
        // vca[0-3] a mix1, vca[4-7] a mix2
        if(i < 4) {
            cordMix[i].connect(vca[i], 0, mix1, i);
            mix1.gain(i, 0.8f);
        } else {
            cordMix[i].connect(vca[i], 0, mix2, i - 4);
            mix2.gain(i - 4, 0.8f);
        }
        cordAmpDc[i].connect(ampDc[i], 0, ampMix[i], 0); // dc en canal 0
        cordEnvMix[i].connect(env, 0, ampMix[i], 1); // env en canal 1
        cordAmpMix[i].connect(ampMix[i], 0, vca[i], 1);
        osc[i].begin(WAVEFORM_SINE);
        osc[i].amplitude(1.0f);
        osc[i].frequencyModulation(5.0f);
        ampMix[i].gain(0, 1.0f); // dc en canal 0
    }
    // Combinar mix1 y mix2 en mix
    cord1.connect(mix1, 0, mix, 0);
    cord2.connect(mix2, 0, mix, 1);
    mix.gain(0, 1.0f);
    mix.gain(1, 1.0f);

    cord3.connect(dcEnv, 0, env, 0);
    cord4.connect(mix, 0, finalEnv, 0);
    env.sustain(0.0f);
    finalEnv.attack(2.0f);
    finalEnv.hold(.00f);
    finalEnv.sustain(1.0f);
    finalEnv.release(100.0f);
}

FLASHMEM MultiOsc::~MultiOsc(){DEVICE_DESTRUCTOR;}

FLASHMEM modData2 MultiOsc::defParamSet(uint8_t track, uint8_t param)
{
    (void)track;
  modData2 result;
  switch(param)
  {
    case oct:
        result.defVal = 5;
        break;
    case amount:
        result.defVal = 127;
        break;
    case width:
        result.defVal = 20;
        break;
    case decay:
        result.defVal = 20;
        break;
  }
  return result;
}

#endif
