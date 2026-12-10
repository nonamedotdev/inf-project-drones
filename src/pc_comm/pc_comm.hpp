/*
 * Überblick: PC-Anbindung der Firmware.
 * Netzwerk-Task und Flugregelung kommunizieren über feste Warteschlangen.
 * Nur die Flugschleife darf Stick[] und den Flugmodus verändern; dadurch laufen keine wartenden Netzwerkoperationen im 400-Hz-Regelpfad.
 */
#pragma once

#ifndef STAMPFLY_PC_CONTROL
#define STAMPFLY_PC_CONTROL 0
#endif

// Warteschlangen und WLAN-Zugangspunkt anlegen, dann die Netzwerk-Task starten. Rückgabe false bedeutet:
// Steuerung konnte nicht vollständig vorbereitet werden.
bool pc_comm_init();
// Timeout prüfen und höchstens vier wartende Nachrichten übernehmen. Antworten enthalten einen konsistenten
// Schnappschuss aus derselben Flugschleife.
void pc_comm_update();
// Den von der Flugschleife verwalteten Verbindungszustand abfragen.
bool pc_comm_connected();
// Startanforderung einmalig entnehmen und danach löschen; keine automatische Wiederholung.
bool pc_comm_takeoff_requested();
// Flip-Anforderung einmalig entnehmen und danach löschen; die originale Manöversequenz läuft in
// flight_control.cpp.
bool pc_comm_flip_requested();
