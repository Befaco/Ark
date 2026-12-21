/* Audio Library for Teensy 3.X
 * Pitch Shifter / Modulated Delay with CV control
 */

#include <Arduino.h>
#include <Audio.h>
#include "arm_math.h"
#include "effect_pitchshift_improved.h"

boolean AudioEffectPitchShift::begin(short *buffer, uint16_t buffer_size)
{
    if (buffer == NULL || buffer_size < 1024)
        return false;
    
    _buffer = buffer;
    _buffer_size = buffer_size;
    _write_index = 0;
    
    // Initialize read pointers separated by half buffer
    _read_index1 = 0;
    _read_index2 = _buffer_size / 2;
    _time_fade = 0;
    _active_tap = 0;

    // Clear buffer
    memset(_buffer, 0, _buffer_size * sizeof(int16_t));
    
    return true;
}

void AudioEffectPitchShift::setPitchRange(float semitones)
{
    _pitch_range = semitones;
}

void AudioEffectPitchShift::setModDepth(float depth)
{
    // Clamp 0.0 a 1.0
    if (depth < 0.0) depth = 0.0;
    if (depth > 1.0) depth = 1.0;
    _mod_depth = depth;
}

void AudioEffectPitchShift::useLinearModulation(bool enable)
{
    _use_linear_mod = enable;
}

void AudioEffectPitchShift::setDelayTime(float ms)
{
    float delay_samples = 0;  // Auto mode: usa mitad del buffer

    if (ms > 0.0) {
        // Convertir ms a samples
        delay_samples = (ms / 1000.0) * AUDIO_SAMPLE_RATE_EXACT;

        // Clamp al tamaño del buffer (dejar margen para crossfade)
        if (delay_samples > _buffer_size - _crossfade_length)
            delay_samples = _buffer_size - _crossfade_length;
        if (delay_samples < _crossfade_length)
            delay_samples = _crossfade_length;
    }

    // update() recoloca las lecturas con un fundido; si ya hay uno, al terminar aplica el último valor
    if (delay_samples != _delay_time_samples) {
        _delay_time_samples = delay_samples;
        _delay_changed = true;
    }
}

void AudioEffectPitchShift::placeReadPointers(void)
{
    const float delay_samples = _delay_time_samples;

    if (delay_samples <= 0.0) {
        _read_index1 = 0;
        _read_index2 = _buffer_size / 2;
        return;
    }

    // Posicionar read pointer 1 detrás del write
    _read_index1 = _write_index - delay_samples;
    if (_read_index1 < 0) _read_index1 += _buffer_size;
    
    // FIX: Separar read pointer 2 basándose en delay time, no en buffer size
    // Usar mitad del delay time para separación (mejor para delays cortos)
    float separation = delay_samples * 0.5;
    
    // Asegurar separación mínima para que crossfade funcione
    if (separation < _crossfade_length) 
        separation = _crossfade_length;
    
    _read_index2 = _read_index1 + separation;
    if (_read_index2 >= _buffer_size) _read_index2 -= _buffer_size;
}

void AudioEffectPitchShift::setCrossfadeLength(uint16_t samples)
{
    // Clamp a valores razonables
    if (samples < 64) samples = 64;      // Mínimo: 1 block (1.45ms @ 44.1kHz)
    if (samples > 1024) samples = 1024;  // Máximo razonable (23ms @ 44.1kHz)
    _crossfade_length = samples;
}

void AudioEffectPitchShift::setReverseMode(bool enable)
{
    _reverse_mode = enable;
}

void AudioEffectPitchShift::setMix(float mix)
{
    if (mix < 0.0) mix = 0.0;
    if (mix > 1.0) mix = 1.0;
    _mix = mix;
}

inline float AudioEffectPitchShift::calculatePitchRatio(float cv)
{
    float ratio;
    
    if (_use_linear_mod) {
        // Modulación lineal (chorus/flanger)
        // CV -1.0 a +1.0 → ratio varía ±mod_depth alrededor de 1.0
        ratio = 1.0 + (cv * _mod_depth);
    } else {
        // Modulación exponencial (pitch shifting)
        // CV -1.0 a +1.0 → semitones → 2^(semitones/12)
        float semitones = cv * _pitch_range;
        ratio = powf(2.0, semitones / 12.0);
    }
    
    // Clamp a valores razonables
    if (ratio < 0.25) ratio = 0.25;  // -2 octaves
    if (ratio > 4.0) ratio = 4.0;    // +2 octaves
    
    return ratio;
}

