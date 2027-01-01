# zmachine

Play text adventures in Z-machine version 3 format.

## Usage

```text
zmachine [story]
```

## Options

| Option | Description |
|--------|-------------|
| *(none)* | Beacon, a short original adventure. |
| `story` | A name such as `raakatu` (read from `/dd/GAMES/<name>.z3`) or a full path. |

## Description

Type your commands and press Return. `#status` shows location and score, `#quit` ends the game. SAVE and RESTORE keep one checkpoint per story as `zXXXXXXXX.sav` in the current data directory. The text adapts to the terminal width.

## Examples

```text
zmachine
zmachine raakatu
```
