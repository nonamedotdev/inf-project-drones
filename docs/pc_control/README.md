# PC-Tastatursteuerung

Diese Erweiterung verwendet die vorhandene StampFly-Flugregelung, Sensorik,
Motoransteuerung und automatische Landung. Der PC liefert virtuelle
Joystick-Werte als lesbare Textnachrichten über WLAN und UDP.

**Beim Wechsel vom Binärformat zum Textprotokoll** das alte PC-Programm
schließen, die neue Firmware `pc-control` hochladen und das aktualisierte
PC-Programm starten. Beide Seiten müssen dasselbe Format verwenden.

## 1. Firmware bauen und aufspielen

Den gesamten Ordner `M5StampFly` in VS Code/PlatformIO öffnen. Die Umgebung
**pc-control** auswählen und zuerst **Build**, dann **Upload** ausführen.
Alternativ im Terminal dieses Projektordners:

```powershell
pio run -e pc-control
pio run -e pc-control -t upload --upload-port COM7
```

`COM7` durch den tatsächlichen Anschluss der Drohne ersetzen. Falls `pio` im
Terminal nicht gefunden wird, das PlatformIO-Terminal verwenden oder unter
Windows `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"` statt `pio`.
Es wird kein COM-Anschluss im Projekt fest vorgegeben.

Die Umgebung `pc-control` verwendet ausschließlich PC-Eingaben. ESP-NOW vom
Atom-Joystick ist in dieser Variante nicht aktiv. Für die Joystick-Variante
die Umgebung `esp32-s3-devkitc-1` bauen und hochladen. Zum Wechsel ist ein
erneuter Upload erforderlich. Beide Varianten verwenden Arduino 2.0.17
über die festgelegte PlatformIO-Plattform 6.12.0; die alten Timer-, PWM- und
ESP-NOW-Schnittstellen sind nicht mit Arduino 3.x kompatibel.

## 2. Rechner verbinden und Programm starten

Nach dem Einschalten die Drohne während der Kalibrierung ruhig und waagerecht
stehen lassen. Mit WLAN **StampFly-Control**, Passwort **stampfly123**, verbinden.
Eine Internetverbindung ist für dieses lokale WLAN nicht nötig.

Python 3 mit Tkinter wird benötigt; unter Windows enthält die normale
Python-Installation Tkinter. Keine zusätzlichen Python-Pakete installieren.

```powershell
python pc_control/controller.py --probe --seconds 10
python pc_control/controller.py
```

`--probe` prüft die Verbindung ohne Startbefehl für mehrere Sekunden und gibt die
Sitzung wieder frei. Ohne `--seconds` sind es fünf Sekunden. Mit `--seconds 10`
werden zehn Sekunden lang neutrale Steuerpakete gesendet. Ein Abbruch liefert
einen Fehler statt einer Erfolgsmeldung direkt nach dem Verbindungsaufbau.
Im Fenster **Verbinden** wählen und auf **Geparkt** warten. Die Anzeige zeigt
den bestätigten Betriebszustand, Akkuspannung, geschätzte Höhe und die
übernommenen Steuerkanäle. Die Höhe ist eine Sensorschätzung, keine Garantie
für den tatsächlichen Bodenabstand. Zieladresse bei Bedarf mit
`--ip 192.168.4.1 --port 3333` angeben.

## 3. Bedienung

| Eingabe | Funktion |
| --- | --- |
| Starten | Vorhandenen automatischen Start im Winkel-/Höhenregelmodus auslösen; ursprüngliche Sollhöhe ca. 0,5 m |
| W / S | Vorwärts / rückwärts neigen |
| A / D | Links / rechts neigen |
| Pfeil links / rechts (auch Q / E) | Um die eigene Hochachse nach links / rechts drehen |
| Pfeil hoch / runter | Sollhöhe erhöhen / verringern |
| F | Einmalig die Roll-Flip-Sequenz der Originalfirmware auslösen; nur im Flug |
| Landen oder Leertaste | Vorhandene automatische Landung anfordern |
| NOT-AUS | Motoren über den Parkmodus abschalten; im Flug fällt die Drohne |
| Trennen / Fenster schließen | Landung anfordern und Sitzung freigeben |

