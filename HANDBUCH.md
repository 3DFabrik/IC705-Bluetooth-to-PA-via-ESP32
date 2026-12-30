# Handbuch: IC-705 → XPA125B Steuergerät

Dieses Gerät verbindet einen ICOM IC-705 per Classic Bluetooth mit einer PA, zum Beispiel der XIEGU XPA125B oder der Micro PA50. Ein LilyGO TTGO T-Display v1.1 liest Frequenz, Betriebsart, Filter, Sendeleistung und RX/TX über CI-V, schaltet die PA-PTT und stellt die Bandspannung nach dem XIEGU-Protokoll.

Die Steuerung erfolgt ohne PC. Anzeige, Tasten und eine kleine Weboberfläche reichen für den Betrieb.

## Sicherheit

- Die PA darf höchstens mit der vom Hersteller genannten Eingangsleistung angesteuert werden. Bei XPA125B und Micro PA50 sind das **5 W**. Die Anzeige der IC-705-Leistung wird deshalb farblich gewarnt.
- PTT und Bandspannung gehören über eine geeignete Anpassung an die PA. Die XPA125B und die Micro PA50 schalten PTT, wenn der PTT-Anschluss gegen Masse gezogen wird. Die Firmware legt die PTT-Ausgänge bei TX auf **HIGH**. Ohne Invertierung oder Optokoppler darf GPIO deshalb nicht direkt auf einen L-aktiven PTT-Eingang.
- Masse von ESP32 und PA müssen für die Bandspannung gemeinsam sein.
- Fällt die Bluetooth- bzw. CI-V-Verbindung aus, schaltet das Steuergerät die PTT nach 5 Sekunden auf RX.
- Bluetooth, WLAN und PA-Steuerung ersetzen keine eigene Prüfung von Band, Leistung und Antenne.
- Nutzung auf eigene Verantwortung, nur im Amateurfunk.

## Voraussetzungen

- ICOM IC-705 mit Classic Bluetooth
- LilyGO TTGO T-Display **v1.1** (ESP32 mit Classic Bluetooth; ESP32-S3 und reine BLE-Module funktionieren nicht)
- PA mit PTT-Eingang; für automatische Bandumschaltung eine PA mit XIEGU-Bandspannung, zum Beispiel XPA125B oder Micro PA50
- USB-Kabel für Stromversorgung und Firmware-Update
- Für das Flashen einer fertigen Binary: Python mit `esptool` oder das Espressif Flash Download Tool

Am IC-705 muss Bluetooth eingeschaltet und CI-V über Bluetooth nutzbar sein. Der Gerätename des Steuergeräts ist **ESP32-XPA125B**.

## Anschlüsse am TTGO

| Funktion | GPIO | Hinweis |
|---|---|---|
| PTT allgemein | 17 | HIGH bei TX, LOW bei RX |
| PTT HF | 26 | nur aktiv auf KW/6 m |
| PTT VHF | 33 | nur aktiv auf 2 m |
| PTT UHF | 32 | nur aktiv auf 70 cm |
| Bandspannung | 27 | PWM, 0…3,3 V entsprechend 0…1023 |
| Koaxrelais HF / VHF-UHF | 25 | LOW = HF, HIGH = VHF/UHF |
| Obere Taste | 35 | rechts neben dem Display, oben |
| Untere Taste | 0 | rechts neben dem Display, unten; zugleich BOOT |

Die Displaylage ist quer: USB typischerweise links, die beiden Tasten rechts übereinander.

### XPA125B

Die ACC-Buchse der PA ist Mini-DIN-6. PTT ist L-aktiv. Bandspannung und Masse anschließen. Die Firmware erzeugt die Bandspannung für 160 m bis 6 m. Auf 2 m und 70 cm wird die Bandspannung auf 0 V gesetzt; diese Bänder liegen außerhalb des XPA125B-Bereichs.

![XPA125B ACC Mini-DIN-6 mit Pinbelegung](handbuch/stecker-minidin.png)

| Pin | Signal | Anschluss |
|---|---|---|
| 1 | NC bzw. VCC | nicht verwenden |
| 2 | PTT, L-aktiv | über PTT-Anpassung, gegen Masse = TX |
| 3 | Bandspannung | GPIO 27, 0…3,3 V |
| 4 | ALC | nicht verwendet |
| 5 | NC | nicht verwenden |
| 6 | GND | gemeinsame Masse |

Ältere PA-Handbücher nennen Pin 1 NC, neuere VCC. Dieses Steuergerät nutzt Pin 1 nicht. PTT nur gegen Masse schalten. Ab 3,2 V an Pin 2 wird die PA beschädigt. Vor dem Anschluss die Belegung mit dem Messgerät prüfen.

