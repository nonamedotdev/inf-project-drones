"""PC-Tastatursteuerung mit der Python-Standardbibliothek; Tasten werden nur im eigenen Fenster erfasst."""

import argparse
import secrets
import socket
import time

from protocol import Action, MODES, Result, pack_request, unpack_reply

# Zeiten in Sekunden: 20 ms entsprechen 50 Sendezeitpunkten pro Sekunde.
PERIOD = 0.02
# Ohne neue passende Bestätigung wird der Socket geschlossen; die Drohne hat zusätzlich ihren eigenen Timeout.
ACK_TIMEOUT = 0.25
# Nur geparkt eine längere Antwortpause erlauben. Im Flug und ab einer Startanforderung
# bleibt die kurze Frist erhalten; ein alter Parkstatus darf keinen Start freigeben.
IDLE_ACK_TIMEOUT = 1.0
MOVEMENT_KEYS = ("w", "a", "s", "d", "q", "e", "Up", "Down", "Left", "Right")


def normalize_key(key):
    """Buchstabentasten vereinheitlichen und die Tk-Namen der vier Pfeiltasten erhalten."""
    return key if key in ("Up", "Down", "Left", "Right") else key.lower()


def press_key(keys, keysym):
    """Gedrückte Tasten merken und pro Druck auf F genau eine Flip-Anforderung erzeugen."""
    key = normalize_key(keysym)
    if key == "space":
        return Action.LAND
    if key == "f":
        first_press = key not in keys
        keys.add(key)
        return Action.FLIP if first_press else None
    if key in MOVEMENT_KEYS:
        keys.add(key)
    return None


def target_axes(keys):
    """Gedrückte Tasten auf Gier, Höhenänderung, Roll und Nick abbilden; Gegentasten heben sich auf."""
    # Reihenfolge: Gier, Höhenänderung, Roll, Nick. Positiver Nick hebt die Nase an (rückwärts).
    return (
        120 * (int("e" in keys or "Right" in keys) - int("q" in keys or "Left" in keys)),
        350 * (("Up" in keys) - ("Down" in keys)),
        200 * (("d" in keys) - ("a" in keys)),
        200 * (("s" in keys) - ("w" in keys)),
    )


def ramp_axes(current, target, dt):
    """Jede Achse mit begrenzter Änderung pro Sekunde zum Ziel führen; lange Bildpausen begrenzen."""
    step = 2000 * min(max(dt, 0), 0.05)
    return tuple(round(old + max(-step, min(step, new - old))) for old, new in zip(current, target))