Das Fenster muss den Fokus besitzen. Tasten halten steuert die jeweilige Achse;
Loslassen führt den Sollwert sanft zurück. Gegensätzliche Tasten heben sich auf.
Start ist ein eigener Knopf und kann nicht durch Tastenwiederholung ausgelöst
werden. Ein erneut eintreffender Landebefehl löst keinen Start aus.
F löst genau einen Flip pro Tastendruck aus; für einen weiteren Flip erst
loslassen und erneut drücken. Während der Flip-Sequenz einschließlich ihrer
Erholungsphase werden weitere Flip-Befehle abgelehnt und die Steuerachsen
neutral gehalten. Landen und NOT-AUS bleiben verfügbar. Pfeil links/rechts
dreht nur solange die Taste gehalten wird; nach dem Loslassen geht die
Gier-Eingabe sanft auf null zurück. Q/E und die seitlichen Pfeiltasten sind
gleichwertig; gleichzeitiges Drücken erhöht die Drehgeschwindigkeit nicht.

Bei Fokusverlust werden die Tastenzustände gelöscht und eine Landung angefordert.
Im reinen Parkmodus tolerieren PC und Drohne bis zu **1000 ms** ohne neue
Bestätigung beziehungsweise neue gültige Steuerdaten. So beendet eine kurze
WLAN- oder Rechnerpause die Sitzung nicht sofort. Für einen Start muss die
letzte Bestätigung trotzdem jünger als 250 ms sein; ein ausstehender Start
erhält ebenfalls keine verlängerte Frist.

Im Flug beendet das PC-Programm nach **250 ms** ohne neue Antworten den
Steuerdatenstrom. Die Drohne neutralisiert im Flug nach **250 ms** ohne neue gültige Steuerdaten die
Bewegungsachsen und aktiviert im Flug ihre vorhandene Landeroutine. Ein
Wiederverbinden während der Landung ist gesperrt; danach muss ausdrücklich
neu verbunden und gestartet werden. Ein UDP-Landebefehl allein garantiert
keine Zustellung; der unabhängige Timeout auf der Drohne bleibt entscheidend.

Bei einem Abbruch nach „Verbinden“ zuerst `--probe --seconds 10` ohne Propeller
ausführen und die vollständige Ausgabe prüfen. „... ms ohne neue Antwort“
ist der PC-seitige Antworttimeout. „Drohne hat die Sitzung beendet“ bedeutet,
dass die Drohne die Sitzung nicht mehr kennt, etwa nach ihrem Timeout oder
einem Neustart. Ein „Netzwerkfehler“ enthält die Betriebssystemmeldung.
Die Umgebung `pc-control` muss mit demselben aktuellen Projektstand auf die
Drohne hochgeladen werden; ein Build allein aktualisiert die Drohne nicht.

Winkelstabilisierung und Höhenregelung halten keine horizontale Position.
Ohne Eingabe kann die Drohne seitlich driften. Der manuelle Gasmodus
ist im PC-Protokoll nicht freigegeben. Die vorhandenen Reglerparameter und
Motorzuordnungen bleiben bestehen.

## 4. Inbetriebnahme

Zuerst **ohne Propeller** prüfen: Verbindung und Zustandsanzeige, expliziter
Start, Achsenanzeige bei gedrückten und losgelassenen Tasten, Landen, Not-Aus
sowie Flip-Anforderung, Fokus- und Verbindungsverlust. Vorzeichen der Achsen und Motorzuordnung
am Gerät prüfen. Firmware-Build und Softwaretests ersetzen diese Prüfung
nicht. Danach erst einen kontrollierten Flugtest durchführen und insbesondere
Regelzyklus, Funklatenz und Landeverhalten am echten Gerät verifizieren.
Für einen echten Flip muss ausreichend Freiraum vorhanden sein. Die PC-Taste
startet die vorhandene Herstellersequenz; deren Flugverhalten und Platzbedarf
sind durch die Softwaretests nicht verifiziert.