### Micro PA50

Klinke 3,5 mm auf der Rückseite:

- Spitze: PTT, L-aktiv
- Ring: Bandspannung
- Schaft: Masse

![Micro PA50 Klinkenstecker 3,5 mm mit Pinbelegung](handbuch/stecker-klinke.png)

Mit gestecktem Klinkenstecker sind RF-VOX und die manuelle Bandwahl der PA abgeschaltet. Die PA muss auf das XIEGU-Protokoll stehen: FN-Taste mehrfach drücken, bis **XIEGU** erscheint. Die Micro PA50 arbeitet nur von 80 m bis 10 m; 160 m und 6 m werden von der PA selbst umgangen.

## Firmware flashen

Fertige Dateien liegen unter den [GitHub-Releases](https://github.com/3DFabrik/IC705-Bluetooth-to-PA-via-ESP32/releases). PlatformIO ist dafür nicht nötig.

| Datei | Verwendung | Flash-Adresse |
|---|---|---|
| `IC705-XPA125B.bin` | Erstinstallation oder Wiederherstellung | `0x0` |
| `firmware.bin` | Update eines bereits eingerichteten Geräts | `0x10000` |

Das Komplettimage überschreibt den gesamten Flash. Gespeicherte Werte wie WLAN, Bandkorrekturen und die Bluetooth-Adresse der IC-705 gehen dabei verloren. Ein Update mit `firmware.bin` lässt diese Werte stehen.

1. TTGO per USB an den PC anschließen. In Windows erscheint ein COM-Port, oft über einen CH9102- oder CP2104-Treiber.
2. Python installieren und einmalig `python -m pip install esptool` ausführen.
3. Erstinstallation, Port anpassen:

```
python -m esptool --chip esp32 --port COM9 --baud 460800 write_flash 0x0 IC705-XPA125B.bin
```

4. Update eines schon laufenden Geräts:

```
python -m esptool --chip esp32 --port COM9 --baud 460800 write_flash 0x10000 firmware.bin
```

Wenn der Flashvorgang nicht startet, die untere Taste **BOOT** gedrückt halten, USB neu stecken und die Taste erst loslassen, wenn `esptool` die Verbindung hat. Nach dem Schreiben startet das Display neu.

Wer die Firmware selbst baut, nutzt PlatformIO: `pio run` erzeugt dieselben Dateien in `dist/`, `pio run -t upload` schreibt sie direkt auf den angeschlossenen TTGO.

## Erstinbetriebnahme

1. TTGO per USB versorgen. Das Display startet und zeigt zunächst **OFFLINE**.
2. Am IC-705 Bluetooth einschalten und nach **ESP32-XPA125B** suchen bzw. das bereits gekoppelte Gerät verbinden. Zum erneuten Koppeln die Bluetooth-Seite des Steuergeräts öffnen und die untere Taste kurz drücken.
3. Nach erfolgreicher Verbindung zeigt das Display **BT CAT**, Frequenz, Band, Mode, Filter und **RX** bzw. **TX**.
4. Beim ersten Mal merkt sich das Steuergerät die Bluetooth-Adresse der IC-705. Nach einem Neustart wartet es kurz auf die Verbindung vom Funkgerät und baut die Verbindung danach selbst wieder auf.

Wenn die IC-705 ausgeschaltet ist oder die Verbindung fehlt, erscheint wieder der Offline-Hinweis.

## Display

Oben stehen **IC705**, ein WLAN-Punkt, der Bluetooth-Status und die ungefähre Sendeleistung der IC-705.

| WLAN-Punkt | Bedeutung |
|---|---|
| grau | WLAN aus |
| cyan | Access Point |
| gelb | verbindet mit dem Heimnetz |
| grün | Heimnetz verbunden |
| orange | Heimnetz fehlgeschlagen, Access Point als Rückfall |

Die Leistung kommt aus der CI-V-Leistungseinstellung der IC-705 und wird als Wert bis etwa 10.0W angezeigt. Über etwa 4 W wird der Wert gelb, über etwa 5 W orange.

Darunter steht die Frequenz im gleichen Punktformat wie an der IC-705, zum Beispiel `14.074.00`. Der Frequenzblock hat einen dunkelblauen Hintergrund. Darunter folgen Band, Mode mit Filter und rechts **RX** grün bzw. **TX** rot.

Die übrigen Schriften der Hauptseite sind weiß. **BT CAT** bleibt grün. Die Leistung bleibt weiß, gelb oder orange.

Die Anzeige lässt rechts und unten etwas Rand, damit ein knapper Gehäuseausschnitt nichts abschneidet.

### Hauptseite

![Hauptseite bei RX, 20 m, 14.074.00](handbuch/seite-haupt.png)

Ohne Bluetooth-Verbindung erscheint der Offline-Hinweis.

![Offline-Hinweis ohne Bluetooth-Verbindung](handbuch/seite-offline.png)

### WLAN-Seite

![WLAN-Seite im Access-Point-Betrieb](handbuch/seite-wlan.png)

### Bluetooth-Seite

![Bluetooth-Seite im verbundenen Zustand](handbuch/seite-bt.png)

Nach kurzem Druck auf die untere Taste erscheint **Pairing**. Wenn die IC-705 einen Code sendet, steht derselbe sechsstellige Code auf dem Display.

![Bluetooth-Seite während des Pairings](handbuch/seite-bt-pairing.png)

![Bluetooth-Seite mit Pairing-Code](handbuch/seite-bt-code.png)

## Tasten

Langer Tastendruck bedeutet etwa 1,5 Sekunden.

| Taste | kurz | lang |
|---|---|---|
| oben (GPIO 35) | Seiten wechseln: Hauptanzeige → WLAN → Bluetooth | Access Point ↔ Heimnetz |
| unten (GPIO 0) | auf der Bluetooth-Seite: neu pairen | WLAN ein/aus |

Die WLAN-Seite schließt sich nach 8 Sekunden von selbst. Sie zeigt WLAN-Art, SSID, IP-Adresse, im Access-Point-Betrieb das Passwort, im Heimnetz die Adresse `http://xpa125b.local`, Bandspannung und DAC-Wert.

Die Bluetooth-Seite bleibt offen, bis die obere Taste wieder zur Hauptanzeige wechselt oder eine neue Bluetooth-Verbindung zustande kommt. Sie zeigt Verbindungsstatus, gespeicherte MAC-Adresse der IC-705 und den Gerätenamen **ESP32-XPA125B**. Nach erfolgreicher Verbindung wechselt die Anzeige selbst auf die Hauptseite.

Ein kurzer Druck auf die untere Taste startet das Pairing neu. Das Steuergerät trennt die aktuelle Verbindung, löscht die bisherige Kopplung und wartet etwa 90 Sekunden als sichtbares Bluetooth-Gerät. An der IC-705 **ESP32-XPA125B** suchen und verbinden. Falls das Funkgerät einen sechsstelligen Code zeigt, erscheint derselbe Code auf dem Display. Den Code an der IC-705 bestätigen. Die bisherige MAC bleibt gespeichert, bis eine neue Verbindung zustande kommt. Wenn die IC-705 das Steuergerät noch unter dem alten Eintrag führt, diesen Eintrag am Funkgerät löschen und erneut suchen.

## WLAN und Weboberfläche

Werkseinstellung nach dem ersten Start:

- Betriebsart: Access Point
- SSID: `ESP32-XPA125B`
- Passwort: `12345678`
- Adresse: `http://192.168.4.1`

Mit dem Handy oder PC in dieses WLAN gehen und die Adresse im Browser öffnen. Die Seite zeigt Live-Daten, Bandspannung, PTT-Zweig und Relaisstellung.

Im Heimnetz-Betrieb muss zuerst eine SSID gespeichert sein. Kommt innerhalb von 15 Sekunden keine Verbindung zustande, schaltet das Gerät auf den Access Point zurück. Dann ist die Seite wieder unter `http://192.168.4.1` erreichbar. Im verbundenen Heimnetz gilt zusätzlich `http://xpa125b.local`.

In der Weboberfläche lassen sich ändern:

- WLAN-Art: Access Point, Heimnetz oder aus
- Name und Passwort des Access Points; das Passwort braucht mindestens 8 Zeichen
- SSID und Passwort des Heimnetzes
- Korrektur der Bandspannung je Band von −500 mV bis +500 mV

Korrekturen werden gespeichert. Während des Sendens wird eine neue Bandspannung erst nach dem Zurückschalten auf RX gesetzt. **Standardwerte (DL1BZ)** stellt die hinterlegten Korrekturen wieder her.

Die Nennspannungen der XPA125B sind:

| Band | Basis |
|---|---|
| 160 m | 230 mV |
| 80 m | 460 mV |
| 60 m | 690 mV |
| 40 m | 920 mV |
| 30 m | 1150 mV |
| 20 m | 1380 mV |
| 17 m | 1610 mV |
| 15 m | 1840 mV |
| 12 m | 2070 mV |
| 10 m | 2300 mV |
| 6 m | 2530 mV |

Zielspannung = Basis + Korrektur. Der PWM-Wert folgt `DAC = Ziel_mV × 1024 / 3300`.

## Band, PTT und Relais

Die Firmware liest die Frequenz der IC-705 und ordnet sie einem Band zu. Außerhalb der hinterlegten Bereiche erscheint **Out**.

- unter 60 MHz: HF-PTT an GPIO 26, Relais GPIO 25 LOW
- 144…148 MHz: VHF-PTT an GPIO 33, Relais HIGH
- 430…470 MHz: UHF-PTT an GPIO 32, Relais HIGH

GPIO 17 folgt RX/TX unabhängig vom Band. Für eine einzelne XPA125B reicht in der Regel ein PTT-Weg plus Bandspannung und gemeinsame Masse. Die zusätzlichen PTT-Ausgänge und das Relais sind für eine HF/VHF/UHF-Umschaltung vorgesehen.

Die RX/TX-Erkennung nutzt den schnellen CI-V-Weg der IC-705 (`fastPTT`). Trotzdem bleibt eine kleine Verzögerung zwischen Funkgerät und PA. Vor dem ersten Sendebetrieb mit PA prüfen, dass die PA erst sendet, wenn die PTT wirklich anliegt, und dass die IC-705-Leistung zur PA passt.

Fällt Bluetooth aus oder bleibt die CI-V-Verbindung länger als die interne Antwortzeit tot, startet ein Failsafe. Bleibt die Verbindung 5 Sekunden weg, gehen alle PTT-Ausgänge auf RX. Kommt die Verbindung vorher zurück, bleibt die PTT unverändert, bis die IC-705 wieder RX/TX meldet.

## Typischer Betrieb

1. PA, Antenne und Steuergerät einschalten.
2. IC-705 einschalten und warten, bis **BT CAT** erscheint.
3. Band und Frequenz am Funkgerät wählen. Bandanzeige und Bandspannung folgen automatisch.
4. Senden. Das Display wechselt von **RX** auf **TX**, die PTT der PA wird gesetzt.
5. Bei Bedarf die Weboberfläche öffnen und die Bandspannung nachziehen, falls die PA das Band nicht sicher erkennt.

## Störungen

**Display bleibt OFFLINE**  
Bluetooth an der IC-705 prüfen. Das Steuergerät muss als **ESP32-XPA125B** sichtbar bzw. gekoppelt sein. Nach dem Einschalten einige Sekunden warten, weil der Wiederverbindungsversuch erst nach der Startphase kommt. Hilft das nicht, an der IC-705 die Bluetooth-Verbindung einmal manuell starten. Für ein neues Pairing mit der oberen Taste zur Bluetooth-Seite wechseln und die untere Taste kurz drücken.

**Keine Webseite**  
Einmal kurz die obere Taste drücken, bis die WLAN-Seite erscheint. Dort stehen SSID und IP. Im Access Point mit `ESP32-XPA125B` verbinden und `http://192.168.4.1` öffnen. Wenn WLAN aus ist, untere Taste etwa 1,5 Sekunden halten.

**Heimnetz verbindet nicht**  
SSID und Passwort in der Weboberfläche prüfen. Nach dem Timeout fällt das Gerät auf den Access Point zurück. Von dort die Daten korrigieren.

**PA schaltet Band oder PTT nicht**  
Gemeinsame Masse, XIEGU-Protokoll der PA, PTT-Polarität und Bandspannung prüfen. Die Korrekturwerte in der Weboberfläche bandweise anpassen. Auf 2 m und 70 cm liefert die Firmware keine XIEGU-Bandspannung.

**Leistungsanzeige gelb oder orange**  
Die IC-705-Leistung ist für die PA zu hoch. Sendeleistung am Funkgerät reduzieren, bevor die PA angesteuert wird.

## Firmware

Das Projekt wird mit PlatformIO für das Board `lilygo-t-display` gebaut. Der serielle Monitor läuft mit 115200 Baud. Quelltexte liegen in `CIV_template/`. Fertige Binaries und die Flash-Befehle stehen unter [Firmware flashen](#firmware-flashen).

Wichtige Dateien:

- `CIV_template.ino` – CI-V und Bluetooth-Start
- `z_userprog.ino` – Display, PTT, Bandspannung, Relais
- `zz_webui.ino` – Tasten, Seiten, WLAN, Weboberfläche
- `zz_btlink.ino` – Bluetooth-Wiederverbindung und Pairing
- `web_ui.h` – Webseite

Einstellungen wie WLAN, Korrekturwerte und die Bluetooth-Adresse der IC-705 bleiben im Flash gespeichert.
