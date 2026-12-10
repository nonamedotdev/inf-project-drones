"""Jedes UDP-Paket enthält genau eine lesbare ASCII-Nachricht für den StampFly."""

from dataclasses import dataclass
from enum import Enum


class Action(Enum):
    """Rechts steht jeweils das Wort, das über WLAN gesendet wird."""
    HELLO = "HELLO"
    CONTROL = "CTRL"
    TAKEOFF = "START"
    LAND = "LAND"
    STOP = "STOP"
    RELEASE = "RELEASE"
    FLIP = "FLIP"


class Result(Enum):
    """Das erste Wort der Antwort beschreibt das Ergebnis der Anfrage."""
    OK = "OK"
    BUSY = "BUSY"
    NO_SESSION = "NO_SESSION"
    OLD_PACKET = "OLD_PACKET"
    BAD_STATE = "BAD_STATE"


# Auch die längste Statusmeldung passt in den festen Puffer der Firmware.
MAX_PACKET_SIZE = 80
MODES = {0: "Initialisierung", 1: "Kalibrierung", 2: "Flug", 3: "Geparkt", 5: "Landung", 6: "Flip"}


def _check_values(session, sequence, axes):
    """Für Anfragen und Antworten gelten die gleichen Grenzen."""
    if any(type(n) is not int or not 1 <= n <= 0xFFFFFFFF for n in (session, sequence)):
        raise ValueError("Sitzung und Paketnummer müssen zwischen 1 und 4294967295 liegen.")
    if len(axes) != 4 or any(type(n) is not int or not -1000 <= n <= 1000 for n in axes):
        raise ValueError("Vier ganzzahlige Achsenwerte von -1000 bis 1000 erforderlich.")


def pack_request(session, sequence, axes=(0, 0, 0, 0), action=Action.CONTROL):
    """Beispiel für W bei voller Auslenkung im Flug: CTRL 12345 42 0 0 0 -200."""
    _check_values(session, sequence, axes)
    action = Action(action)
    message = f"{action.value} {session} {sequence}"
    if action == Action.CONTROL:
        yaw, lift, roll, pitch = axes
        message += f" {yaw} {lift} {roll} {pitch}"
    elif any(axes):
        raise ValueError("Nur CTRL darf Bewegungswerte übertragen.")
    return message.encode("ascii")


@dataclass(frozen=True)
class Status:
    """Unveränderlicher Schnappschuss einer bestätigten Antwort; Spannung in mV und Höhe in mm."""
    session: int
    sequence: int
    result: Result
    mode: int
    yaw: int
    lift: int
    roll: int
    pitch: int
    battery_mv: int
    altitude_mm: int


def _number(text):
    """Nur einfache Dezimalzahlen zulassen, auch keine Leerzeichen oder Zusätze."""
    value = int(text)
    if str(value) != text:
        raise ValueError("Ungültige Schreibweise einer Zahl.")
    return value


def unpack_reply(data):
    """Ergebnis, Sitzung, Paketnummer, Modus, vier Achsen, Akku und Höhe lesen."""
    if len(data) > MAX_PACKET_SIZE:
        raise ValueError("Antwort zu lang.")
    fields = data.decode("ascii").split(" ")
    if len(fields) != 10:
        raise ValueError("Die Antwort muss genau zehn Felder enthalten.")
    result = Result(fields[0])
    session, sequence, mode, yaw, lift, roll, pitch, battery, altitude = map(_number, fields[1:])
    _check_values(session, sequence, (yaw, lift, roll, pitch))
    if mode not in MODES or not 0 <= battery <= 65535 or not -32768 <= altitude <= 32767:
        raise ValueError("Ungültiger Modus oder Messwert.")
    return Status(session, sequence, result, mode, yaw, lift, roll, pitch, battery, altitude)
