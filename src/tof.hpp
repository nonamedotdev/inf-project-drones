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
 * Überblick: Anbindung der beiden ToF-Abstandssensoren über den Treiber in lib/vl53l3c.
 * Beide Sensoren starten mit derselben Adresse; XSHUT erlaubt eine getrennte Initialisierung.
 * Entfernungen dieser Schnittstelle sind Millimeter, die Höhenregelung rechnet später in Meter um.
 */


#ifndef TOF_HPP
#define TOF_HPP

#include <stdint.h>
#include <vl53lx_api.h>
#include <vl53lx_platform.h>

#define INT_BOTTOM   6
#define XSHUT_BOTTOM 7
#define INT_FRONT    8
#define XSHUT_FRONT  9
#define USER_A       0

// Sensoren getrennt einschalten, Adressen zuweisen, Messmodi setzen und die Messung des unteren Sensors
// starten.
void tof_init(void);
// Gültige Objektdistanzen auswerten und den größten gültigen Abstand liefern. Ohne gefundenes Objekt bleibt
// der Rückgabewert null; anschließend die nächste Messung anstoßen.
int16_t tof_range_get(VL53LX_DEV dev);
// Begrenzte Diagnose mit 500 Abstandsmessungen und serieller Ausgabe; kein regulärer Flugpfad.
void tof_test_ranging(VL53LX_DEV dev);
// Unteren Abstandssensor lesen; Ergebnis ist ein Abstand in Millimetern.
int16_t tof_bottom_get_range();
// Vorderen Abstandssensor lesen; Ergebnis ist ein Abstand in Millimetern.
int16_t tof_front_get_range();

#endif