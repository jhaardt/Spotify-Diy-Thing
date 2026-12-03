# Spotify-Diy-Thing

Something similar to the [Spotify Car Thing](https://carthing.spotify.com/), built with a cheap ESP32 Screen. Connects to your Spotify account and displays your currently playing song with its album art

![image](https://user-images.githubusercontent.com/1562562/221344692-7dd359d3-2e64-4a09-850b-b619477c5043.png)

This project is a Work in Progress!

> This is a fork of [witnessmenow/Spotify-Diy-Thing](https://github.com/witnessmenow/Spotify-Diy-Thing). See [Changes in this fork](#changes-in-this-fork) for what differs from the original.

## Help Support what I do!

[If you enjoy my work, please consider becoming a Github sponsor!](https://github.com/sponsors/witnessmenow/)

## Changes in this fork

### New features

- **Touch controls on the Cheap Yellow Display.** The screen is split into zones:
  - Tap the **album cover** to play or pause.
  - Tap the **left side** (x < 120) for the previous track, or the **right side** (x > 200) for the next track.
  - Tap the **track info text** (title, artist, album) to scroll lines that are too long to fit. Long lines are shortened by default.
  - Taps on the progress bar are ignored.
- **Pause indicator.** When playback is paused, a pause icon is drawn over the album cover on both the CYD and the matrix panel. It is removed when playback resumes.
- **Smoother progress bar.** The progress bar is redrawn every 200 ms, and only the part that changed is updated.
- **HTTPS Spotify callback.** Spotify no longer accepts plain-HTTP redirect URIs for non-loopback addresses, so the device now handles the OAuth callback over HTTPS on port 443 with a locally generated self-signed certificate. See [HTTPS Spotify callback](#https-spotify-callback).
- **Wokwi simulation.** A Wokwi setup lets you run the CYD firmware's display output in VS Code without hardware. See [Wokwi display simulation](#wokwi-display-simulation).

### Reliability improvements

- **Background Spotify polling.** Spotify is polled every 5 seconds from a separate FreeRTOS task, and after an error it waits 10 seconds before retrying. The main loop stays responsive to touch input and progress updates while network requests are in flight. All Spotify requests share a mutex, so the TLS client is never used by two tasks at once.
- **More robust album art.** Missing or partial image lists no longer cause crashes. A suitable available image size is chosen for each display, over-long URLs are rejected safely, and failed downloads are retried instead of being treated as successful.
- **Safer config handling.** Client ID, client secret and refresh token strings are always null-terminated after being read from the config portal.

### Security

- Secrets are no longer printed to the serial monitor. The refresh token and the full JSON config are no longer logged.
- A PlatformIO build script turns off `SPOTIFY_DEBUG` and `SPOTIFY_SERIAL_OUTPUT` in the SpotifyArduino library so that it doesn't log tokens.
- The generated TLS private key (`SpotifyDiyThing/tlsCredentials.h`) is in `.gitignore`.

### Build changes

- Compatible with Arduino ESP32 core 3.x. Code that only works on older cores is wrapped in version checks.
- New PlatformIO helper scripts in [scripts/](scripts/):
  - `add_network_include.py` adds the ESP32 framework's `Network` library to the include path so that `Network.h` resolves.
  - `suppress_spotify_sensitive_logs.py` turns off the SpotifyArduino debug logging (see above).
  - `merge_wokwi_firmware.py` creates a merged `firmware.merged.bin` after each build for Wokwi.
  - `generate_tls_credentials.py` generates the self-signed HTTPS certificate and key.
- A custom partition table ([partitions_cyd.csv](partitions_cyd.csv)) with a 2.5 MB app partition, used by all environments.
- The CYD build defines `HSPI_HOST=SPI2_HOST`, as TFT_eSPI expects on current ESP32 platforms.
- Uses the `wnatth3/WiFiManager` fork of WiFiManager.

### Removed

- **NFC support.** The PN532 NFC reader integration (`nfc.h`), its library dependency and the related display messages have been removed.

## Hardware Required

This project is designed to make use of basically ready to go hardware, so is very easy to get up and running

Currently this project runs on two types of hardware:

### "Cheap Yellow Display" (CYD)

An ESP32 With Built in 320x240 LCD with Touch Screen (ESP32-2432S028R), buy from wherever works out cheapest for you:

- [Aliexpress\*](https://s.click.aliexpress.com/e/_DkSpIjB)
- [Aliexpress\*](https://s.click.aliexpress.com/e/_DkcmuCh)
- [Aliexpress](https://www.aliexpress.com/item/1005004502250619.htm)
- [Makerfabs](https://www.makerfabs.com/sunton-esp32-2-8-inch-tft-with-touch.html)

### Matrix panel (ESP32 Trinity)

It's built to work with the [ESP32 Trinity](https://github.com/witnessmenow/ESP32-Trinity), an open source board I created for controlling Hub75 Matrix panels, but it will does work with any ESP32 that breaks out enough pins.

The display it uses is a 64x64 HUB75 Matrix Panel.

All the parts can be purchased from Makerfabs.com:

- [ESP32 Trinity](https://www.makerfabs.com/esp32-trinity.html)
- [64 x 64 Matrix Panel](https://www.makerfabs.com/64x64-rgb-led-matrix-3mm-pitch.html)
- Optional: [5V Power Supply](https://www.makerfabs.com/5v-6a-ac-dc-power-adapter-with-cable.html) - You can alternatively use a USB-C power supply

\* = Affilate Link

### BYOD (Bring your own display)

I've tried to design this project to be modular and have abstracted the display code behind an interface, so it should be pretty easy to get it up and running with a different type of display.

## Project Setup

These steps only need to be run once.

### Step 1 - Spotify Dev Account

In order to use this project, you will need to create an application on the Spotify Developer Dashboard

- Sign into the [Spotify Developer page](https://developer.spotify.com/dashboard/login)
- Create a new application. (name it whatever you want).
- Add `https://192.168.5.177/callback/` as a Redirect URI (see [HTTPS Spotify callback](#https-spotify-callback) if you need a different IP).
- You will need the "client ID" and "client secret" from this page later in the steps

### Step 2 - Flash the Project

This fork must be built and flashed from source, because the firmware has to include your own TLS certificate. Follow the [Code](#code) section below.

Note: The [web flasher](https://witnessmenow.github.io/Spotify-Diy-Thing) installs the original upstream firmware, not this fork.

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

In the [platformio.ini](platformio.ini), there are several environments defined for the different boards

| Environment | Description                                                                                                                  |
| ----------- | ---------------------------------------------------------------------------------------------------------------------------- |
| env:cyd     | For the [Cheap Yellow Display](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display)                                   |
| env:cyd2usb | For the Cheap Yellow Display with two USB ports                                                                              |
| env:trinity | For the [ESP32 Trinity](https://github.com/witnessmenow/ESP32-Trinity) (or generic ESP32 wired to the matrix panel the same) |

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

#### Matrix Panel Specific libraries

| Library Name/Link                                                                                 | Purpose                          | Library manager          |
| ------------------------------------------------------------------------------------------------- | -------------------------------- | ------------------------ |
| [ESP32-HUB75-MatrixPanel-I2S-DMA](https://github.com/mrfaptastic/ESP32-HUB75-MatrixPanel-I2S-DMA) | For controlling the LED Matrix   | Yes ("ESP32 MATRIX DMA") |
| [Adafruit GFX library](https://github.com/adafruit/Adafruit-GFX-Library)                          | Dependency of the Matrix library | Yes ("Adafruit GFX")     |

#### Cheap Yellow Display Display Config

The CYD version of the project makes use of [TFT_eSPI library by Bodmer](https://github.com/Bodmer/TFT_eSPI).

TFT_eSPI is configured using a "User_Setup.h" file in the library folder, you will need to replace this file with the one in the `DisplayConfig` folder of this repo.

#### Display Selection

At the top of the `SpotifyDiyThing.ino` file, there is a section labeled "Display Type", follow the instructions there for how to enable the different displays.

Note: By default it will use the Cheap Yellow Display
