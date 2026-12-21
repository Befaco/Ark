/* Audio Library for Teensy 3.X
 * Pitch Shifter / Modulated Delay with CV control
 * Variable playback speed with dual-pointer crossfade
 * Features: pitch shift, chorus, flanger, delay, reverse
 * 
 * Input 0: Audio signal (required)
 * Input 1: CV modulation (optional - uses 0.0 if not connected)
 */

#ifndef effect_pitchshift_h_
#define effect_pitchshift_h_

#include "Arduino.h"
#include "AudioStream.h"

class AudioEffectPitchShift : public AudioStream
{
public:
    AudioEffectPitchShift(void) : AudioStream(2, inputQueueArray) 
    {
        _buffer = NULL;
        _buffer_size = 0;
        _write_index = 0;
        _read_index1 = 0;
        _read_index2 = 0;
        _crossfade_length = 512;
        _pitch_range = 12.0;  // ±12 semitones (1 octave)
        _mod_depth = 0.1;     // 10% para modulación lineal
        _use_linear_mod = false;
        _reverse_mode = false;
        _mix = 1.0;           // 100% wet por defecto
        _delay_time_samples = 0;  // Auto (mitad del buffer)
        _delay_changed = false;
        _old_read1 = 0;
        _old_read2 = 0;
        _time_fade = 0;
        _active_tap = 0;
        _old_active_tap = 0;
    }
    
    void end() { 
        _buffer = NULL; 
        _buffer_size = 0; 
    }

    ~AudioEffectPitchShift()
    {
        AUDIOSTREAM_DESCTRUCTOR;
        SAFE_RELEASE_INPUTS();
        _buffer = NULL;    // defensivo
        _buffer_size = 0;
    }
    // Inicialización
    boolean begin(short *buffer, uint16_t buffer_size);
    
    // Control de pitch shifting (modo exponencial)
    void setPitchRange(float semitones);  // Rango de pitch shift (defecto ±12)
    
    // Control de modulación lineal (modo chorus/flanger)
    void setModDepth(float depth);        // Profundidad 0.0-1.0 (defecto 0.1 = ±10%)
    void useLinearModulation(bool enable); // true = lineal, false = exponencial
    
    // Control de delay time
    void setDelayTime(float ms);          // Delay fijo en ms (0 = auto: mitad buffer)
    void setCrossfadeLength(uint16_t samples); // Longitud del crossfade (64-1024, defecto 512)
    
    // Modos especiales
    void setReverseMode(bool enable);     // true = reproducción inversa
    
    // Mix dry/wet
    void setMix(float mix);               // 0.0 = dry, 1.0 = wet
    
    virtual void update(void);
    
private:
    audio_block_t *inputQueueArray[2];
    int16_t *_buffer;
    uint16_t _buffer_size;
    uint16_t _write_index;
    float _read_index1;
    float _read_index2;
    uint16_t _crossfade_length;
    
    // Parámetros de modulación
    float _pitch_range;       // Para modo exponencial
    float _mod_depth;         // Para modo lineal
    bool _use_linear_mod;     // Selección de modo
    
    // Características adicionales
    bool _reverse_mode;
    float _mix;
    float _delay_time_samples;

    // Cambio de delay time: update() recoloca las lecturas con un fundido
    static const uint16_t TIME_FADE_SAMPLES = 256;  // ~5.8 ms
    volatile bool _delay_changed;
    float _old_read1;       // lecturas de antes del cambio, mientras dura el fundido
    float _old_read2;
    uint16_t _time_fade;    // muestras que quedan de fundido (0 = sin fundido)
    uint8_t _active_tap;    // lectura que suena: 0 = _read_index1, 1 = _read_index2
    uint8_t _old_active_tap;

    void placeReadPointers(void);
    inline float wrapIndex(float index);
    inline float distanceToWrite(float index);
    inline int16_t readTaps(float index1, float index2, uint8_t &tap);
    inline int16_t readInterpolated(float index);
    inline float calculatePitchRatio(float cv);
};

#endif