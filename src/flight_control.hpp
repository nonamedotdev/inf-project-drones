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
 * Überblick: Zentrale Flugsteuerung: Sensoren auswerten, Betriebszustand wählen, Steuereingaben umsetzen und Motorwerte berechnen.
 * Die äußere Winkelregelung liefert Soll-Drehraten an die innere Drehratenregelung.
 * Höhenregelung, Start, Landung und Roll-Flip verwenden dieselben Sensoren und Motoren.
 */


#ifndef CONTROL_HPP
#define CONTROL_HPP

// Deaktivierter Diagnose- oder Alternativcode: #include <Arduino.h>
#include <stdint.h>
#include <math.h>
#include <FastLED.h>
#include <vl53lx_platform.h>

#define BATTERY_VOLTAGE (3.7)
#define PIN_BUTTON      0
// Anzahl der Stillstandsmessungen zur Kalibrierung, bevor der Parkmodus freigegeben wird.
#define AVERAGENUM      800

// Hauptzustände der Drohne. Mode wird in der Flugschleife ausgewertet; die Zahlen
// müssen mit den Moduskennungen im PC-Protokoll übereinstimmen.
#define INIT_MODE         0
#define AVERAGE_MODE      1
#define FLIGHT_MODE       2
#define PARKING_MODE      3
#define LOG_MODE          4
#define AUTO_LANDING_MODE 5
#define FLIP_MODE         6

// Unterspannungsgrenze in Volt und Zählergrenze für die anhaltende Warnanzeige.
#define POWER_LIMIT         3.34
#define UNDER_VOLTAGE_COUNT 100

#define ANGLECONTROL 0
#define RATECONTROL  1

// Höhenmodus: AUTO_ALT verändert über THROTTLE die Sollhöhe statt des direkten Schubs.
#define AUTO_ALT   4
#define MANUAL_ALT 5

// Höhen in Metern: Schutzschwelle sowie untere und obere Grenze der Sollhöhe.
#define ALT_LIMIT   (2.0)
#define ALT_REF_MIN (0.05)
#define ALT_REF_MAX (1.8)

#define RNAGE0FLAG_MAX (20)

// Form der nichtlinearen Joystick-Kennlinie für den Drehratenmodus.
#define RATE_RATE (70.0f)
#define RATE_MAX  (1600.0f)
#define RATE_EXPO (0.5f)

// Deklarationen der von anderen Modulen verwendeten Funktionen.
// Initialisierungsreihenfolge: LEDs, Diagnose, Motor-PWM, Sensoren, Regler, Steuerquelle und Timer.
void init_copter(void);
// Ein Regelzyklus: Eingänge lesen, Zustand auswerten und passende Regelung ausführen. Ein Zyklus ist auf 2,5
// ms ausgelegt; ein verpasster Timerimpuls wird nicht als zusätzlicher Zyklus nachgeholt.
void loop_400Hz(void);
// Normiertes Tastverhältnis in einen 8-Bit-PWM-Wert für den Motor vorn rechts umrechnen.
void set_duty_fr(float duty);
// Normiertes Tastverhältnis in einen 8-Bit-PWM-Wert für den Motor vorn links umrechnen.
void set_duty_fl(float duty);
// Normiertes Tastverhältnis in einen 8-Bit-PWM-Wert für den Motor hinten rechts umrechnen.
void set_duty_rr(float duty);
// Normiertes Tastverhältnis in einen 8-Bit-PWM-Wert für den Motor hinten links umrechnen.
void set_duty_rl(float duty);

// Gemeinsam verwendete Zustandsvariablen der Flugsteuerung.
extern volatile uint8_t Mode;
extern volatile uint8_t Loop_flag;
extern float Control_period;
extern volatile float Elapsed_time;

// Parameter der PID-Regler.
// PID-Parameter der Drehratenregelung für Roll, Nick und Gier.
extern const float Roll_rate_kp;
extern const float Roll_rate_ti;
extern const float Roll_rate_td;
extern const float Roll_rate_eta;

extern const float Pitch_rate_kp;
extern const float Pitch_rate_ti;
extern const float Pitch_rate_td;
extern const float Pitch_rate_eta;

extern const float Yaw_rate_kp;
extern const float Yaw_rate_ti;
extern const float Yaw_rate_td;
extern const float Yaw_rate_eta;

// PID-Parameter der Winkelregelung für Roll und Nick.
extern const float Rall_angle_kp;
extern const float Rall_angle_ti;
extern const float Rall_angle_td;
extern const float Rall_angle_eta;

extern const float Pitch_angle_kp;
extern const float Pitch_angle_ti;
extern const float Pitch_angle_td;
extern const float Pitch_angle_eta;

// PID-Parameter der Höhen- und Vertikalgeschwindigkeitsregelung.
extern const float alt_kp;
extern const float alt_ti;
extern const float alt_td;
extern const float alt_eta;
extern const float alt_period;

extern volatile float Interval_time;

// Versätze und Mittelpunkte zur Zentrierung der Steuerung.
extern volatile float Roll_angle_offset, Pitch_angle_offset, Yaw_angle_offset;
extern volatile float Elevator_center, Aileron_center, Rudder_center;

// Sollwerte der Flugregelung.
// Sollwerte für die PID-Regler.
// Gewünschte Winkelgeschwindigkeiten in rad/s.
// Soll-Drehraten für Roll, Nick und Gier.
extern volatile float Roll_rate_reference, Pitch_rate_reference, Yaw_rate_reference;
// Gewünschte Lagewinkel in Radiant.
// Sollwinkel für die Stabilisierung.
extern volatile float Roll_angle_reference, Pitch_angle_reference, Yaw_angle_reference;
// Aus den Eingaben abgeleitete Steuergrößen.
// Steuervorgaben der Flugregelung.
// Vorgabe für den Gesamtschub.
// Gas- beziehungsweise Schubvorgabe.
extern volatile float Thrust_command;
// Ausgangsgrößen der Drehratenregler.
// Drehmomentanteile für die Motormischung.
extern volatile float Roll_rate_command, Pitch_rate_command, Yaw_rate_command;
// Aus den Steuerkanälen abgeleitete Winkelvorgaben.
// Normierte Winkelvorgaben vor der Umrechnung in Sollwinkel.
extern volatile float Roll_angle_command, Pitch_angle_command, Yaw_angle_command;
// Sollhöhe in Metern.
extern volatile float Alt_ref;
// PWM-Tastverhältnisse der Motoren, normiert auf 0 bis 1.
extern volatile float FrontRight_motor_duty;
extern volatile float FrontLeft_motor_duty;
extern volatile float RearRight_motor_duty;
extern volatile float RearLeft_motor_duty;
// Sollwert der vertikalen Geschwindigkeit in m/s.
extern float Z_dot_ref;

extern uint8_t Control_mode;
extern uint8_t Flip_flag;
extern uint8_t Alt_flag;
extern uint8_t Throttle_control_mode;

extern uint8_t ahrs_reset_flag;
extern uint8_t last_ahrs_reset_flag;
#endif
