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

#ifndef BUZZER_H
#define BUZZER_H

#define NOTE_D1 294
#define NOTE_D2 330
#define NOTE_D3 350
#define NOTE_D4 393
#define NOTE_D5 441
#define NOTE_D6 495
#define NOTE_D7 556

// Separaten PWM-Kanal für den Summer mit dem vorgesehenen GPIO verbinden.
void setup_pwm_buzzer(void);
// Kurzen Standard-Signalton ausgeben.
void beep(void);
// Die Folge der Starttöne nacheinander ausgeben.
void start_tone(void);
// Ton mit frequency in Hertz erzeugen und duration_ms Millisekunden auf sein Ende warten.
void buzzer_sound(uint32_t frequency, uint32_t duration_ms);

#endif
