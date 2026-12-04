# Spotify-Diy-Thing

Something similar to the [Spotify Car Thing](https://carthing.spotify.com/), built with a cheap ESP32 Screen. Connects to your Spotify account and displays your currently playing song with its album art, with touch controls and an animated screensaver while paused.

| Player | Screensaver |
| --- | --- |
| ![Player screen with album art, progress bar and track info](images/player.jpg) | ![Pause screensaver with drifting triangles](images/screensaver.jpg) |

**Install it from your browser: [Spotify DIY Thing web flasher](https://www.haardt.design/Spotify-Diy-Thing/)** (Chrome or Edge on desktop). See [Project Setup](#project-setup) first.

> This is a fork of [witnessmenow/Spotify-Diy-Thing](https://github.com/witnessmenow/Spotify-Diy-Thing). See [Changes in this fork](#changes-in-this-fork) for what differs from the original.

## Support the original author

This project is based on Brian Lough's original. [If you enjoy his work, please consider becoming his Github sponsor!](https://github.com/sponsors/witnessmenow/)

## Changes in this fork

### New features

- **Flat, minimal interface.** The CYD screen uses a black background with warm white text and controls. Previous and next are bare Spotify-style skip symbols that turn Spotify green while pressed. The progress bar is a white pill-shaped fill on a dark grey track. The WiFi setup and Spotify login screens use the same style, with red and yellow accents.
- **Jost font.** Title, artist, album, time and setup text use [Jost](https://github.com/indestructible-type/Jost), a geometric typeface in the Bauhaus/Futura tradition, drawn with smooth (anti-aliased) edges. Long lines end in "…". Jost is released under the [SIL Open Font License 1.1](fonts/Jost/OFL.txt), so it is free to use and embed; the license file must stay with it.
- **Touch controls on the Cheap Yellow Display.** The screen is split into zones:
  - Tap the **album cover** to play or pause.
  - Tap the **left side** (x < 120) for the previous track, or the **right side** (x > 200) for the next track.
  - Tap the **track info text** (title, artist, album) to scroll lines that are too long to fit. Long lines are shortened by default.
  - Taps on the progress bar are ignored.
  - While the screensaver is showing, any tap only wakes the screen; it doesn't press anything.
- **Pause indicator.** When playback is paused, a round white play button is drawn over the middle of the album cover, blended smoothly into the cover. It is removed when playback resumes. Tapping the cover briefly shows a green button with the action you just triggered.
- **Instant feedback.** Play/pause, next and previous update the screen immediately: the pause icon appears or disappears and the progress bar stops or resumes without waiting for Spotify. If the request fails, the screen goes back to the real state. Removing the pause icon restores the saved pixels under it rather than redrawing the whole cover.
- **Smoother progress bar with time.** The progress bar is drawn in an off-screen buffer, so it doesn't flicker. The end of the fill is placed with 1/16-pixel precision and anti-aliased, and the bar is checked every 50 ms, so it glides instead of moving in whole-pixel steps. Elapsed and total time (for example `1:23 / 3:45`) are shown in the middle of the bar. The time is drawn in Jost with smooth edges: black over the white part of the bar, white over the grey part.
- **Screensaver.** After 6 minutes of pause (or nothing playing) without a touch, the screen switches to an animated screensaver: 14 irregular triangles drift and spin at different speeds and slowly grow, joined by a faint web of lines between nearby corners. Lines and triangle edges are anti-aliased at sub-pixel positions. It runs at about 30 fps and only sends the changed parts of the screen to the display. Tap the screen to return to the player; starting playback from another device (for example the Spotify app on a PC) also wakes it within about 2 seconds. The delay is `screensaverDelay` in [spotifyLogic.h](SpotifyDiyThing/spotifyLogic.h); the look (number of shapes, speeds, line length, sizes) is set in [screensaver.h](SpotifyDiyThing/screensaver.h).
- **HTTPS Spotify callback.** Spotify no longer accepts plain-HTTP redirect URIs for non-loopback addresses, so the device now handles the OAuth callback over HTTPS on port 443 with a locally generated self-signed certificate. See [HTTPS Spotify callback](#https-spotify-callback).
- **Wokwi simulation.** A Wokwi setup lets you run the CYD firmware's display output in VS Code without hardware. See [Wokwi display simulation](#wokwi-display-simulation).

### Reliability improvements

- **All network traffic in the background.** Polling (every 2 seconds, or 10 seconds after repeated errors), play/pause, next/previous and album-art downloads all run on a separate FreeRTOS task on the ESP32's other core (core 0, next to WiFi). The main loop on core 1 only draws and handles touch input, so neither the player nor the screensaver stutters while waiting for Spotify. The Spotify library is given a network client that sleeps while waiting for data instead of busy-waiting, which keeps core 0's watchdog happy.
- **No flicker from out-of-date responses.** Responses from polls that started before your latest tap are ignored. For a moment after play/pause, a conflicting state from Spotify is double-checked rather than shown, so the pause icon doesn't flicker.
- **Faster track changes.** The device polls shortly after next/previous, and as soon as a song ends, rather than waiting for the next regular poll.
- **More robust album art.** The old cover stays on screen until the new one has fully downloaded, then the two are swapped. Missing or partial image lists no longer cause crashes. A suitable available image size is chosen for each display, over-long URLs are rejected safely, and failed downloads are retried with increasing delays (2 s up to 30 s).
- **Resume after a long pause.** After playback has been paused for a while (for example on a PC), Spotify no longer treats that device as active, and a plain play command fails with "No active device". If play fails, the device looks up your Spotify devices and transfers playback to the active one, or else the first one it can control, so tapping the cover still resumes the music.
- **WiFi recovery.** If WiFi stays disconnected for 30 seconds, the device forces a reconnect.
- **Safer config handling.** Client ID, client secret and refresh token strings are always null-terminated after being read from the config portal.

### Security

- Secrets are no longer printed to the serial monitor. The refresh token and the full JSON config are no longer logged.
- A PlatformIO build script turns off `SPOTIFY_DEBUG` and `SPOTIFY_SERIAL_OUTPUT` in the SpotifyArduino library so that it doesn't log tokens.
- The generated TLS private key (`SpotifyDiyThing/tlsCredentials.h`) is in `.gitignore`.

### Build changes

- Compatible with Arduino ESP32 core 3.x. Code that only works on older cores is wrapped in version checks.
- New PlatformIO helper scripts in [scripts/](scripts/):
  - `add_network_include.py` adds the ESP32 framework's `Network` library to the include path so that `Network.h` resolves.
  - `suppress_spotify_sensitive_logs.py` patches the SpotifyArduino library:
    - Turns off its debug logging (see above).
    - Raises its network timeout from 2 s to 5 s. Longer "currently playing" responses were regularly cut off at 2 s.
    - Accepts any 2xx status for play/pause/next/previous. Spotify answers these with 200, which the library treated as a failure because it only accepted 204.
    - Sends the `play` flag of `transferPlayback` as a JSON boolean instead of a string, which the resume fallback relies on.
  - `merge_wokwi_firmware.py` creates a merged `firmware.merged.bin` after each build for Wokwi.
  - `generate_tls_credentials.py` generates the self-signed HTTPS certificate and key.
  - `generate_ui_assets.py` turns the Jost font in [fonts/Jost/](fonts/Jost/) into smooth TFT_eSPI fonts and draws the button icons, and writes them to `SpotifyDiyThing/uiAssets.h`. The generated file is checked in, so you only need to run it (with `pip install pillow fonttools`) after changing fonts, sizes or icons.
- A custom partition table ([partitions_cyd.csv](partitions_cyd.csv)) with a 2.5 MB app partition, used by the `cyd` environment.
- The CYD build defines `HSPI_HOST=SPI2_HOST`, as TFT_eSPI expects on current ESP32 platforms, and `SMOOTH_FONT` for the Jost fonts.
- Uses the `wnatth3/WiFiManager` fork of WiFiManager.

### Removed

- **NFC support.** The PN532 NFC reader integration (`nfc.h`), its library dependency and the related display messages have been removed.
- **Other build targets.** Only the single-USB Cheap Yellow Display (`cyd`) is built. The `cyd2usb` and `trinity` (LED matrix) environments, their CI steps and their web-flasher buttons have been removed. The matrix code is still in the repository but is no longer built or maintained.

### Web flasher

The [web flasher](https://www.haardt.design/Spotify-Diy-Thing/) installs this fork. GitHub Actions builds it from the latest `main` on every push and publishes it to GitHub Pages.

## Hardware Required

This fork runs on one board: the "Cheap Yellow Display" (CYD), an ESP32 with a built-in 320x240 LCD touch screen (ESP32-2432S028R, the version with a single USB port). Buy it from wherever works out cheapest for you:

- [Aliexpress\*](https://s.click.aliexpress.com/e/_DkSpIjB)
- [Aliexpress\*](https://s.click.aliexpress.com/e/_DkcmuCh)
- [Aliexpress](https://www.aliexpress.com/item/1005004502250619.htm)
- [Makerfabs](https://www.makerfabs.com/sunton-esp32-2-8-inch-tft-with-touch.html)

\* = Affiliate links from the original project

The display code sits behind an interface ([spotifyDisplay.h](SpotifyDiyThing/spotifyDisplay.h)), so another display can be added by implementing it.

## Project Setup

These steps only need to be run once.

### Step 1 - Spotify Dev Account

In order to use this project, you will need to create an application on the Spotify Developer Dashboard

- Sign into the [Spotify Developer page](https://developer.spotify.com/dashboard/login)
- Create a new application. (name it whatever you want).
- Add `https://192.168.5.177/callback/` as a Redirect URI (see [HTTPS Spotify callback](#https-spotify-callback) if you need a different IP).
- You will need the "client ID" and "client secret" from this page later in the steps

### Step 2 - Flash the Project

#### Option A: Web flasher (easiest)

1. Connect the CYD with a USB cable and open the [Spotify DIY Thing web flasher](https://www.haardt.design/Spotify-Diy-Thing/) in Chrome or Edge on a desktop computer.
2. Click **Connect**, pick the board's serial port and click **Install**. When asked, choose to erase the device if it ran other firmware before (this clears saved WiFi and Spotify settings).
3. Close anything else using the port (for example a serial monitor) first.

The web-flashed firmware expects the device at `192.168.5.177` (see Step 4). Its HTTPS certificate for the Spotify login callback is generated by the public build, so its private key is effectively public. That only matters during the one-time login on your own network, but if you'd rather use your own key, or need a different IP, use option B.

#### Option B: Build from source

Clone this fork and follow the [Code](#code) section below:

```
git clone https://github.com/jhaardt/Spotify-Diy-Thing.git
```

### Step 3 - Adding your Wifi and Spotify Details

The device is now flashed with the code, but it doesn't know what your Wifi or Spotify details are.

In order to enter your wifi details, the project will host it's own wifi network. Connect to it using your phone.

- SSID: SpotifyDiy
- Password: thing123

You should be automatically redirected to the config page.

- Click Config
- Enter your WIfi details (2.4Ghz only)
- Enter the client Id and client secret from the earlier step
- You can leave refresh token blank
- Click save

Note: If you ever need to get back into this config section, click reset button (the button closest to the side) twice.

### Step 4 - Authenticating the device with your Spotify account

The final step is to connect this device to your Spotify account. When the Wifi is configured correctly, it will enter "Refresh Token Mode".

- Your device will now be connected to the Wifi details you gave it. It must get the IP `192.168.5.177` (set up a DHCP reservation in your router).
- Go to the address displayed on screen using your phone or PC that is connected to the same network as your device.
- Click the `Spotify Auth` URL
- You will need to give permission to the app you created to have access to your spotify account
- Spotify then redirects to `https://192.168.5.177/callback/`. Your browser will warn that the certificate is not trusted, because it is self-signed. Check that you are on your local network and accept the warning.

Your project should now be setup and will start displaying your currently playing music!

## Code

If you want to program this project manually, there are two options

### PlatformIO

PlatformIO is the easiest way to code this project.

This fork only builds for the single-USB Cheap Yellow Display. The [platformio.ini](platformio.ini) has one environment:

| Environment | Description                                                                                                                  |
| ----------- | ---------------------------------------------------------------------------------------------------------------------------- |
| env:cyd     | For the [Cheap Yellow Display](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display)                                   |

When you select the environment, it will automatically install the right libraries and set the configurations in the code.

Before the first build, generate the TLS credentials (see below).

### HTTPS Spotify callback

The Spotify redirect URI is `https://192.168.5.177/callback/`. The ESP32 must have that exact local IP (use a DHCP reservation); the firmware stops the authorization flow and logs the actual address if it does not.

Before building, generate a local self-signed certificate for that IP. This needs OpenSSL (on Windows, the one bundled with Git for Windows is found automatically):

```
python scripts/generate_tls_credentials.py 192.168.5.177
```

The generated `SpotifyDiyThing/tlsCredentials.h` contains a private key and is ignored by Git; do not share or commit it.

To use a different IP, change it in the firmware (`callbackURI` and `expectedCallbackIP` in [refreshToken.h](SpotifyDiyThing/refreshToken.h)), regenerate the certificate for the new IP, and update the Redirect URI in the Spotify dashboard. All three must match.

The ESP32 serves the setup page over HTTP on port 80 and handles the Spotify callback over HTTPS on port 443. Because the certificate is self-signed, the browser shows a trust warning on the callback. The firmware cannot provide a publicly trusted certificate for a private IP.

### Wokwi display simulation

The project includes a Wokwi setup ([diagram.json](diagram.json), [wokwi.toml](wokwi.toml)) for the CYD firmware using an ESP32 DevKit and a separate ILI9341 display. It simulates the firmware's display output, but not the CYD touchscreen. On a fresh simulation, the firmware enters its Wi-Fi/Spotify configuration flow; real Spotify playback also requires your own Spotify credentials and account authorization.

Install the Wokwi for VS Code extension, build the CYD environment with `pio run -e cyd`, then run **Wokwi: Start Simulator** from the Command Palette. Wokwi needs a free license for VS Code simulation; its first-use flow may ask you to sign in or create a Wokwi account.

### Arduino IDE

If you want to use the Arduino IDE, you will need to do the following to get it working

Note: The PlatformIO build scripts (Network include path, log suppression, partition table) are not applied in the Arduino IDE. You still need to generate `tlsCredentials.h` as described above, and you should turn off `SPOTIFY_DEBUG` in the SpotifyArduino library yourself so that it doesn't log tokens.

The following libraries need to be installed for this project to work:

| Library Name/Link                                                                | Purpose                                    | Library manager                 |
| -------------------------------------------------------------------------------- | ------------------------------------------ | ------------------------------- |
| [SpotifyArduino](https://github.com/witnessmenow/spotify-api-arduino)            | For interacting with Spotify API           | No                              |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson)                          | Dependancy of the Spotify API              | Yes ("Arduino Json")            |
| [JPEGDEC](https://github.com/bitbank2/JPEGDEC)                                   | For decoding the album art images          | Yes ("JPEGDEC")                 |
| [WifiManager - By Tzapu](https://github.com/tzapu/WiFiManager)                   | Captive portal for configuring the WiFi    | Yes ("WifiManager")             |
| [ESP_DoubleResetDetector](https://github.com/khoih-prog/ESP_DoubleResetDetector) | Detecting double pressing the reset button | Yes ("ESP_DoubleResetDetector") |

#### Cheap Yellow Display Specific libraries

| Library Name/Link                              | Purpose                         | Library manager  |
| ---------------------------------------------- | ------------------------------- | ---------------- |
| [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) | For controlling the LCD Display | Yes ("tft_espi") |

#### Cheap Yellow Display Display Config

The CYD version of the project makes use of [TFT_eSPI library by Bodmer](https://github.com/Bodmer/TFT_eSPI).

TFT_eSPI is configured using a "User_Setup.h" file in the library folder, you will need to replace this file with the one in the `DisplayConfig` folder of this repo.

Note: The Arduino IDE builds for the Cheap Yellow Display by default.
