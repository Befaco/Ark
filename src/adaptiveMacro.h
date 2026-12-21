#pragma once
class AdaptiveMacro {
private:
    int targetValue = 0;
    float currentValue = 0.0f;
    float smoothingSpeed = 0.1f;  // Variable dinámica
    
    elapsedMillis timeSinceLastChange;
    
    // Parámetros de ajuste
    const float minSmoothing = 0.008f;   // Más lento (ajuste fino)
    const float maxSmoothing = 0.08f;    // Más rápido (cambios bruscos)
    
public:
    void updateFromEncoder(int encoderDelta) {
        if (encoderDelta != 0) {
            targetValue += encoderDelta;
            targetValue = constrain(targetValue, 0, 127);
            
            // Calcular "agresividad" basada en:
            // 1. Magnitud del cambio
            // 2. Frecuencia (tiempo desde último cambio)
            
            float magnitude = abs(encoderDelta);  // Cuánto cambia (1 o 8)
            float frequency = 1000.0f / (timeSinceLastChange + 1); // Cambios por segundo
            
            // Más agresividad = smoothing más rápido
            float aggressiveness = (magnitude / 8.0f) * (frequency / 10.0f);
            aggressiveness = constrain(aggressiveness, 0.0f, 1.0f);
            
            smoothingSpeed = minSmoothing + (aggressiveness * (maxSmoothing - minSmoothing));
            
            timeSinceLastChange = 0;  // Reset automático
        }
        
        // Si pasa mucho tiempo sin cambios, reducir velocidad
        if (timeSinceLastChange > 500) {
            smoothingSpeed = max(smoothingSpeed * 0.98f, minSmoothing);
        }
    }
    
    // salta directamente a un valor (sin smoothing)
    void setValue(int v) {
        targetValue = constrain(v, 0, 127);
        currentValue = targetValue;
    }

    // posición final del macro (la que se guarda en MACROS.DAT)
    uint8_t getTarget() const {
        return (uint8_t)targetValue;
    }
    
    int8_t update() {
        // One-pole LP con velocidad adaptativa
        currentValue += (targetValue - currentValue) * smoothingSpeed;
        return (int8_t)roundf(currentValue);
    }
};

AdaptiveMacro macros[4];