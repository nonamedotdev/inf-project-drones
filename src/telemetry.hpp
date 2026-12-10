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
 * Überblick: Ursprüngliche binäre ESP-NOW-Telemetrie des Joystick-Betriebs.
 * Kopfdatensätze übertragen Reglerparameter, Messdatensätze den Flugzustand.
 * Die PC-Variante ruft diese Ausgabe nicht auf, sondern liefert Statusantworten über pc_comm.
 */


#ifndef TELEMETRY_HPP
#define TELEMETRY_HPP

#include <stdint.h>

// Normalen Telemetriezyklus ausführen: zuerst Parameter, danach Messwerte in jedem zehnten Aufruf.
void telemetry(void);
// Alternative schnellere Telemetrie, die nur einen verkürzten Messdatensatz versendet.
void telemetry_fast(void);

#endif