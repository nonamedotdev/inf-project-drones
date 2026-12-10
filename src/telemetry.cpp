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


#include "telemetry.hpp"

#include "rc.hpp"
#include "led.hpp"
#include "sensor.hpp"
#include "flight_control.hpp"

uint8_t Telem_mode     = 0;
uint8_t Telem_cnt      = 0;
const uint8_t MAXINDEX = 120;
const uint8_t MININDEX = 30;

void telemetry_sequence(void);
void telemetry_sequence_fast(void);
void make_telemetry_header_data(uint8_t* senddata);
void make_telemetry_data(uint8_t* senddata);
void make_telemetry_data_fast(uint8_t* senddata);
void data2log(uint8_t* data_list, float add_data, uint8_t index);
void float2byte(float x, uint8_t* dst);
void append_data(uint8_t* data, uint8_t* newdata, uint8_t index, uint8_t len);
void data_set(uint8_t* datalist, float value, uint8_t* index);
void data_set_uint32(uint8_t* datalist, uint32_t value, uint8_t* index);
void data_set_uint16(uint8_t* datalist, uint16_t value, uint8_t* index);
void data_set_uint8(uint8_t* datalist, uint8_t value, uint8_t* index);

// Normalen Telemetriezyklus ausführen: zuerst Parameter, danach Messwerte in jedem zehnten Aufruf.
void telemetry(void) {
    uint8_t senddata[MAXINDEX];

    if (Telem_mode == 0) {
        // Kopfdatensatz mit den Reglerparametern vorbereiten.
        Telem_mode = 1;
        make_telemetry_header_data(senddata);

        // Den vorbereiteten Datensatz über ESP-NOW senden.
        telemetry_send(senddata, sizeof(senddata));
    } else if (Mode > AVERAGE_MODE) {
        const uint8_t N = 10;
        // Nur in jedem N-ten Aufruf senden, um die Funklast zu begrenzen.
        if (Telem_cnt == 0) telemetry_sequence();
        Telem_cnt++;
        if (Telem_cnt > N - 1) Telem_cnt = 0;
        // Deaktivierter Diagnose- oder Alternativcode: telemetry_sequence();
    }
}

// Vollständigen Messdatensatz übertragen und das Sendeergebnis über die Stamp-LED anzeigen.
void telemetry_sequence(void) {
    uint8_t senddata[MAXINDEX];

    switch (Telem_mode) {
        case 1:
            make_telemetry_data(senddata);
            // Den vorbereiteten Datensatz über ESP-NOW senden.
            if (telemetry_send(senddata, sizeof(senddata)) == 1)
                esp_led(0x110000, 1);  // Rote Statusanzeige bei gemeldetem Übertragungsfehler.
            else
                esp_led(0x001100, 1);  // Grüne Statusanzeige bei erfolgreichem Übertragungsstatus.

            // Deaktivierter Diagnose- oder Alternativcode: Telem_mode = 2;
            break;
    }
}

// Parameterpaket mit Kennung 99/99 und den PID-Abstimmwerten erzeugen.
void make_telemetry_header_data(uint8_t* senddata) {
    float d_float;
    uint8_t d_int[4];
    uint8_t index = 0;

    index = 2;
    for (uint8_t i = 0; i < (MAXINDEX - 2) / 4; i++) {
        data2log(senddata, 0.0f, index);
        index = index + 4;
    }
    // Kennung des Telemetrie-Datensatzes in die ersten beiden Bytes schreiben.
    senddata[0] = 99;
    senddata[1] = 99;
    index       = 2;
    data_set(senddata, Roll_rate_kp, &index);
    data_set(senddata, Roll_rate_ti, &index);
    data_set(senddata, Roll_rate_td, &index);
    data_set(senddata, Roll_rate_eta, &index);
    data_set(senddata, Pitch_rate_kp, &index);
    data_set(senddata, Pitch_rate_ti, &index);
    data_set(senddata, Pitch_rate_td, &index);
    data_set(senddata, Pitch_rate_eta, &index);
    data_set(senddata, Yaw_rate_kp, &index);
    data_set(senddata, Yaw_rate_ti, &index);
    data_set(senddata, Yaw_rate_td, &index);
    data_set(senddata, Yaw_rate_eta, &index);
    data_set(senddata, Rall_angle_kp, &index);
    data_set(senddata, Rall_angle_ti, &index);
    data_set(senddata, Rall_angle_td, &index);
    data_set(senddata, Rall_angle_eta, &index);
    data_set(senddata, Pitch_angle_kp, &index);
    data_set(senddata, Pitch_angle_ti, &index);
    data_set(senddata, Pitch_angle_td, &index);
    data_set(senddata, Pitch_angle_eta, &index);
}

