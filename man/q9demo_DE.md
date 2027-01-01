# q9demo

Zeigt die Fenster-Vorführung des Pi 400.

## Aufruf

```text
q9demo [--trace]
```

## Optionen

| Option | Beschreibung |
|--------|--------------|
| `--trace` | Gibt Fortschrittsmeldungen aus (nützlich von der seriellen USB-Shell). |

## Beschreibung

`q9demo` übernimmt für etwa eine Minute alle vier HDMI-Fenster. Es lässt vier Spiele mit vorgegebenen Zügen laufen, überlagert sie mit Befehlsausgaben (`procs`, `mdir`, `list`, `ident`), zeigt jedes Spiel im Vollbild und kehrt zum Schluss zu 80×24 auf `/term` zurück. Am besten von einem leeren Desktop starten.