## 5. So funktioniert das Textprotokoll

Die Drohne betreibt das WLAN und empfängt an `192.168.4.1` auf UDP-Port `3333`.
Ein UDP-Paket enthält genau eine Nachricht. Beim Gedrückthalten von **W** im
Flug sieht der Austausch nach Erreichen des vollen Tastaturwerts so aus.

| Richtung | Beispiel |
| --- | --- |
| PC → Drohne | `CTRL 12345 42 0 0 0 -200` |
| Drohne → PC | `OK 12345 42 2 0 0 0 -200 3850 500` |

Die Zahlen `12345` und `42` sind die **Sitzungsnummer** und die **Paketnummer**.
Der PC wählt beim Verbinden eine zufällige Sitzung und nummeriert neue Pakete
fortlaufend. Die Drohne wiederholt beide Nummern in ihrer Antwort. So erkennt
der PC, welches Paket sie bestätigt hat.

### Welche Datei macht was?

1. [controller.py](../../pc_control/controller.py) erkennt W und lässt den Nickwert
   schrittweise auf `-200` sinken. Beim Loslassen läuft er wieder auf null zurück.
2. [protocol.py](../../pc_control/protocol.py) setzt mit `pack_request()` den
   Text zusammen. Zwischen zwei Sendungen liegen mindestens 20 ms.
3. [pc_comm.cpp](../../src/pc_comm/pc_comm.cpp) empfängt das Paket. Die Funktion
   `decode()` in [control_protocol.hpp](../../src/pc_comm/control_protocol.hpp)
   prüft den Text. Gültige Anfragen gelangen über eine Warteschlange zur Flugschleife.
4. Dort prüft `ControlState::accept()` die Sitzung, Paketnummer und den Flugmodus.
   `apply_requests()` übergibt den Nickwert als `-0,2` an `Stick[ELEVATOR]`.
   Die bestehende Flugregelung verarbeitet die Werte mit 400 Hz.
5. `encode()` erzeugt die Antwort. Der PC liest sie mit `unpack_reply()` und
   zeigt hier „Flug“ (Modus `2`), die übernommenen Achsen, 3,85 V und 0,50 m an.

### Befehle vom PC

| Beispielpaket | Bedeutung |
| --- | --- |
| `HELLO 12345 1` | Sitzung im Parkmodus anfragen |
| `START 12345 2` | Automatischen Start anfordern |
| `CTRL 12345 42 0 0 0 -200` | Gier, Höhenänderung, Roll und Nick übermitteln |
| `CTRL 12345 43 0 0 0 0` | Alle vier Achsen neutral halten |
| `FLIP 12345 44` | Einen Flip im Flug anfordern |
| `LAND 12345 45` | Automatische Landung anfordern |
| `STOP 12345 46` | Not-Aus auslösen, die Motoren stoppen sofort |
| `RELEASE 12345 47` | Sitzung freigeben und bei Bedarf Landung anfordern |

Die Zeilen sind einzelne Beispiele. Nur `CTRL` enthält Achsenwerte.
Alle anderen Befehle bestehen aus genau drei Feldern. Der PC sendet auch
bei losgelassenen Tasten regelmäßig neue `CTRL`-Pakete.

Die Nachrichten bestehen aus höchstens 80 ASCII-Zeichen mit genau einem
Leerzeichen zwischen den Feldern, ohne Zeilenumbruch oder Nullzeichen.
Zahlen sind ganze Dezimalzahlen ohne führende Nullen oder Pluszeichen.
Sitzungs- und Paketnummer liegen jeweils zwischen 1 und 4294967295.
Unbekannte Befehle, fehlende oder zusätzliche Felder und ungültige Zahlen
werden verworfen. Sie verlängern die Verbindungsfrist nicht.

### Steuerwerte und Grenzen

