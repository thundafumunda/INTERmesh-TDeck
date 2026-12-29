# INTERmesh

> **Warning: INTERmesh is in active development.** Expect bugs, incomplete features, and breaking changes. Use at your own risk, and back up your device before flashing.

Metro / Windows Phone style firmware for the **LilyGO T-Deck Plus**.

## Features

- MeshCore LoRa messaging
- IRC client
- APRS-IS support
- Weather
- Maps
- Metro / Windows Phone style interface designed for the T-Deck Plus display, keyboard, and trackball

## Public build

This is the public build. It contains no personal configuration: **set your own callsign and your own Wi-Fi credentials** after installing.

## Setup

1. Download the firmware (`.bin`) and source archive (`.zip`) from the latest release on this repository.
2. Flash the `.bin` to your LilyGO T-Deck Plus using your preferred ESP32 flashing tool or launcher.
3. On first boot, configure your own Wi-Fi network and credentials.
4. Enter your own callsign and configure MeshCore LoRa, IRC, APRS-IS, weather, and maps to suit your region and station.
5. To build from source, extract the source archive and follow the build configuration included in the archive.

## Notes

- Development build: features and settings may change between releases.
- Check your local radio regulations before transmitting, and use only frequencies and power levels you are licensed or otherwise permitted to use.