class ControlClient:
    """Verwaltet eine UDP-Sitzung, Bestätigungen und ausstehende Einmalbefehle ohne blockierendes Warten."""
    def __init__(self, host="192.168.4.1", port=3333):
        """Zieladresse und zunächst getrennten Zustand anlegen; noch keine Pakete senden."""
        self.address = (host, port)
        self.sock = None
        self.status = None
        self.connected = False
        self.message = "Nicht verbunden"
        self.pending = None
        self.sequence = 0
        self.last_ack_sequence = 0
        self.last_ack = 0.0
        self.last_send = 0.0
        self.sent_sequence = 0

    def connect(self):
        """UDP-Gegenstelle festlegen, zufällige Sitzung anlegen und neutrale HELLO-Anfrage vormerken."""
        if self.sock:
            raise RuntimeError("Zuerst die aktuelle Verbindung trennen.")
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            # Bei UDP legt connect() nur die Gegenstelle fest; es baut keine TCP-Verbindung auf.
            sock.connect(self.address)
            sock.setblocking(False)
        except OSError:
            sock.close()
            raise
        self.sock = sock
        self.session = secrets.randbelow(0xFFFFFFFF) + 1
        self.sequence = self.last_ack_sequence = self.sent_sequence = 0
        self.status = None
        self.connected = False
        self.started = time.monotonic()
        self.last_send = self.last_ack = 0.0
        self._queue(Action.HELLO)
        self.message = "Verbinde ... Drohne muss geparkt sein"

    def _queue(self, action):
        """Eine neue Paketnummer für einen einmaligen Befehl reservieren; Wiederholungen behalten diese Nummer."""
        self.sequence += 1
        self.pending = (self.sequence, action)

    def request(self, action):
        """Befehl nur bei passendem Verbindungs-/Flugzustand vormerken; Landung und Stopp können ausstehende Aktionen ersetzen."""
        if not self.connected:
            return False
        action = Action(action)
        if action == Action.TAKEOFF:
            if not self.status or self.status.mode != 3 or self.pending or not self.fresh_status():
                return False
        if action == Action.FLIP:
            if not self.status or self.status.mode != 2 or self.pending or not self.fresh_status():
                return False
        self._queue(action)
        return True

    def fresh_status(self):
        """Start und Flip verlangen eine Bestätigung innerhalb der kurzen Flugfrist."""
        return self.connected and time.monotonic() - self.last_ack < ACK_TIMEOUT

    def ack_timeout(self):
        """Nur eine geparkte Sitzung ohne ausstehenden Start erhält die längere Ruhefrist."""
        starting = self.pending and self.pending[1] == Action.TAKEOFF
        return IDLE_ACK_TIMEOUT if self.status and self.status.mode == 3 and not starting else ACK_TIMEOUT

    def tick(self, axes=(0, 0, 0, 0)):
        """Verfügbare Antworten prüfen, Verbindungsfristen überwachen und höchstens im 20-ms-Raster senden."""
        if not self.sock:
            return
        now = time.monotonic()
        try:
            # Nur begrenzt viele Antworten pro Fensterzyklus abarbeiten, damit die Bedienung reagiert.
            for _ in range(32):
                try:
                    data = self.sock.recv(256)
                except BlockingIOError:
                    break
                try:
                    status = unpack_reply(data)
                except ValueError:
                    continue
                if status.session != self.session or not self.last_ack_sequence < status.sequence <= self.sent_sequence:
                    continue
                if status.result == Result.OLD_PACKET:
                    continue
                if status.result != Result.OK:
                    # Beim Einschalten darf der Verbindungsaufbau auf den Parkmodus warten.
                    if self.pending and self.pending[1] == Action.HELLO and status.result in (Result.BAD_STATE, Result.BUSY):
                        self.message = "Warte auf geparkte/freie Drohne ..."
                        continue
                    if status.result == Result.BAD_STATE and self.pending and status.sequence == self.pending[0]:
                        self.pending = None
                        self.message = "Befehl im aktuellen Zustand abgelehnt"
                    else:
                        if status.result == Result.NO_SESSION:
                            self.close("Drohne hat die Sitzung beendet (Timeout oder Neustart); erneut verbinden")
                        else:
                            self.close(f"Sitzung abgelehnt ({status.result.name}); erneut verbinden")
                        return
                else:
                    self.message = "Verbunden"
                self.status = status
                self.last_ack_sequence = status.sequence
                self.last_ack = now
                self.connected = True
                if self.pending and status.sequence == self.pending[0]:
                    action = self.pending[1]
                    self.pending = None
                    if action == Action.RELEASE:
                        self.close("Getrennt; Landung angefordert")
                        return
            timeout = self.ack_timeout()
            if self.connected and now - self.last_ack >= timeout:
                gap_ms = round((now - self.last_ack) * 1000)
                mode = MODES[self.status.mode] if self.status else "unbekannt"
                self.close(f"Verbindung verloren: {gap_ms} ms ohne neue Antwort "
                           f"(Grenze {round(timeout * 1000)} ms, Zustand {mode}); Drohnen-Failsafe greift")
                return
            if not self.connected and now - self.started >= 5:
                self.close("Keine Verbindung nach 5 s; WLAN und Firmware pruefen")
                return
            if now - self.last_send < PERIOD:
                return
            if self.sequence >= 0xFFFFFFFE:
                self.close("Sequenzende erreicht; erneut verbinden")
                return
            if self.pending:
                # Einmalbefehl unverändert wiederholen, bis genau seine Paketnummer bestätigt wird.
                # Währenddessen keine Bewegungswerte mitsenden.
                sequence, action = self.pending
                values = (0, 0, 0, 0)
            else:
                # Normale Steuerpakete bekommen immer eine neue Nummer, auch bei unveränderten Tasten.
                self.sequence += 1
                sequence, action = self.sequence, Action.CONTROL
                values = axes if self.status and self.status.mode == 2 else (0, 0, 0, 0)
            self.sock.send(pack_request(self.session, sequence, values, action))
            self.sent_sequence = sequence
            self.last_send = now
        except OSError as error:
            self.close(f"Netzwerkfehler: {error}; Drohnen-Failsafe greift")

    def close(self, message="Getrennt"):
        """Lokalen Socket und ausstehenden Befehl verwerfen; der unabhängige Drohnen-Timeout bleibt zuständig."""
        if self.sock:
            self.sock.close()
        self.sock = None
        self.connected = False
        self.pending = None
        self.message = message