Achsen von -1000 bis 1000 entsprechen normiert -1 bis 1. Firmwaregrenzen:
Gier ±200, Höhe ±500, Roll/Nick ±300. Standard-Tastaturwerte: ±120, ±350,
±200, ±200; Änderungsrampe 2000 Einheiten/s. Bei der vorhandenen Flugregelung
entspricht die Standardauslenkung Roll/Nick ungefähr 7,2 Grad und die
Höheneingabe einer Sollhöhenänderung von ungefähr 0,14 m/s. Die ursprüngliche
Sollhöhe ist auf 0,05 bis 1,8 m begrenzt. Vorzeichen: positive Rollauslenkung
rechts, positive Nickauslenkung Nase hoch, positive Gierauslenkung rechts;
die tatsächliche Reaktion ist bei der Inbetriebnahme zu überprüfen.

### Antworten der Drohne

Jede Antwort hat zehn Felder in dieser Reihenfolge.

```text
Ergebnis Sitzung Paketnummer Modus Gier Höhenänderung Roll Nick Akku_mV Höhe_mm
```

| Erstes Wort | Bedeutung |
| --- | --- |
| `OK` | Anfrage angenommen |
| `BUSY` | Eine andere Sitzung belegt die Steuerung |
| `NO_SESSION` | Keine passende aktive Sitzung |
| `OLD_PACKET` | Veraltete Paketnummer |
| `BAD_STATE` | Befehl im aktuellen Zustand unzulässig |

Der Modus ist eine Zahl. `0` steht für Initialisierung, `1` für Kalibrierung,
`2` für Flug, `3` für Geparkt, `5` für Landung und `6` für Flip einschließlich
der Erholungsphase. Die letzten beiden Felder enthalten die Akkuspannung in
Millivolt und die geschätzte Höhe in Millimetern.

### Wie bleibt die Verbindung zuverlässig?

Eine Sitzung ist an Quell-IP und UDP-Port gebunden. Die Sitzungsnummer
ist kein Passwort. WPA2 schützt das WLAN. Die Nachrichten haben keine
zusätzliche Verschlüsselung oder Authentifizierung.

`HELLO` und `START` sind nur im Parkmodus mit neutralen Achsen möglich.
Bis zur Bestätigung wiederholt der PC Einmalbefehle mit derselben Paketnummer.
Die Firmware führt Duplikate nur einmal aus. Nur neue Pakete verlängern die
Verbindungsfrist. Nach Ablauf oder Freigabe benötigt der PC eine neue
Sitzungsnummer.

Ein `OK` bedeutet, dass die Firmware die Anfrage angenommen hat. Die
entsprechende Bewegung kann zu diesem Zeitpunkt noch ausstehen.
Der Modus in einer Startbestätigung kann noch `Geparkt` sein, da der
Moduswechsel später in derselben Iteration der Flugschleife erfolgt.
Das gilt ebenfalls für den Wechsel vom Flug- in den Flip-Modus. FLIP wird
nur im normalen Flugmodus akzeptiert und als einmalige Anforderung an die
vorhandene Flugsteuerung übergeben. Landung, Not-Aus und Verbindungsverlust
löschen ausstehende Flip-Anforderungen.

## Softwaretests

```powershell
python -m unittest discover -s pc_control/tests -p "test_*.py" -v
```

Die Python-Tests sprechen ausschließlich einen lokalen UDP-Testserver an;
sie senden keine Befehle an eine echte Drohne. Die echten Parser- und
Sitzungsfunktionen der Firmware werden zusätzlich nativ getestet. Mit einem
lokal installierten C++11-Compiler, beispielsweise MinGW, aus dem Projektordner
(der Runner erkennt auch den hier vorhandenen PlatformIO-MinGW-Compiler):

```powershell
python pc_control/tests/run_firmware_tests.py
```

Referenzen: [Arduino-ESP32 Wi-Fi API](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/wifi.html),
[WiFiUDP für Arduino 2.0.17](https://github.com/espressif/arduino-esp32/blob/2.0.17/libraries/WiFi/src/WiFiUdp.h).
