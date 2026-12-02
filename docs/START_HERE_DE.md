# KairoPad – Start hier (Deutsch)

## Was ist jetzt enthalten?

Dieser erste Stand ist ein sauberer, unabhängiger Projektstart. Er enthält bereits die plattformunabhängige Warzone-inspirierte QWERTZ-Mapping-Logik und Host-Tests. Der PS4-Gerätezugriff und die virtuelle DS4-Ausgabe kommen erst danach, wenn die konkreten API-Deklarationen im installierten OpenOrbis-/GoldHEN-SDK verifiziert wurden.

## Unter Kali/WSL entpacken

1. `KairoPad-0.1.0-dev.zip` aus dem Downloadordner in deinen Arbeitsordner kopieren.
2. Im Terminal ausführen (Pfad bei Bedarf anpassen):

```bash
cd "/mnt/c/Users/lenovo AIO/Desktop/ps4shit/alles für maus und key"
unzip -o "/mnt/c/Users/lenovo AIO/Downloads/KairoPad-0.1.0-dev.zip"
cd KairoPad
```

## Ersten Test starten

```bash
make test
```

Erwartete letzte Zeile:

```text
KairoPad host tests: all tests passed
```

Diese Tests prüfen nur die gemeinsame Mapping-Logik auf dem PC. Sie testen noch keine PS4-Tastatur, PS4-Maus oder virtuelle DS4.

## Git-Repository initialisieren

Wenn die Host-Tests erfolgreich sind:

```bash
git init -b main
git add .
git commit -m "Initial KairoPad development scaffold"
git status --short --branch
```

Noch kein `git push`: Zuerst wird lokal entwickelt und die PS4-Backend-Architektur sauber dokumentiert. Vor einem öffentlichen Upload persönliche Logs, lokale Pfade, IP-Adressen und SDK-/Konsolendateien ausschließen.

## Warzone-Profil

Das erste Profil liegt unter `profiles/warzone_qwertz.json`. Es ist ein Startpunkt. Vor dem Spielen müssen Aktionen und Empfindlichkeit pro Titel geprüft und bei Bedarf angepasst werden. `R` und `F` teilen sich vorerst Square, weil die Controller-Aktion kontextabhängig ist.

## BO3 funktioniert, GTA V nicht

Das ist aktuell nur eine Beobachtung aus dem alten D3vilPS4-Prototyp. KairoPad übernimmt keine ungeprüfte Erklärung. Der Testplan misst künftig Eingabe, Mapping, IPC, virtuellen Controller, User-Zuordnung und Spielreaktion getrennt. Damit können wir erkennen, in welcher Schicht sich BO3 und GTA V unterscheiden.