def run_gui(host, port):
    """Tk-Fenster aufbauen und Bedienung ausschließlich auf Tasten im eigenen Fenster begrenzen."""
    import tkinter as tk
    from tkinter import ttk

    root = tk.Tk()
    root.title("StampFly PC-Steuerung")
    root.resizable(False, False)
    client = ControlClient(host, port)
    keys = set()
    axes = (0, 0, 0, 0)
    last_tick = time.monotonic()
    closing = False
    panel = ttk.Frame(root, padding=18)
    panel.grid()
    ttk.Label(panel, text="StampFly – Tastatursteuerung", font=("Segoe UI", 15, "bold")).grid(row=0, column=0, columnspan=4, pady=8)
    ttk.Label(panel, text="W/S: vor/zurueck   A/D: links/rechts\nPfeil links/rechts (auch Q/E): um Hochachse drehen\nPfeil hoch/runter: steigen/sinken   F: Flip   Leertaste: landen\nNur aktiv, solange dieses Fenster den Fokus hat.", justify="left").grid(row=1, column=0, columnspan=4, pady=8)
    status_text = tk.StringVar(value=client.message)
    detail_text = tk.StringVar(value=f"Ziel: {host}:{port}")
    axes_text = tk.StringVar(value="")
    ttk.Label(panel, textvariable=status_text, wraplength=560).grid(row=2, column=0, columnspan=4, pady=8)
    ttk.Label(panel, textvariable=detail_text).grid(row=3, column=0, columnspan=4)
    ttk.Label(panel, textvariable=axes_text).grid(row=4, column=0, columnspan=4, pady=8)

    def connect():
        """Alte Tastenzustände löschen und den Verbindungsaufbau ausdrücklich anstoßen."""
        nonlocal axes
        keys.clear(); axes = (0, 0, 0, 0)
        try:
            client.connect()
        except (OSError, RuntimeError) as error:
            client.message = str(error)
        root.focus_set()

    def command(action):
        """Bewegungseingaben löschen und den ausgewählten Start-/Lande-/Stoppbefehl anfordern."""
        nonlocal axes
        keys.clear(); axes = (0, 0, 0, 0)
        client.request(action)
        root.focus_set()

    connect_button = ttk.Button(panel, text="Verbinden", command=connect)
    start_button = ttk.Button(panel, text="Starten", command=lambda: command(Action.TAKEOFF))
    land_button = ttk.Button(panel, text="Landen", command=lambda: command(Action.LAND))
    stop_button = tk.Button(panel, text="NOT-AUS", bg="#b91c1c", fg="white", command=lambda: command(Action.STOP))
    for column, button in enumerate((connect_button, start_button, land_button, stop_button)):
        button.grid(row=5, column=column, padx=4, pady=8, sticky="ew")
    disconnect_button = ttk.Button(panel, text="Trennen und Landung anfordern", command=lambda: command(Action.RELEASE))
    disconnect_button.grid(row=6, column=0, columnspan=4, pady=5)
    ttk.Label(panel, text="Start hebt im Hoehenmodus automatisch auf ca. 0,5 m ab.\nNOT-AUS schaltet Motoren sofort ab: Drohne faellt.", foreground="#9a3412").grid(row=7, column=0, columnspan=4, pady=8)

    def press(event):
        """Tastendruck merken; F nur beim ersten Druck und Leertaste als Landebefehl auswerten."""
        key = normalize_key(event.keysym)
        action = press_key(keys, key)
        if action == Action.LAND:
            command(action)
        elif action == Action.FLIP:
            # F bis zum Loslassen merken: automatische Tastenwiederholungen dürfen keinen weiteren Flip auslösen.
            client.request(action)
        if key in MOVEMENT_KEYS or key in ("f", "space"):
            return "break"

    def release(event):
        """Losgelassene Taste entfernen; beim nächsten Fensterzyklus läuft die Achse gegen null."""
        keys.discard(normalize_key(event.keysym))

    def lost_focus():
        """Beim Wechsel zu einem anderen Fenster die Eingaben löschen und Landung anfordern."""
        nonlocal axes
        if not closing and root.focus_displayof() is None:
            keys.clear(); axes = (0, 0, 0, 0)
            client.request(Action.LAND)

    def close_window():
        """Beim Schließen zuerst die Sitzung freigeben und kurz Zeit für deren Übertragung lassen."""
        nonlocal closing
        if closing:
            return
        closing = True
        command(Action.RELEASE)
        root.after(300, finish_close)

    def finish_close():
        """Nach der kurzen Übertragungsfrist den Socket und das Fenster schließen."""
        client.close()
        root.destroy()

    def update():
        """Fensterzustand, Rampen und Netzwerk regelmäßig aktualisieren; angezeigte Werte stammen aus Drohnenantworten."""
        nonlocal axes, last_tick
        now = time.monotonic()
        # Nur bei aktivem Fenster und bestätigtem Flugmodus dürfen Tasten die Achsen verändern.
        focused = root.focus_displayof() is not None
        target = target_axes(keys) if focused and client.connected and client.status and client.status.mode == 2 else (0, 0, 0, 0)
        axes = ramp_axes(axes, target, now - last_tick)
        last_tick = now
        client.tick(axes)
        status_text.set(client.message)
        status = client.status
        if status:
            detail_text.set(f"{MODES[status.mode]} | Akku {status.battery_mv / 1000:.2f} V | Hoehe {status.altitude_mm / 1000:.2f} m")
            axes_text.set(f"Drohne bestaetigt: Gier {status.yaw} | Hoehe {status.lift} | Roll {status.roll} | Nick {status.pitch}")
        connect_button.configure(state="disabled" if client.sock else "normal")
        start_button.configure(state="normal" if focused and client.fresh_status() and status and status.mode == 3 and not client.pending and not keys and not closing else "disabled")
        for button in (land_button, stop_button, disconnect_button):
            button.configure(state="normal" if client.connected and not closing else "disabled")
        root.after(10, update)

    root.bind("<KeyPress>", press)
    root.bind("<KeyRelease>", release)
    root.bind("<FocusOut>", lambda event: root.after_idle(lost_focus))
    root.protocol("WM_DELETE_WINDOW", close_window)
    update()
    root.mainloop()


