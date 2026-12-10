/*
 * MIT License
 *
 * Copyright (c) 2024 Kouhei Ito
 * Copyright (c) 2024 M5Stack
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*
 * Überblick: Statusanzeige mit zwei RGB-LEDs auf der Drohnenplatine und einer LED am StampS3.
 * Die Hilfsfunktionen ändern zunächst nur den Farbpuffer; erst led_show() überträgt ihn.
 * led_drive() entscheidet abhängig vom Betriebszustand und der Unterspannung über die Anzeige.
 */


#ifndef LED_HPP
#define LED_HPP

#include <FastLED.h>
#include <stdint.h>

#define WHITE         0xffffff
#define BLUE          0x0000ff
#define RED           0xff0000
#define YELLOW        0xffff00
#define GREEN         0x00ff00
#define PERPLE        0xff00ff
#define POWEROFFCOLOR 0x18EBF9
#define FLIPCOLOR     0xFF9933

#define PIN_LED_ONBORD 39
#define PIN_LED_ESP    21
#define NUM_LEDS       1

extern uint32_t Led_color;

// FastLED-Puffer für zwei Platinen-LEDs und die Stamp-LED registrieren.
void led_init(void);
// Alle aktuell vorbereiteten LED-Farben gemeinsam an die Hardware übertragen.
void led_show(void);
// Statusfarben abhängig von Betriebszustand, Regelmodus und Unterspannung wählen und ausgeben.
void led_drive(void);
// Farbe der ersten Platinen-LED im Puffer setzen; state = 0 schaltet sie aus.
void onboard_led1(CRGB p, uint8_t state);
// Farbe der zweiten Platinen-LED im Puffer setzen; state = 0 schaltet sie aus.
void onboard_led2(CRGB p, uint8_t state);
// Farbe der Stamp-LED im Puffer setzen; die tatsächliche Ausgabe erfolgt erst über led_show().
void esp_led(CRGB p, uint8_t state);

#endif