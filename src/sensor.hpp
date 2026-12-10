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
 * Überblick: Sensorverarbeitung: BMI270 für Beschleunigung und Drehraten, ToF-Sensoren für Abstand und INA3221 für Akkuspannung.
 * Achsen werden in das Koordinatensystem der Drohne umgerechnet.
 * Lagewinkel werden in Radiant, Drehraten in rad/s und Höhen in Metern an die Flugregelung übergeben.
 */


#ifndef SENSOR_HPP
#define SENSOR_HPP

#include <Arduino.h>
#include "flight_control.hpp"
#include "pid.hpp"
#include <INA3221.h>
#include <MadgwickAHRS.h>
#include <common.h>
#include <stdint.h>
#include "alt_kalman.hpp"
#include <driver/spi_master.h>
#include "driver/gpio.h"
#include "sdkconfig.h"

#define SDA_PIN      (3)
#define SCL_PIN      (4)
#define PIN_NUM_MISO (43)
#define PIN_NUM_MOSI (14)
#define PIN_NUM_CLK  (44)
#define PIN_CS       (46)

typedef struct {
    spi_host_device_t host;  ///< Verwendeter SPI-Controller; vor spi_eeprom_init() setzen.
    gpio_num_t cs_io;        ///< GPIO für Chip Select; vor spi_eeprom_init() setzen.
    gpio_num_t miso_io;      ///< GPIO der MISO-Leitung; vor spi_eeprom_init() setzen.
    bool intr_used;  ///< Auswahl zwischen Abfragen und Unterbrechungen beim Warten auf Schreibende; vor
                     ///< spi_eeprom_init() setzen. Die Struktur stammt aus der vorhandenen SPI-Anbindung.
} eeprom_config_t;

typedef struct eeprom_context_t* eeprom_handle_t;

typedef struct {
    float q0;
    float q1;
    float q2;
    float q3;
} quat_t;

// Hilfsstruktur für einen Abstandswert mit zugehörigem Zähler.
typedef struct {
    uint16_t distance;
    uint16_t cnt;
} distance_t;

// Messwerte, gefilterte Zustände und Kalibrierversätze der Sensoren.
// Deaktivierter Diagnose- oder Alternativcode: extern volatile float Ax,Ay,Az,Wp,Wq,Wr,Mx,My,Mz,Mx0,My0,Mz0,Mx_ave,My_ave,Mz_ave;
extern volatile float Roll_angle, Pitch_angle, Yaw_angle;
// Lagewinkel oben in Radiant; Winkelgeschwindigkeiten unten in rad/s.
extern volatile float Roll_rate, Pitch_rate, Yaw_rate;
// Beschleunigungswerte bleiben in der von imu.cpp gelieferten Normierung auf g.
extern volatile float Accel_x_raw, Accel_y_raw, Accel_z_raw;
extern volatile float Accel_x, Accel_y, Accel_z;
extern volatile float Accel_z_d;
extern volatile int16_t RawRange;
extern volatile int16_t Range;
// Abstandspuffer in Millimetern; daraus abgeleitete Höhenwerte in Metern.
extern volatile float Altitude;
extern volatile float Altitude2;
extern volatile float Alt_velocity;
extern volatile uint8_t Alt_control_ok;
extern volatile float Voltage;
extern float Acc_norm;
extern quat_t Quat;
extern float Over_g, Over_rate;
extern uint8_t OverG_flag;
extern uint8_t Range0flag;
extern volatile uint8_t Under_voltage_flag;
extern volatile uint8_t ToF_bottom_data_ready_flag;
extern volatile float Az;
extern volatile float Az_bias;
extern Alt_kalman EstimatedAltitude;
extern volatile int16_t RawRangeFront;
extern volatile int16_t RangeFront;

// Bus, Abstandssensoren, IMU, Lageschätzung und Spannungsmessung vorbereiten; erste Abstandsmessungen
// abwarten.
void sensor_init(void);
// Messungen einlesen, Achsen und Versätze korrigieren, Lage/Höhe schätzen sowie Schutzmerker aktualisieren.
// Rückgabe ist die benötigte Ausführungszeit in Sekunden.
float sensor_read(void);
// Aufgesammelte Kalibrierversätze und den Kalibrierzähler löschen.
void sensor_reset_offset(void);
// Laufenden Mittelwert der Rohmessungen im Stillstand zur Versatzbestimmung aktualisieren.
void sensor_calc_offset_avarage(void);
// Zustand des Madgwick-Lageschätzers zurücksetzen.
void ahrs_reset(void);
// I2C-Adressen auf Wire1 abfragen und die Anzahl antwortender Geräte zurückgeben.
uint8_t scan_i2c(void);

#endif
