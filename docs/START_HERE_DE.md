# KairoPad – Start hier (Deutsch)

[English version](START_HERE_EN.md)

## Projektziel

KairoPad wandelt Eingaben einer direkt an der PS4 angeschlossenen USB-Tastatur und Maus in virtuelle DS4-Eingaben um. Das Projekt ist nicht auf ein einzelnes Spiel festgelegt. Die Mapping-Engine bleibt game-agnostisch; unterschiedliche Belegungen gehören in Profildaten.

## Aktueller Stand

- PS4-native Tastaturabfrage über `libSceKeyboard`.
- PS4-Mausabfrage über `libSceMouse`.
- USB-HID-Usage-Normalisierung für Tastatureingaben.
- Eingebautes deutsches QWERTZ-Profil mit WASD-Bewegung und Pfeiltasten für das D-Pad.
- Mausbewegungen werden auf den rechten Analogstick des virtuellen DS4 umgesetzt. Das ist kein Raw-Input-Durchreichen an das Spiel.
- Lokal ladbares Schema-v3-`default.json` mit eingebautem C-Fallback, wenn die Datei fehlt oder ungültig ist.
- KPAD-v1-UDP-Verbindung zwischen GoldHEN-PRX und separat gestarteter Virtual-DS4-System-Payload.
- Der Maintainer berichtet von vier stabilen Spielstunden in GTA V (PS4) auf PS4 Slim FW 14.00 / GoldHEN v2.4b18.14. Weitere Spiele und Systemübergänge müssen separat getestet werden.

## Host-Tests

```sh
make clean
make test
```

Die Tests benötigen keine PS4-SDK-Dateien. Sie decken Mapper, Pfeiltasten/D-Pad, Profilvalidierung, JSON- und Datei-Loader, IPC, Lifecycle, GameDetector, UpdateChecker und Safe-RTLD-Grenzen ab.

## Profile

Das eingebaute Profil liegt in `src/profiles/warzone_qwertz.c`. Die JSON-Variante ist `profiles/default.json`.

Der PS4-Adapter sucht die optionale Datei hier:

```text
/data/KairoPad/profiles/default.json
```

Der Ordner wird von diesem Profil-Adapter nicht automatisch angelegt. Ist die Datei nicht vorhanden, verwendet KairoPad das eingebaute C-Profil. Der aktuelle PRX lädt nur das universelle Standardprofil; eine automatische Auswahl von GTA-/anderen Spielprofilen ist noch nicht integriert.

## PS4-Betrieb (Überblick)

1. Den Input-Bridge-PRX als globalen `[default]`-Eintrag in GoldHEN `plugins.ini` eintragen.
2. Den separaten Virtual-DS4-Payload manuell über den GoldHEN Payload Loader starten.
3. Beide Komponenten kommunizieren lokal über UDP-Port `3233`.
4. Den Payload bei Bedarf über `/data/KairoPad.stop` stoppen.

Der ELF-Payload gehört nicht in `plugins.ini`. Die vollständigen Toolchain- und Build-Schritte stehen in [`BUILDING_PS4.md`](BUILDING_PS4.md).

## Kompatibilität

Ein erfolgreicher Test in GTA V beweist keine universelle Kompatibilität. Weitere Titel, Systemmenüs, Quick Menu, Suspend/Resume und echtes Schließen eines Spiels müssen jeweils dokumentiert getestet werden. Siehe [`GAME_COMPATIBILITY.md`](GAME_COMPATIBILITY.md) und [`COMPATIBILITY_TEST_PLAN.md`](COMPATIBILITY_TEST_PLAN.md).
