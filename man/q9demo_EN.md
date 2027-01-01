# q9demo

Show the Pi 400 window demonstration.

## Usage

```text
q9demo [--trace]
```

## Options

| Option | Description |
|--------|-------------|
| `--trace` | Print progress messages (useful from the USB serial shell). |

## Description

`q9demo` takes over all four HDMI windows for about a minute. It runs four games with scripted moves, overlaps them with command output (`procs`, `mdir`, `list`, `ident`), shows each game full screen and finally returns to 80×24 on `/term`. Start it from an idle desktop.
