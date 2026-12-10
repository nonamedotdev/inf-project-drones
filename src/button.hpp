/*
 * SPDX-FileCopyrightText: 2024 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * Überblick: Hardwaretaster an GPIO 0.
 * OneButton fragt ihn in einer eigenen FreeRTOS-Task ab.
 * Ein registrierter Klick löst einen Signalton und einen Neustart aus; dieser Taster ist nicht die Start-Schaltfläche im PC-Programm.
 */

#ifndef BUTTON_HPP
#define BUTTON_HPP

// Klickbehandlung registrieren und eine eigene Task zur Tasterabfrage anlegen.
bool init_button(void);

#endif