inline int16_t AudioEffectPitchShift::readInterpolated(float index)
{
    // Wrap index
    while (index >= _buffer_size)
        index -= _buffer_size;
    while (index < 0)
        index += _buffer_size;
    
    // Get integer and fractional parts
    uint16_t idx = (uint16_t)index;
    float frac = index - idx;
    
    // Get neighbor index (wrap around)
    uint16_t idx_next = idx + 1;
    if (idx_next >= _buffer_size)
        idx_next = 0;
    
    // Linear interpolation
    float sample = _buffer[idx] * (1.0 - frac) + _buffer[idx_next] * frac;
    
    return (int16_t)sample;
}

inline float AudioEffectPitchShift::wrapIndex(float index)
{
    while (index >= _buffer_size)
        index -= _buffer_size;
    while (index < 0)
        index += _buffer_size;
    return index;
}

// Distancia de una lectura a la escritura, por cualquiera de los dos lados
inline float AudioEffectPitchShift::distanceToWrite(float index)
{
    float dist = _write_index - index;
    if (dist < 0) dist += _buffer_size;
    return min(dist, _buffer_size - dist);
}

// Salida de un par de lecturas. Cada una salta cuando se cruza con la escritura: suena solo
// la activa y, al acercarse a la escritura, se funde con la otra para llegar al cruce en silencio
inline int16_t AudioEffectPitchShift::readTaps(float index1, float index2, uint8_t &tap)
{
    const float margin = 6.0f;  // más que lo máximo que se acerca en una muestra

    float distance = distanceToWrite(tap ? index2 : index1);
    if (distance <= margin)
    {
        tap = !tap;  // ya no sonaba: pasa a sonar solo la otra
        distance = distanceToWrite(tap ? index2 : index1);
    }

    const float main_index = tap ? index2 : index1;
    if (distance >= _crossfade_length)
        return readInterpolated(main_index);

    float gain = (distance - margin) / (_crossfade_length - margin);
    if (gain < 0.0f) gain = 0.0f;

    const float other_index = tap ? index1 : index2;
    return (int16_t)(readInterpolated(main_index) * gain + readInterpolated(other_index) * (1.0f - gain));
}

void AudioEffectPitchShift::update(void)
{
    audio_block_t *block_audio;
    audio_block_t *block_cv;
    
    if (_buffer == NULL)
        return;
    
    block_audio = receiveWritable(0);
    block_cv = receiveReadOnly(1);
    
    if (block_audio)
    {
        // Convert CV to float (or use 0.0 if no CV connected)
        float cv_f32[AUDIO_BLOCK_SAMPLES];
        
        if (block_cv) {
            arm_q15_to_float(block_cv->data, cv_f32, AUDIO_BLOCK_SAMPLES);
        } else {
            // No CV connected: use 0.0 (ratio = 1.0, no modulation)
            memset(cv_f32, 0, sizeof(cv_f32));
        }

        // Delay time nuevo: las lecturas antiguas siguen sonando durante el fundido
        if (_delay_changed && _time_fade == 0)
        {
            _delay_changed = false;
            _old_read1 = _read_index1;
            _old_read2 = _read_index2;
            _old_active_tap = _active_tap;
            _active_tap = 0;
            placeReadPointers();
            _time_fade = TIME_FADE_SAMPLES;
        }

        for (uint16_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
        {
            // Guardar input dry para mix
            int16_t dry_sample = block_audio->data[i];
            
            // Write input to buffer
            _buffer[_write_index] = dry_sample;
            
            // Calculate pitch ratio from CV
            float pitch_ratio = calculatePitchRatio(cv_f32[i]);
            
            // Aplicar reverse mode si está activo
            if (_reverse_mode)
                pitch_ratio = -pitch_ratio;
            
            int16_t wet_sample = readTaps(_read_index1, _read_index2, _active_tap);

            // Fundido de la posición antigua a la nueva tras un cambio de delay time
            if (_time_fade > 0)
            {
                const float old_gain = _time_fade / (float)TIME_FADE_SAMPLES;
                wet_sample = (int16_t)(readTaps(_old_read1, _old_read2, _old_active_tap) * old_gain + wet_sample * (1.0f - old_gain));
                _old_read1 = wrapIndex(_old_read1 + pitch_ratio);
                _old_read2 = wrapIndex(_old_read2 + pitch_ratio);
                _time_fade--;
            }

            // Apply dry/wet mix
            block_audio->data[i] = (int16_t)(dry_sample * (1.0 - _mix) + wet_sample * _mix);
            
            // Advance read pointers at variable speed
            _read_index1 = wrapIndex(_read_index1 + pitch_ratio);
            _read_index2 = wrapIndex(_read_index2 + pitch_ratio);

            // Advance write pointer at constant speed
            _write_index++;
            if (_write_index >= _buffer_size)
                _write_index = 0;
        }
    }
    
    if (block_cv)
        release(block_cv);
    
    if (block_audio)
    {
        transmit(block_audio, 0);
        release(block_audio);
    }
}