def probe(host, port, duration=5.0):
    """Eine geparkte Verbindung über mehrere Sekunden prüfen; niemals einen Startbefehl senden."""
    client = ControlClient(host, port)
    try:
        client.connect()
        deadline = time.monotonic() + 6
        while client.sock and not client.connected and time.monotonic() < deadline:
            client.tick()
            time.sleep(0.005)
        if not client.connected:
            raise RuntimeError(client.message)
        print(f"Verbunden. Pruefe {duration:g} s lang mit neutralen Steuerpaketen ...", flush=True)
        deadline = time.monotonic() + duration
        while client.sock and time.monotonic() < deadline:
            client.tick()
            time.sleep(0.005)
        if not client.connected:
            raise RuntimeError(client.message)
        status = client.status
        print(f"Verbindung {duration:g} s gehalten: {MODES[status.mode]}, "
              f"Akku {status.battery_mv / 1000:.2f} V. Kein Startbefehl gesendet.")
        client.request(Action.RELEASE)
        deadline = time.monotonic() + 0.4
        while client.sock and time.monotonic() < deadline:
            client.tick()
            time.sleep(0.005)
    finally:
        client.close()


def main():
    """Kommandozeilenargumente lesen und den passenden Programmablauf starten."""
    parser = argparse.ArgumentParser(description="StampFly Tastatursteuerung ueber WLAN/UDP")
    parser.add_argument("--ip", default="192.168.4.1")
    parser.add_argument("--port", type=int, default=3333)
    parser.add_argument("--probe", action="store_true", help="Verbindung pruefen, ohne Motorstart")
    parser.add_argument("--seconds", type=float, default=5.0, help="Dauer der Verbindungspruefung mit --probe (Standard: 5 s)")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("Port muss zwischen 1 und 65535 liegen.")
    if not 0 < args.seconds <= 3600:
        parser.error("Pruefdauer muss zwischen 0 und 3600 Sekunden liegen.")
    try:
        if args.probe:
            probe(args.ip, args.port, args.seconds)
        else:
            run_gui(args.ip, args.port)
    except (OSError, RuntimeError) as error:
        parser.exit(1, f"Fehler: {error}\n")


if __name__ == "__main__":
    main()
