/* MIT License. Copyright (c) 2026 Gavin Phratsachack. */
#include <stdlib.h>
#include <string.h>
#include "morse_light_face.h"

#define TICK_HZ 64
#define CALIBRATION_TICKS TICK_HZ
#define DOT_MAX_TICKS 19          /* < ~300 ms */
#define CHAR_GAP_TICKS 29         /* >= ~450 ms */
#define WORD_GAP_TICKS 70         /* >= ~1100 ms */
#define MIN_PULSE_TICKS 3         /* ignore < ~47 ms glints */
#define ON_DELTA 2500             /* ADC counts from baseline */
#define OFF_DELTA 1200            /* hysteresis */

typedef struct { const char *code; char ch; } morse_entry_t;
static const morse_entry_t morse_table[] = {
    {".-", 'A'}, {"-...", 'B'}, {"-.-.", 'C'}, {"-..", 'D'}, {".", 'E'},
    {"..-.", 'F'}, {"--.", 'G'}, {"....", 'H'}, {"..", 'I'}, {".---", 'J'},
    {"-.-", 'K'}, {".-..", 'L'}, {"--", 'M'}, {"-.", 'N'}, {"---", 'O'},
    {".--.", 'P'}, {"--.-", 'Q'}, {".-.", 'R'}, {"...", 'S'}, {"-", 'T'},
    {"..-", 'U'}, {"...-", 'V'}, {".--", 'W'}, {"-..-", 'X'}, {"-.--", 'Y'},
    {"--..", 'Z'},
    {"-----", '0'}, {".----", '1'}, {"..---", '2'}, {"...--", '3'},
    {"....-", '4'}, {".....", '5'}, {"-....", '6'}, {"--...", '7'},
    {"---..", '8'}, {"----.", '9'},
    {".-.-.-", '.'}, {"--..--", ','}, {"..--..", '?'}, {"-..-.", '/'},
    {"-...-", '='}, {".-.-.", '+'}, {"-....-", '-'},
};

static char decode_elements(const char *elements) {
    for (size_t i = 0; i < sizeof(morse_table) / sizeof(morse_table[0]); i++) {
        if (strcmp(elements, morse_table[i].code) == 0) return morse_table[i].ch;
    }
    return '?';
}

static void append_char(morse_light_state_t *state, char ch) {
    size_t len = strlen(state->text);
    if (len >= MORSE_LIGHT_TEXT_LEN) {
        memmove(state->text, state->text + 1, MORSE_LIGHT_TEXT_LEN - 1);
        len = MORSE_LIGHT_TEXT_LEN - 1;
    }
    state->text[len] = ch;
    state->text[len + 1] = '\0';
}

static void finish_character(morse_light_state_t *state) {
    if (state->element_count == 0) return;
    if (state->space_pending && state->text[0] != '\0') append_char(state, ' ');
    state->space_pending = false;
    append_char(state, decode_elements(state->elements));
    state->element_count = 0;
    state->elements[0] = '\0';
}

static void update_display(morse_light_state_t *state) {
    char buf[11];
    watch_clear_all_indicators();
    if (state->light_on) watch_set_indicator(WATCH_INDICATOR_SIGNAL);

    if (state->calibration_ticks > 0) {
        watch_display_string("CAL       ", 0);
        return;
    }
    if (state->show_raw) {
        sprintf(buf, "IR%2s%6u", state->light_on ? "ON" : "  ", state->raw);
        watch_display_string(buf, 0);
        return;
    }
    /* Top row: current pattern. Main row: last six decoded chars. */
    sprintf(buf, "%.4s      ", state->elements);
    watch_display_string(buf, 0);
    size_t len = strlen(state->text);
    const char *tail = len > 6 ? state->text + len - 6 : state->text;
    sprintf(buf, "    %.6s", tail);
    watch_display_string(buf, 0);
}

static void recalibrate(morse_light_state_t *state) {
    state->calibration_ticks = CALIBRATION_TICKS;
    state->baseline = state->raw;
    state->polarity = 0;
    state->light_on = false;
    state->pulse_ticks = 0;
    state->gap_ticks = 0;
}

void morse_light_face_setup(movement_settings_t *settings, uint8_t watch_face_index, void **context_ptr) {
    (void)settings; (void)watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(morse_light_state_t));
        memset(*context_ptr, 0, sizeof(morse_light_state_t));
    }
}

