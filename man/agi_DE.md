# agi

Spielt AGI-v2-Abenteuerspiele (Pi-400-HDMI-Konsole).

## Aufruf

```text
agi [spiel]
agi --smoke spiel
```

## Optionen

| Option | Beschreibung |
|--------|--------------|
| *(keine)*, `bayou` | Bayou Crossing, ein eigenes Q9-Spiel. |
| `dept` | Adventure Department von Monotio. |
| `spiel` | Ein weiteres installiertes Spiel, etwa `kq3` (nur mit selbst gepackten Spieldateien). |
| `--smoke spiel` | 130 Takte ohne Tastatureingabe als Startprüfung. |

## Beschreibung

`agi` läuft auf `/term` oder in einem interaktiven WINMAN-Fenster mit 320×200-Grafik. Bewegt wird mit den Cursortasten; dieselbe Richtung noch einmal hält an. Befehle wie LOOK, HELP oder QUIT eintippen und mit Return abschließen. Return schließt auch Meldungen. Strg-Q beendet das Spiel. Ton kommt über `/snd`, wenn das Spiel ihn anfordert.

Sierra-Spieldaten gehören nicht zu Q9; solche Spiele brauchen eigene Dateien, die auf dem Mac mit `agipack.py` gepackt werden.

## Beispiele

```text
agi
agi dept
```
