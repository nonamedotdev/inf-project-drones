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


#ifndef PID_HPP
#define PID_HPP

// Ein Regler pro geregelter Achse beziehungsweise Größe; jeder besitzt eigene Fehlerzustände.
class PID {
   private:
    // Verstärkung Kp, Integralzeit Ti, Vorhaltezeit Td und Filterfaktor eta.
    float m_kp;
    float m_ti;
    float m_td;
    float m_eta;
    float m_err, m_err2, m_err3;
    float m_h;

   public:
    // Gespeicherte Differential- und Integralanteile, noch vor der Multiplikation mit Kp.
    float m_differential;
    float m_integral;
    PID();
    // Zeitkonstanten in Sekunden; eta ist der dimensionslose Faktor des D-Filters.
    void set_parameter(float kp, float ti, float td, float eta, float h);
    // Alle gespeicherten Fehler- und Reglerzustände löschen.
    void reset(void);
    // Nur den Integralanteil löschen.
    void i_reset(void);
    // Parameter zur Diagnose ausgeben.
    void printGain(void);
    // Vorherigen Fehler für den nächsten Differentialschritt setzen.
    void set_error(float err);
    // Aktuellen Fehler mit dem tatsächlich vergangenen Zeitschritt auswerten.
    float update(float err, float h);
};

// Tiefpass erster Ordnung: verrauschte Mess- oder Stellgrößen zeitlich glätten.
class Filter {
   private:
    float m_state;
    float m_T;
    float m_h;

   public:
    float m_out;
    Filter();
    // T: Filterzeitkonstante, h: anfängliche Abtastzeit; beide in Sekunden.
    void set_parameter(float T, float h);
    // Internen Filterzustand löschen.
    void reset(void);
    // Neuen Eingang u mit dem Zeitschritt h übernehmen und den geglätteten Ausgang liefern.
    float update(float u, float h);
};

#endif
