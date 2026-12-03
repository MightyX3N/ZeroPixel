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
