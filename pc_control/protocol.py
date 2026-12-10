"""StampFly-Steuerprotokoll, Version 1: Little Endian und ganzzahlige Joystick-Werte."""

from dataclasses import dataclass
from enum import IntEnum
import struct


class Action(IntEnum):
    """Befehlsnummern müssen exakt mit dem C++-Protokoll der Drohne übereinstimmen."""
    HELLO = 0
    CONTROL = 1
    TAKEOFF = 2
    LAND = 3
    STOP = 4
    RELEASE = 5
    FLIP = 6


class Result(IntEnum):
    """Rückgabecodes der Drohne: angenommen, belegt, ohne Sitzung, veraltet oder im Zustand unzulässig."""
    OK = 0
    BUSY = 1
    NO_SESSION = 2
    OLD_PACKET = 3
    BAD_STATE = 4


# '<': Little Endian; 4s: Kennung; I: uint32; h: int16; B: ein Byte; H: uint16.
# Anfrage: Kennung, Sitzung, Paketnummer, vier Achsen und Aktion (zusammen 21 Bytes).
REQUEST = struct.Struct("<4sIIhhhhB")
# Antwort: zusätzlich Ergebnis, Modus, übernommene Achsen, Spannung und Höhe (26 Bytes).
REPLY = struct.Struct("<4sIIBBhhhhHh")
MODES = {0: "Initialisierung", 1: "Kalibrierung", 2: "Flug", 3: "Geparkt", 5: "Landung", 6: "Flip"}


def pack_request(session, sequence, axes=(0, 0, 0, 0), action=Action.CONTROL):
    """Sitzung und Werte prüfen und exakt 21 Bytes in definierter Little-Endian-Reihenfolge erzeugen."""
    if not 0 < session <= 0xFFFFFFFF or not 0 < sequence <= 0xFFFFFFFF:
        raise ValueError("Sitzung und Sequenz muessen positive uint32-Werte sein.")
    if len(axes) != 4 or any(not -1000 <= value <= 1000 for value in axes):
        raise ValueError("Vier Achsenwerte von -1000 bis 1000 erforderlich.")
    return REQUEST.pack(b"SFC1", session, sequence, *axes, Action(action))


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


def unpack_reply(data):
    """Eine 26-Byte-Antwort prüfen und in benannte Statusfelder zerlegen."""
    if len(data) != REPLY.size:
        raise ValueError("Falsche Antwortlaenge.")
    magic, session, sequence, result, mode, *values = REPLY.unpack(data)
    if magic != b"SFA1" or mode not in MODES or not session or not sequence:
        raise ValueError("Ungueltige Antwort.")
    if any(not -1000 <= value <= 1000 for value in values[:4]):
        raise ValueError("Ungueltige Achsen in Antwort.")
    return Status(session, sequence, Result(result), mode, *values)
