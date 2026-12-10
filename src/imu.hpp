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
 * Überblick: Schmale Schnittstelle zum BMI270-Herstellertreiber in lib/bmi270.
 * Erst imu_update() aufrufen, danach einzelne Achsen lesen.
 * Beschleunigungen werden hier auf die Erdbeschleunigung normiert (Einheit g); Gyroskopwerte werden in rad/s umgerechnet.
 */


#ifndef IMU_HPP
#define IMU_HPP

#include <Arduino.h>
#include "common.h"
#include "bmi2.h"

#define DPS20002RAD 34.90658504
#define DPS10002RAD 17.4532925199

// SPI und BMI270 initialisieren sowie Beschleunigungssensor und Gyroskop einschalten. Ein
// Initialisierungsfehler hält den weiteren Start an.
void imu_init(void);
// Eigenständige, endlose Sensordiagnose mit serieller Ausgabe; nicht Bestandteil des normalen Flugablaufs.
void imu_test(void);
// Alle IMU-Achsen gemeinsam aus dem Sensor in den Messpuffer imu_data einlesen.
void imu_update(void);
// Beschleunigung der X-Sensorachse aus dem Messpuffer liefern, normiert auf g.
float imu_get_acc_x(void);
// Beschleunigung der Y-Sensorachse aus dem Messpuffer liefern, normiert auf g.
float imu_get_acc_y(void);
// Beschleunigung der Z-Sensorachse aus dem Messpuffer liefern, normiert auf g.
float imu_get_acc_z(void);
// Winkelgeschwindigkeit der X-Sensorachse aus dem Messpuffer in rad/s liefern.
float imu_get_gyro_x(void);
// Winkelgeschwindigkeit der Y-Sensorachse aus dem Messpuffer in rad/s liefern.
float imu_get_gyro_y(void);
// Winkelgeschwindigkeit der Z-Sensorachse aus dem Messpuffer in rad/s liefern.
float imu_get_gyro_z(void);

#endif