// Messpaket mit Kennung 88/88 und festgelegter Feldreihenfolge erzeugen.
void make_telemetry_data(uint8_t* senddata) {
    float d_float;
    uint8_t d_int[4];
    uint8_t index = 0;

    // Kennung des Telemetrie-Datensatzes in die ersten beiden Bytes schreiben.
    senddata[0] = 88;
    senddata[1] = 88;
    index       = 2;
    data_set(senddata, Elapsed_time, &index);                                   // Feld 1: Laufzeit.
    data_set(senddata, Interval_time, &index);                                  // Feld 2: Zeit zwischen zwei Regelzyklen.
    data_set(senddata, (Roll_angle - Roll_angle_offset) * 180 / PI, &index);    // Feld 3: Rollwinkel in Grad.
    data_set(senddata, (Pitch_angle - Pitch_angle_offset) * 180 / PI, &index);  // Feld 4: Nickwinkel in Grad.
    data_set(senddata, (Yaw_angle - Yaw_angle_offset) * 180 / PI, &index);      // Feld 5: Gierwinkel in Grad.
    data_set(senddata, (Roll_rate) * 180 / PI, &index);                         // Feld 6: Roll-Drehrate in Grad/s.
    data_set(senddata, (Pitch_rate) * 180 / PI, &index);                        // Feld 7: Nick-Drehrate in Grad/s.
    data_set(senddata, (Yaw_rate) * 180 / PI, &index);                          // Feld 8: Gier-Drehrate in Grad/s.
    data_set(senddata, Roll_angle_reference * 180 / PI, &index);                // Feld 9: Roll-Sollwinkel in Grad.
    // Deaktivierter Diagnose- oder Alternativcode: data_set(senddata, 0.5f * 180.0f *Roll_angle_command, index);
    data_set(senddata, Pitch_angle_reference * 180 / PI, &index);  // Feld 10: Nick-Sollwinkel in Grad.
    // Deaktivierter Diagnose- oder Alternativcode: data_set(senddata, 0.5 * 189.0f* Pitch_angle_command, index);
    data_set(senddata, Roll_rate_reference * 180 / PI, &index);    // Feld 11: Soll-Drehrate um die Rollachse in Grad/s.
    data_set(senddata, Pitch_rate_reference * 180 / PI, &index);   // Feld 12: Soll-Drehrate um die Nickachse in Grad/s.
    data_set(senddata, Yaw_rate_reference * 180 / PI, &index);     // Feld 13: Soll-Drehrate um die Gierachse in Grad/s.
    data_set(senddata, Thrust_command / BATTERY_VOLTAGE, &index);  // Feld 14: normierte Schubvorgabe.
    data_set(senddata, Voltage, &index);                           // Feld 15: Akkuspannung in Volt.
    data_set(senddata, Accel_x_raw, &index);                       // Feld 16: rohe Beschleunigung auf der X-Achse.
    data_set(senddata, Accel_y_raw, &index);                       // Feld 17: rohe Beschleunigung auf der Y-Achse.
    data_set(senddata, Accel_z_raw, &index);                       // Feld 18: rohe Beschleunigung auf der Z-Achse.
    data_set(senddata, Alt_velocity, &index);                      // Feld 19: geschätzte vertikale Geschwindigkeit in m/s.
    data_set(senddata, Z_dot_ref, &index);                         // Feld 20: Sollwert der vertikalen Geschwindigkeit in m/s.
    // Deaktivierter Diagnose- oder Alternativcode: data_set(senddata, FrontRight_motor_duty, index);
    data_set(senddata, FrontLeft_motor_duty, &index);  // Feld 21: PWM-Tastverhältnis des Motors vorn links.
    data_set(senddata, RearRight_motor_duty, &index);  // Feld 22: PWM-Tastverhältnis des Motors hinten rechts.
    // Deaktivierter Diagnose- oder Alternativcode: data_set(senddata, RearLeft_motor_duty, index);
    data_set(senddata, Alt_ref, &index);            // Feld 23: Sollhöhe in Metern.
    data_set(senddata, Altitude2, &index);          // Feld 24: vom Kalman-Filter geschätzte Höhe in Metern.
    data_set(senddata, Altitude, &index);           // Feld 25: geglättete Abstandsmessung in Metern.
    data_set(senddata, Az, &index);                 // Feld 26: gefilterte vertikale Beschleunigung.
    data_set(senddata, Az_bias, &index);            // Feld 27: geschätzter Beschleunigungsversatz.
    data_set_uint8(senddata, Alt_flag, &index);     // Feld 28.1: Status der Höhenregelung, ein Byte.
    data_set_uint8(senddata, Mode, &index);         // Feld 28.2: Flugmodus, ein Byte.
    data_set_uint16(senddata, RangeFront, &index);  // Feld 28.3–4: vorderer Abstandssensor, zwei Bytes in Millimetern.
}

