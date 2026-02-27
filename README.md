# Weather Widget

Displays current weather conditions fetched from [Open-Meteo](https://open-meteo.com/). Search by city name, toggle between °C and °F. No API key required.

## Requirements

- Linux
- Qt 6.2+ (Widgets, Network)
- CMake 3.21+
- C++20 compiler
- [`widget-sdk`](https://github.com/duh-dashboard/widget-sdk) installed
- Internet connection

## Build

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=~/.local
cmake --build build
cmake --install build --prefix ~/.local
```

The plugin installs to `~/.local/lib/dashboard/plugins/`.

## Configuration

| Setting | Description |
|---|---|
| **City** | Search for any city by name; coordinates are cached automatically |
| **Unit** | Toggle between °C and °F in the widget UI |

## Notes

- Uses the Open-Meteo geocoding and forecast APIs — no account or API key needed.
- Coordinates are cached via `serialize`/`deserialize` to avoid repeated geocoding lookups.

## License

GPL-3.0-or-later — see [LICENSE](LICENSE).