void morse_light_face_activate(movement_settings_t *settings, void *context) {
    (void)settings;
    morse_light_state_t *state = (morse_light_state_t *)context;
#if defined(IRSENSE) && defined(IR_ENABLE)
    watch_enable_digital_output(IR_ENABLE);
    watch_set_pin_level(IR_ENABLE, true);
    watch_enable_adc();
    watch_set_analog_num_samples(4);
    watch_enable_analog_input(IRSENSE);
    state->raw = watch_get_analog_pin_level(IRSENSE);
#else
    state->raw = 0;
#endif
    recalibrate(state);
    movement_request_tick_frequency(TICK_HZ);
    update_display(state);
}

bool morse_light_face_loop(movement_event_t event, movement_settings_t *settings, void *context) {
    morse_light_state_t *state = (morse_light_state_t *)context;
    switch (event.event_type) {
        case EVENT_ACTIVATE:
            update_display(state);
            break;
        case EVENT_TICK: {
#if defined(IRSENSE)
            state->raw = watch_get_analog_pin_level(IRSENSE);
#endif
            if (state->calibration_ticks > 0) {
                /* Running average of ambient light for one second. */
                state->baseline = (uint16_t)(((uint32_t)state->baseline * 7 + state->raw) / 8);
                state->calibration_ticks--;
                if (state->calibration_ticks == 0) update_display(state);
                break;
            }
            int32_t delta = (int32_t)state->raw - (int32_t)state->baseline;
            bool on = state->light_on;
            if (!state->light_on) {
                if (delta > ON_DELTA || delta < -ON_DELTA) {
                    on = true;
                    if (state->polarity == 0) state->polarity = delta > 0 ? 1 : -1;
                } else {
                    /* Slow ambient tracking while dark. */
                    state->baseline = (uint16_t)(((uint32_t)state->baseline * 63 + state->raw) / 64);
                }
            } else {
                int32_t signed_delta = state->polarity >= 0 ? delta : -delta;
                if (signed_delta < OFF_DELTA) on = false;
            }

            if (on && !state->light_on) {
                state->pulse_ticks = 0;
                state->gap_ticks = 0;
            } else if (!on && state->light_on) {
                if (state->pulse_ticks >= MIN_PULSE_TICKS &&
                    state->element_count < MORSE_LIGHT_MAX_ELEMENTS) {
                    state->elements[state->element_count++] =
                        state->pulse_ticks <= DOT_MAX_TICKS ? '.' : '-';
                    state->elements[state->element_count] = '\0';
                }
                state->gap_ticks = 0;
                update_display(state);
            }
            state->light_on = on;

            if (state->light_on) {
                if (state->pulse_ticks < 0xFFFF) state->pulse_ticks++;
                if (state->show_raw) update_display(state);
            } else if (state->element_count > 0 || (state->text[0] != '\0' && !state->space_pending)) {
                state->gap_ticks++;
                if (state->element_count > 0 && state->gap_ticks == CHAR_GAP_TICKS) {
                    finish_character(state);
                    update_display(state);
                } else if (state->gap_ticks == WORD_GAP_TICKS) {
                    state->space_pending = true;
                }
            } else if (state->show_raw) {
                update_display(state);
            }
            break;
        }
        case EVENT_ALARM_BUTTON_UP:
            state->show_raw = !state->show_raw;
            update_display(state);
            break;
        case EVENT_ALARM_LONG_PRESS:
            recalibrate(state);
            update_display(state);
            break;
        case EVENT_LIGHT_BUTTON_UP:
            state->text[0] = '\0';
            state->elements[0] = '\0';
            state->element_count = 0;
            state->space_pending = false;
            update_display(state);
            break;
        case EVENT_LIGHT_BUTTON_DOWN:
            break; /* keep backlight off, it would blind the sensor */
        case EVENT_TIMEOUT:
            break; /* stay listening */
        default:
            return movement_default_loop_handler(event, settings);
    }
    return true;
}

void morse_light_face_resign(movement_settings_t *settings, void *context) {
    (void)settings; (void)context;
    movement_request_tick_frequency(1);
#if defined(IRSENSE) && defined(IR_ENABLE)
    watch_disable_analog_input(IRSENSE);
    watch_disable_adc();
    watch_set_pin_level(IR_ENABLE, false);
    watch_disable_digital_output(IR_ENABLE);
#endif
}