// Alternative schnellere Telemetrie, die nur einen verkürzten Messdatensatz versendet.
void telemetry_fast(void) {
    uint8_t senddata[MAXINDEX];

    if (Telem_mode == 0) {
        // Kopfdatensatz mit den Reglerparametern vorbereiten.
        Telem_mode = 1;
        make_telemetry_header_data(senddata);

        // Den vorbereiteten Datensatz über ESP-NOW senden.
        telemetry_send(senddata, sizeof(senddata));
    }
    // Deaktivierter Diagnose- oder Alternativcode: else if(Mode > AVERAGE_MODE)
    //{
    // Deaktivierter Diagnose- oder Alternativcode: telemetry_sequence400();
    // }
    else if (Mode > AVERAGE_MODE) {
        const uint8_t N = 8;
        // Nur in jedem N-ten Aufruf senden, um die Funklast zu begrenzen.
        if (Telem_cnt == 0) telemetry_sequence_fast();
        Telem_cnt++;
        if (Telem_cnt > N - 1) Telem_cnt = 0;
        // Deaktivierter Diagnose- oder Alternativcode: telemetry_sequence();
    }
}

// Verkürzten Messdatensatz übertragen und das Sendeergebnis anzeigen.
void telemetry_sequence_fast(void) {
    uint8_t senddata[MAXINDEX];

    make_telemetry_data_fast(senddata);
    // Den vorbereiteten Datensatz über ESP-NOW senden.
    if (telemetry_send(senddata, MININDEX) == 1)
        esp_led(0x110000, 1);  // Rote Statusanzeige bei gemeldetem Übertragungsfehler.
    else
        esp_led(0x001100, 1);  // Grüne Statusanzeige bei erfolgreichem Übertragungsstatus.
}

// Zeit, Modus und Höheninformationen für das verkürzte Telemetrieformat zusammenstellen.
void make_telemetry_data_fast(uint8_t* senddata) {
    float d_float;
    uint8_t d_int[4];
    uint8_t index = 0;

    // Kennung des Telemetrie-Datensatzes in die ersten beiden Bytes schreiben.
    senddata[0] = 88;
    senddata[1] = 88;
    index       = 2;

    data_set(senddata, Elapsed_time, &index);  // Feld 1: Laufzeit.
    data_set(senddata, Mode, &index);          // Tatsächlich übertragener Wert: Flugmodus; die frühere Beschleunigungsbeschriftung war veraltet.
    data_set(senddata, Alt_flag, &index);      // Tatsächlich übertragener Wert: Höhenregelstatus; die frühere Beschleunigungsbeschriftung war veraltet.
    data_set(senddata, RawRange / 1000.0, &index);
    data_set(senddata, Altitude, &index);
    data_set(senddata, Altitude2, &index);
    data_set(senddata, Alt_ref, &index);
}

// Einen Float mit vier Bytes anfügen und den Schreibindex weiterschieben.
void data_set(uint8_t* datalist, float value, uint8_t* index) {
    data2log(datalist, value, *index);
    *index = *index + 4;
}

// Eine vorzeichenlose 32-Bit-Zahl anfügen und den Index um vier Bytes erhöhen.
void data_set_uint32(uint8_t* datalist, uint32_t value, uint8_t* index) {
    append_data(datalist, (uint8_t*)&value, *index, 4);
    *index = *index + 4;
}

// Eine vorzeichenlose 16-Bit-Zahl anfügen und den Index um zwei Bytes erhöhen.
void data_set_uint16(uint8_t* datalist, uint16_t value, uint8_t* index) {
    append_data(datalist, (uint8_t*)&value, *index, 2);
    *index = *index + 2;
}

// Ein Byte anfügen und den Index um eins erhöhen.
void data_set_uint8(uint8_t* datalist, uint8_t value, uint8_t* index) {
    append_data(datalist, (uint8_t*)&value, *index, 1);
    *index = *index + 1;
}

// Float in vier Speicherbytes zerlegen und in den Telemetriepuffer kopieren.
void data2log(uint8_t* data_list, float add_data, uint8_t index) {
    uint8_t d_int[4];
    float d_float = add_data;
    float2byte(d_float, d_int);
    append_data(data_list, d_int, index, 4);
}

// Die unveränderte Speicherrepräsentation eines Floats kopieren; Gegenstelle muss dasselbe Zahlenformat
// kennen.
void float2byte(float x, uint8_t* dst) {
    uint8_t* dummy;
    dummy  = (uint8_t*)&x;
    dst[0] = dummy[0];
    dst[1] = dummy[1];
    dst[2] = dummy[2];
    dst[3] = dummy[3];
}

// Eine feste Bytefolge an der angegebenen Position in den vorhandenen Sendepuffer kopieren.
void append_data(uint8_t* data, uint8_t* newdata, uint8_t index, uint8_t len) {
    for (uint8_t i = index; i < index + len; i++) {
        data[i] = newdata[i - index];
    }
}
