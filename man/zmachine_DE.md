# zmachine

Spielt Textabenteuer im Z-Machine-Format Version 3.

## Aufruf

```text
zmachine [geschichte]
```

## Optionen

| Option | Beschreibung |
|--------|--------------|
| *(keine)* | Beacon, ein kurzes eigenes Abenteuer. |
| `geschichte` | Ein Name wie `raakatu` (gelesen aus `/dd/GAMES/<name>.z3`) oder ein vollständiger Pfad. |

## Beschreibung

Befehle eintippen und mit Return abschließen. `#status` zeigt Ort und Punktestand, `#quit` beendet das Spiel. SAVE und RESTORE halten je Geschichte einen Spielstand als `zXXXXXXXX.sav` im aktuellen Datenverzeichnis. Der Text passt sich der Terminalbreite an.

## Beispiele

```text
zmachine
zmachine raakatu
```
