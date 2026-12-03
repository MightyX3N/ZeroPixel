# ZeroPixel

ZeroPixel runs in Docker on a NAS and manages Ulanzi TC001 pixel clocks that run the AWTRIX 3 firmware.

- **Accurate clock.** The time comes from the NAS, which is NTP-synced. ZeroPixel draws the clock and sends a new frame on each second, adjusted for network delay. The clock's own time is never used, so it can't drift.
- **Apps.** Clock (4 styles), date, text, weather, Minecraft server, Source/GMod server, Jellyfin now playing, any JSON API value, and countdown.
- **Plugins.** You can write your own apps in JavaScript from the web UI, or drop `.js` files into `/data/plugins`.
- **Icon editor.** Draw 8×8 icons, or import an image and have it scaled down to 8×8.
- **Notifications API.** Anything on your network can send a message to the clocks with `POST /api/notify` or `GET /api/notify?text=...`.
- **Live view.** The web UI mirrors the screen live and shows battery, Wi-Fi, temperature, humidity and light. It also has controls for brightness, power, app order and all display settings.

## Requirements
Flash the TC001 with AWTRIX 3 from <https://blueforcer.github.io/awtrix3/#/flasher>, then connect it to your Wi-Fi.

## Run with Docker
The image is built automatically on every push to `main` (amd64 + arm64):
```
ghcr.io/mightyx3n/zeropixel:latest
```
Use the included `docker-compose.yml` (host networking, page on port `8090`). In ZeroOS, paste it as your own app and set the page to port 8090.
```bash
docker compose up -d
```
Open `http://<nas-ip>:8090`. Settings, icons and plugins are stored in `./data`.

Set `TZ` in `docker-compose.yml` to your time zone. Each clock app can also have its own time zone.

To build it yourself instead: `docker build -t zeropixel .`

## Run without Docker (Windows / Linux)
Requires Node.js 20 or newer.
```bash
npm install
npm start
```

## Fixing the drifting clock
Open the clock in ZeroPixel and press **Fix the clock**. This turns off AWTRIX's built-in time app, puts the ZeroPixel clock first in the rotation, and reboots the clock.

Every app ZeroPixel sends has a lifetime. If the container stops, the clock removes those apps after a short while instead of showing a frozen time.

## Clock firmware (optional)
`firmware/clock` is ZeroPixel's own firmware for the TC001. It replaces AWTRIX and runs on its own: it syncs the time over the internet, runs the built-in apps (clock, date, text, weather, countdown, JSON values, Minecraft and Source servers, sensors), and has its own web page and HTTP API at `http://<clock-ip>/`. The NAS app finds it automatically and sends plugin apps and notifications to it.

GitHub builds it on every change. The files are in the [firmware-latest release](https://github.com/MightyX3N/ZeroPixel/releases/tag/firmware-latest):
- `zeropixel-clock.bin`: the firmware. Upload it on the clock's page (Update tab), or with the Ulanzi updater on a stock clock.
- `zeropixel-test-ota.bin`: a minimal test firmware with only Wi-Fi and an updater.

API: `POST /api/notify` and `GET /api/notify?text=...` send notifications. `POST /api/custom?name=x` with `{pixels:[256]}` or `{text, icon, color}` adds an app (an empty body removes it). `GET /api/stats`, `/api/state` and `/api/screen` read the clock. `POST /api/settings`, `/api/apps/save`, `/api/power`, `/api/nextapp` and `/api/switch` control it.
