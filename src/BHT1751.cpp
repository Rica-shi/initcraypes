#include "BHT1751.h"

// Map software brightness (0..(2^PWM_RES-1)) to hardware PWM taking into
// account whether the driver inverts the signal.
static int mapOutputDuty(int in) {
    int maxDuty = (1 << PWM_RES) - 1;
#if GROWLIGHT_INVERTED
    return maxDuty - in;
#else
    return in;
#endif
}

// Constructor: Set initial tracking defaults
GrowLight::GrowLight() {
    _currentBrightness = BRIGHTNESS_OFF;
    _targetBrightness = BRIGHTNESS_OFF;
    _lastReadTarget = -1;
    _stableReadCount = 0;
    _currentStatus = "UNKNOWN";
}

// Choose a dimming step based on how far we need to move.
static int chooseDimmingStep(int current, int target) {
    int delta = abs(target - current);
    if (delta >= 160) {
        return FAST_DIMMING_STEP;
    }
    if (delta >= 100) {
        return 60;
    }
    if (delta >= 40) {
        return 40;
    }
    return DIMMING_STEP;
}

// Initialization task
void GrowLight::begin() {
    // PWM Setup utilizing modern ledc parameters
    ledcSetup(LEDC_CHANNEL, PWM_FREQ, PWM_RES);
    ledcAttachPin(GROWLIGHT_PIN, LEDC_CHANNEL);
    ledcWrite(LEDC_CHANNEL, mapOutputDuty(BRIGHTNESS_OFF));

    // Initializing BH1750 on defined I2C pins with slower clock for servo EMI immunity
    Wire.begin(SDA_PIN, SCL_PIN);
    Wire.setClock(I2C_CLOCK_STRETCH);  // Slower I2C = more noise resistant
    _lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);
}

// Main execution loop method called inside master loop
void GrowLight::update() {
    float lux = getLux();
    int requiredBrightness;

    // Evaluate light condition threshold maps
    if (lux >= BRIGHT_THRESHOLD) {
        requiredBrightness = BRIGHTNESS_OFF;
        _currentStatus = "BRIGHT";
    }
    else if (lux > MEDIUM_THRESHOLD) {
        requiredBrightness = BRIGHTNESS_LOW;
        _currentStatus = "HIGH AMBIENT";
    }
    else if (lux > LOW_THRESHOLD) {
        requiredBrightness = BRIGHTNESS_MEDIUM;
        _currentStatus = "MEDIUM";
    }
    else {
        requiredBrightness = BRIGHTNESS_HIGH;
        _currentStatus = (lux > DARK_THRESHOLD) ? "LOW" : "DARK";
    }

    // Check for sensor data stabilization
    if (requiredBrightness != _lastReadTarget) {
        _lastReadTarget = requiredBrightness;
        _stableReadCount = 1;
    }
    else {
        _stableReadCount++;
        if (_stableReadCount >= STABLE_READS_NEEDED) {
            _targetBrightness = requiredBrightness;
        }
    }

    // Smooth dimming handling engine with adaptive speed for strong changes.
    if (_currentBrightness != _targetBrightness) {
        int step = chooseDimmingStep(_currentBrightness, _targetBrightness);
        if (_currentBrightness < _targetBrightness) {
            _currentBrightness += step;
            if (_currentBrightness > _targetBrightness) {
                _currentBrightness = _targetBrightness;
            }
        }
        else {
            _currentBrightness -= step;
            if (_currentBrightness < _targetBrightness) {
                _currentBrightness = _targetBrightness;
            }
        }
        ledcWrite(LEDC_CHANNEL, mapOutputDuty(_currentBrightness));
    }
}

float GrowLight::getLux() {
    return _lightMeter.readLightLevel();
}

int GrowLight::getCurrentBrightness() {
    return _currentBrightness;
}

String GrowLight::getLightStatus() {
    return _currentStatus;
}