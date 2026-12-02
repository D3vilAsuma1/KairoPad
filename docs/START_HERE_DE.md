# KairoPad – Start hier (Deutsch)

## Projektziel

KairoPad soll eine lokal an der PS4 angeschlossene USB-Tastatur und Maus in normale virtuelle DS4-Eingaben umwandeln. Es ist ausdrücklich nicht auf Black Ops III oder GTA V begrenzt. Die Mapping-Engine kennt keine Spiele und keine CUSA-IDs.

## Aktueller Stand

- Plattformunabhängiger C11-Mapping-Core.
- 256-Bit-Tastaturzustand auf Basis von USB-HID-Usage-IDs.
- Datengetriebenes Warzone-inspiriertes QWERTZ-Profil.
- Host-Tests für Bewegung, Buttons, Maus, alternative Profile und ungültige Konfigurationen.
- PS4-USB- und Virtual-DS4-Backends sind noch nicht implementiert.

## Host-Tests

```sh
make clean
make test
```

Die Tests laufen auf Kali/Linux und benötigen keine PS4-SDK-Dateien.

## Profil und QWERTZ

Das Profil liegt als gut lesbare Referenz in `profiles/warzone_qwertz.json`; die entsprechende C-Konfiguration ist `src/profiles/warzone_qwertz.c`. Der Mapper verwendet HID Keyboard/Keypad Usage IDs (Usage Page 0x07), also physische Tastatur-Usages statt lokalisierter Zeichen. Die JSON-Datei wird momentan noch nicht zur Laufzeit geparst.

## Spielkompatibilität

BO3 und GTA V sind nur erste Vergleichstitel aus dem alten Prototyp. Unser Ziel ist breite Kompatibilität mit PS4-Spielen. Wir testen dieselbe Eingabekette über das Systemmenü sowie verschiedene Shooter, Open-World-, Renn- und RPG-Spiele. Der Core bleibt dabei universell; Abweichungen werden gemessen und dokumentiert.

Siehe `docs/GAME_AGNOSTIC_DESIGN.md` und `docs/COMPATIBILITY_TEST_PLAN.md`.
