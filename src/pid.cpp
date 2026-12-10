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
 * Überblick: Mathematische Hilfsbausteine: PID kombiniert aktuellen Fehler, aufgesammelten Fehler und gefilterte Fehleränderung.
 * Filter ist ein Tiefpass erster Ordnung zur Glättung.
 * Zeitparameter und übergebene Zeitschritte sind in Sekunden angegeben.
 */


#include <Arduino.h>
#include "pid.hpp"

// Reglerzustand und anfängliche Parameter setzen; die eigentliche Flugabstimmung erfolgt in control_init().
PID::PID() {
    m_kp           = 1.0e-8f;
    m_ti           = 1.0e8f;
    m_td           = 0.0f;
    m_eta          = 0.01;
    m_integral     = 0.0f;
    m_differential = 0.0f;
    m_err          = 0.0f;
    m_h            = 0.01f;
}

// kp: Verstärkung, ti: Integralzeit, td: Vorhaltezeit, eta: D-Filterfaktor, h: Regelperiode.
void PID::set_parameter(float kp, float ti, float td, float eta, float h) {
    m_kp  = kp;
    m_ti  = ti;
    m_td  = td;
    m_eta = eta;
    m_h   = h;
}

// Gespeicherte Fehler sowie Integral- und Differentialanteil löschen.
void PID::reset(void) {
    m_integral     = 0.0f;
    m_differential = 0.0f;
    m_err          = 0.0f;
    m_err2         = 0.0f;
    m_err3         = 0.0f;
}

// Nur den Integralanteil löschen, ohne die restlichen Reglerzustände zu verändern.
void PID::i_reset(void) {
    m_integral = 0.0f;
}
// Aktuelle Reglerparameter zur Diagnose über die serielle Schnittstelle ausgeben.
void PID::printGain(void) {
    Serial.printf("#Kp:%8.4f Ti:%8.4f Td:%8.4f Eta:%8.4f h:%8.4f\r\n", m_kp, m_ti, m_td, m_eta, m_h);
}

// Vorherigen Fehler vorgeben, etwa um beim Aktivieren einen Differentialsprung zu vermeiden.
void PID::set_error(float err) {
    m_err = err;
}

// Aus dem aktuellen Regelfehler err und Zeitschritt h die neue Stellgröße berechnen. Der Integralzustand wird
// auf einen endlichen Bereich begrenzt.
float PID::update(float err, float h) {
    float d;
    m_h = h;

    // Integralanteil mit der Trapezregel über dem aktuellen und vorherigen Fehler fortschreiben.
    m_integral = m_integral + m_h * (err + m_err) / 2 / m_ti;
    if (m_integral > 30000.0f) m_integral = 30000.0f;
    if (m_integral < -30000.0f) m_integral = -30000.0f;
    // Gefilterter Differentialanteil: auf Fehleränderungen reagieren und Messrauschen begrenzen.
    m_differential = (2 * m_eta * m_td - m_h) * m_differential / (2 * m_eta * m_td + m_h) +
                     2 * m_td * (err - m_err) / (2 * m_eta * m_td + m_h);
    m_err = err;
    return m_kp * (err + m_integral + m_differential);
}

// Tiefpass mit Anfangswert null und einer Zeitkonstante von 2,5 ms anlegen.
Filter::Filter() {
    m_state = 0.0f;
    m_T     = 0.0025f;
    m_h     = 0.0025f;
}

// Gespeicherten Tiefpasszustand auf null setzen.
void Filter::reset(void) {
    m_state = 0.0f;
}

// Zeitkonstante T und anfängliche Abtastzeit h setzen; größere T glätten stärker.
void Filter::set_parameter(float T, float h) {
    m_T = T;
    m_h = h;
}

// Eingang u mit dem vorherigen Zustand gewichten; Rückgabe ist der geglättete Wert.
float Filter::update(float u, float h) {
    m_h     = h;
    m_state = m_state * m_T / (m_T + m_h) + u * m_h / (m_T + m_h);
    m_out   = m_state;
    return m_out;
}
