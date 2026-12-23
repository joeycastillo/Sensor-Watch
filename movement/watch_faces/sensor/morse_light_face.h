/* MIT License. Copyright (c) 2026 Gavin Phratsachack. */
#ifndef MORSE_LIGHT_FACE_H_
#define MORSE_LIGHT_FACE_H_

#include "movement.h"

/*
 * Morse Light Face (Sensor Watch Pro)
 *
 * Decodes visible/IR light pulses through the Pro phototransistor into
 * letters and digits on the LCD. Sampling runs at 64 Hz while this face
 * is active. The first second calibrates ambient light; after that, a
 * strong deviation in either ADC direction is treated as a pulse, so the
 * face does not depend on guessing the phototransistor polarity.
 *
 * Timing, tuned for hand-signaled flashlight Morse:
 *   pulse < 300 ms       dot
 *   pulse >= 300 ms      dash
 *   gap >= 450 ms        end of character
 *   gap >= 1100 ms       word space
 *
 * Controls:
 *   Alarm          toggle raw ADC readout (for calibration/debugging)
 *   Alarm hold     recalibrate ambient baseline
 *   Light          clear decoded text
 *   Mode           next face (default Movement behavior)
 *
 * Display: current dot/dash pattern on the top row, last six decoded
 * characters on the main row. SIGNAL indicator is on while light is
 * detected.
 */

#define MORSE_LIGHT_TEXT_LEN 32
#define MORSE_LIGHT_MAX_ELEMENTS 7

typedef struct {
    char text[MORSE_LIGHT_TEXT_LEN + 1];
    char elements[MORSE_LIGHT_MAX_ELEMENTS + 1];
    uint8_t element_count;
    uint16_t baseline;
    uint16_t raw;
    uint16_t pulse_ticks;
    uint16_t gap_ticks;
    uint8_t calibration_ticks;
    int8_t polarity; /* 0 unknown, +1 rises with light, -1 falls */
    bool light_on;
    bool show_raw;
    bool space_pending;
} morse_light_state_t;

void morse_light_face_setup(movement_settings_t *settings, uint8_t watch_face_index, void **context_ptr);
void morse_light_face_activate(movement_settings_t *settings, void *context);
bool morse_light_face_loop(movement_event_t event, movement_settings_t *settings, void *context);
void morse_light_face_resign(movement_settings_t *settings, void *context);

#define morse_light_face ((const watch_face_t){ \
    morse_light_face_setup, \
    morse_light_face_activate, \
    morse_light_face_loop, \
    morse_light_face_resign, \
    NULL, \
})

#endif
