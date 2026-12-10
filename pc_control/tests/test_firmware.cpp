/*
 * Überblick: Hardwareunabhängiger C++-Test für das echte PC-Steuerprotokoll.
 * Prüft Paketformat, Sitzung, Reihenfolge, Zeitüberlauf sowie Start, Landung und Flip.
 * Läuft auf dem Rechner und wird nicht in die Drohnen-Firmware eingebaut.
 */
// Hardwareunabhängige Tests des echten Firmware-Parsers sowie der Sitzung und Verbindungsüberwachung.
#include "control_protocol.hpp"
#include <assert.h>
#include <stdio.h>

using namespace pc_control;
int main() {
    const uint8_t golden[] = {0x53,0x46,0x43,0x31,0x78,0x56,0x34,0x12,0x2a,0,0,0,0x88,0xff,0x5e,1,0xc8,0,0x38,0xff,1};
    Request r;
    assert(decode(golden, sizeof(golden), r));
    assert(r.session == 0x12345678 && r.sequence == 42 && r.yaw == -120 && r.pitch == -200 && r.lift == 350);
    assert(!decode(golden, 3, r));
    uint8_t bad[REQUEST_SIZE]; memcpy(bad, golden, sizeof(bad));
    bad[12] = 0xff; bad[13] = 0x7f;
    assert(!decode(bad, sizeof(bad), r));
    memcpy(bad, golden, sizeof(bad)); bad[20] = 6;
    assert(decode(bad, sizeof(bad), r) && r.action == Action::Flip);
    bad[20] = 7;
    assert(!decode(bad, sizeof(bad), r));
    Reply reply; reply.session = 0x12345678; reply.sequence = 42; reply.mode = PARKED;
    reply.yaw = -120; reply.lift = 350; reply.roll = 200; reply.pitch = -200;
    reply.battery_mv = 3850; reply.altitude_mm = 500;
    uint8_t output[REPLY_SIZE]; encode(reply, output);
    assert(memcmp(output, "SFA1", 4) == 0 && read32(output + 4) == reply.session);
    assert(read16(output + 14) == -120 && read16(output + 24) == 500 && uint16_t(read16(output + 22)) == 3850);

    ControlState state;
    Endpoint pc; pc.address = 1; pc.port = 40000;
    Endpoint stranger; stranger.address = 2; stranger.port = 40001;
    Request req; req.session = 1; req.sequence = 1;
    assert(state.accept(req, pc, 0, 1) == Result::BadState); // Während der Kalibrierung keine Verbindung zur Steuerung freigeben.
    assert(state.accept(req, pc, 10, PARKED) == Result::Ok);
    assert(state.accept(req, stranger, 15, PARKED) == Result::Busy);
    req.sequence = 2; req.action = Action::Takeoff;
    assert(state.accept(req, pc, 20, PARKED) == Result::Ok && state.takeoff);
    state.takeoff = false;
    assert(state.accept(req, pc, 30, PARKED) == Result::Ok && !state.takeoff); // Eine Paketwiederholung darf keinen erneuten Start auslösen.
    req.sequence = 3; req.action = Action::Control;
    req.yaw = 1000; req.lift = -1000; req.roll = 1000; req.pitch = -1000;
    assert(state.accept(req, pc, 40, FLYING) == Result::Ok);
    assert(state.yaw == 200 && state.lift == -500 && state.roll == 300 && state.pitch == -300);
    req.sequence = 2;
    assert(state.accept(req, pc, 200, FLYING) == Result::OldPacket);
    req.sequence = 3;
    assert(state.accept(req, pc, 240, FLYING) == Result::Ok);
    state.expire(290, FLYING); // Doppelte und ältere Pakete haben die Zeit bis zum Verbindungsabbruch nicht verlängert.
    assert(!state.connected && state.land && !state.yaw && !state.roll && !state.lift);
    req.sequence = 4; req.action = Action::Takeoff; req.yaw = req.lift = req.roll = req.pitch = 0;
    assert(state.accept(req, pc, 300, PARKED) == Result::NoSession);
    req.action = Action::Hello;
    assert(state.accept(req, pc, 310, PARKED) == Result::NoSession); // Ein abgelaufenes HELLO darf keine alte Sitzung wieder aktivieren.
    req.session = 2; req.sequence = 1;
    assert(state.accept(req, pc, 320, PARKED) == Result::Ok);
    req.action = Action::Takeoff; req.sequence = 2;
    assert(state.accept(req, pc, 330, PARKED) == Result::Ok && state.takeoff);
    req.action = Action::Land; req.sequence = 3;
    assert(state.accept(req, pc, 340, PARKED) == Result::Ok && !state.takeoff);
    req.sequence = 4;
    assert(state.accept(req, pc, 350, FLYING) == Result::Ok && state.land);
    state.land = false;
    req.sequence = 5;
    assert(state.accept(req, pc, 360, LANDING) == Result::Ok && !state.stop && !state.takeoff);
    req.action = Action::Stop; req.sequence = 6;
    assert(state.accept(req, pc, 370, FLYING) == Result::Ok && state.stop && !state.land);
    state.stop = false;
    req.action = Action::Release; req.sequence = 7;
    assert(state.accept(req, pc, 380, FLYING) == Result::Ok && !state.connected && state.land);
    ControlState parked;
    req = Request(); req.session = 3; req.sequence = 1;
    assert(parked.accept(req, pc, 0xfffffff0u, PARKED) == Result::Ok);
    req.action = Action::Takeoff; req.sequence = 2; req.roll = 1;
    assert(parked.accept(req, pc, 0xfffffff1u, PARKED) == Result::BadState && !parked.takeoff);
    req.roll = 0; req.sequence = 3;
    assert(parked.accept(req, pc, 0xfffffff2u, PARKED) == Result::Ok && parked.takeoff);
    parked.expire(0x000000ecu, PARKED); // Der Millisekundenzähler läuft nach etwa 49 Tagen über; die Differenz muss trotzdem stimmen.
    assert(!parked.connected && !parked.takeoff && !parked.land);

    ControlState acro;
    req = Request(); req.session = 4; req.sequence = 1;
    assert(acro.accept(req, pc, 0, PARKED) == Result::Ok);
    req.action = Action::Flip; req.sequence = 2;
    assert(acro.accept(req, pc, 1, PARKED) == Result::BadState && !acro.flip);
    req.sequence = 3;
    assert(acro.accept(req, pc, 2, LANDING) == Result::BadState && !acro.flip);
    req.sequence = 4;
    assert(acro.accept(req, pc, 3, FLYING) == Result::Ok && acro.flip);
    acro.flip = false;  // Die Flugsteuerung hat die Anforderung in get_command() bereits einmal entnommen.
    assert(acro.accept(req, pc, 4, FLYING) == Result::Ok && !acro.flip); // Das wiederholte Paket darf keinen zweiten Flip starten.
    req.sequence = 5;
    assert(acro.accept(req, pc, 5, FLIPPING) == Result::BadState && !acro.flip);
    req.action = Action::Control; req.sequence = 6; req.yaw = req.roll = 100;
    assert(acro.accept(req, pc, 100, FLIPPING) == Result::Ok && !acro.yaw && !acro.roll);
    req.sequence = 7;
    assert(acro.accept(req, pc, 300, FLIPPING) == Result::Ok && acro.connected); // Auch während des Flips halten neue Steuerpakete die Verbindung aufrecht.
    acro.expire(550, FLIPPING);
    assert(!acro.connected && acro.land && !acro.flip);
    acro.land = false;
    req = Request(); req.session = 5; req.sequence = 1;
    assert(acro.accept(req, pc, 551, PARKED) == Result::Ok);
    req.action = Action::Flip; req.sequence = 2;
    assert(acro.accept(req, pc, 552, FLYING) == Result::Ok && acro.flip);
    req.action = Action::Land; req.sequence = 3;
    assert(acro.accept(req, pc, 553, FLYING) == Result::Ok && acro.land && !acro.flip);
    req.action = Action::Flip; req.sequence = 4;
    assert(acro.accept(req, pc, 554, FLYING) == Result::BadState && !acro.flip); // Eine Landung hat Vorrang vor einem weiteren Flip.
    acro.land = false;
    req.sequence = 5;
    assert(acro.accept(req, pc, 555, FLYING) == Result::Ok && acro.flip);
    req.action = Action::Stop; req.sequence = 6;
    assert(acro.accept(req, pc, 556, FLYING) == Result::Ok && acro.stop && !acro.flip);
    acro.stop = false;
    req.action = Action::Flip; req.sequence = 7;
    assert(acro.accept(req, pc, 557, FLYING) == Result::Ok && acro.flip);
    acro.expire(807, FLYING);
    assert(!acro.connected && !acro.flip && acro.land); // Bei Verbindungsabbruch auch eine noch nicht ausgeführte Flip-Anforderung löschen.
    // Verzögerte erste Bestätigung: HELLO-Wiederholungen dürfen eine geparkte
    // Sitzung bei 300 ms noch nicht verlieren. Sie verlängern die Frist nicht.
    ControlState idle;
    req = Request(); req.session = 6; req.sequence = 1;
    assert(idle.accept(req, pc, 0, PARKED) == Result::Ok);
    assert(idle.accept(req, pc, 300, PARKED) == Result::Ok && idle.connected);
    idle.expire(999, PARKED);
    assert(idle.connected && !idle.land && !idle.takeoff);
    idle.expire(1000, PARKED);
    assert(!idle.connected && !idle.land);
    req.session = 7; req.sequence = 1;
    assert(idle.accept(req, pc, 1001, PARKED) == Result::Ok);
    req.action = Action::Takeoff; req.sequence = 2;
    assert(idle.accept(req, pc, 1002, PARKED) == Result::Ok && idle.takeoff);
    idle.expire(1252, PARKED);
    assert(!idle.connected && !idle.takeoff); // Ausstehender Start bleibt auf 250 ms begrenzt.
    puts("Firmware protocol, ownership, replay, limits, takeoff/landing, flip and timeout tests passed.");
}
