# agi

Play AGI v2 adventure games (Pi 400 HDMI console).

## Usage

```text
agi [game]
agi --smoke game
```

## Options

| Option | Description |
|--------|-------------|
| *(none)*, `bayou` | Bayou Crossing, an original Q9 game. |
| `dept` | Adventure Department by Monotio. |
| `game` | Another installed game, for example `kq3` (only with locally packed game files). |
| `--smoke game` | Run 130 cycles without keyboard input as a start-up check. |

## Description

`agi` runs on `/term` or in an interactive WINMAN window with 320×200 graphics. Move with the cursor keys; pressing the same direction again stops. Type commands such as LOOK, HELP or QUIT and press Return. Return also closes messages. Ctrl-Q ends the game. Sound plays on `/snd` when the game requests it.

No Sierra game data is part of Q9; such games need your own files, packed on the Mac with `agipack.py`.

## Examples

```text
agi
agi dept
```
