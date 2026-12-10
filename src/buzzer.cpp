/*
 * SPDX-FileCopyrightText: 2024 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * Überblick: Tonausgabe über einen eigenen PWM-Kanal an GPIO 40.
 * Frequenzen sind in Hertz, Dauern in Millisekunden angegeben.
 * Die Tonausgabe wartet auf das Ende des Tons und ist daher nicht für zeitkritische Aufrufe im Regelzyklus gedacht.
 */

#include "Arduino.h"
#include <driver/ledc.h>
#include "buzzer.h"

const int buzzerPin = 40;
const int channel   = 5;

// Separaten PWM-Kanal für den Summer mit dem vorgesehenen GPIO verbinden.
void setup_pwm_buzzer(void) {
    ledcSetup(channel, 4000, 8);        // PWM-Kanal konfigurieren: hier 4000 Hz mit 8 Bit Auflösung.
    ledcAttachPin(buzzerPin, channel);  // Den PWM-Kanal mit dem GPIO des Summers verbinden.
}

// Ton mit frequency in Hertz erzeugen und duration_ms Millisekunden auf sein Ende warten.
void buzzer_sound(uint32_t frequency, uint32_t duration_ms) {
    ledcWriteTone(channel, frequency);
    ledcWrite(channel, 127);

    vTaskDelay(duration_ms / portTICK_PERIOD_MS);

    ledcWriteTone(channel, 0);
    digitalWrite(channel, 0);
}

// Kurzen Standard-Signalton ausgeben.
void beep(void) {
    buzzer_sound(4000, 100);
}

// Die Folge der Starttöne nacheinander ausgeben.
void start_tone(void) {
    buzzer_sound(NOTE_D1, 200);
    buzzer_sound(NOTE_D5, 200);
    buzzer_sound(NOTE_D3, 200);
    buzzer_sound(NOTE_D4, 200);
}