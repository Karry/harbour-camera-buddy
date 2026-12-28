# Camera Buddy for SailfishOS

[![Last build on Ubuntu 24.04](https://github.com/Karry/harbour-camera-buddy/actions/workflows/build.yml/badge.svg)](https://github.com/Karry/harbour-camera-buddy/actions/workflows/build.yml)

Camera Buddy is a SailfishOS application that provides a user-friendly interface for connecting to external DSLR cameras
via USB or WiFi using the GPhoto2 library. It allows you to browse and download photos from connected cameras directly to your SailfishOS device.

## Disclaimer

This application was vibe-coded using GitHub Copilot AI assistant based on provided instructions and my manual corrections.
It was my experiment how recent AI tools can handle C++/QML development for minor platform like SailfishOS.
Code is ugly and ~probably~ DEFINITELY contains bugs, but it compiles and basic functionality works.
It may explode! You have been warned.

<img alt="List of connected cameras"
    width="270" height="630"
    src="https://raw.githubusercontent.com/Karry/harbour-camera-buddy/master/graphics/cameras.png" />
<img alt="Photo browsing"
    width="270" height="630"
    src="https://raw.githubusercontent.com/Karry/harbour-camera-buddy/master/graphics/photos.png" />
<img alt="Downloading"
    width="270" height="630"
    src="https://raw.githubusercontent.com/Karry/harbour-camera-buddy/master/graphics/downloading.png" />

## Features

- **Camera Detection**: Automatically detect connected DSLR cameras
- **Photo Browsing**: On compatible PTP cameras, file details and thumbnails load as you scroll. Photos appear in reverse camera order, which is not always newest first. The count can decrease as folders are identified. Other cameras use the regular folder scan.
- **Batch Download**: Select and download multiple photos at once. Select All and Select JPEGs resolve file details in the background before enabling download.
- **Progress Tracking**: Monitor download progress in real-time
- **SailfishOS Native**: Built specifically for SailfishOS with native UI components

## Dependencies

- Bundled GPhoto2 library (the build uses `patch` to add PTP object access)
- libusb (USB camera support)
- Qt5 (Core, DBus, Multimedia, Qml, Quick, Svg)
- SailfishApp framework
- Silica UI components

## Building

### Local Development Build
```bash
mkdir build && cd build
cmake ..
make -j$(nproc)
```

### SailfishOS SDK Build
```bash
./deploy.sh
```

This will build the project in the official SailfishOS SDK environment and prepare it for deployment.

