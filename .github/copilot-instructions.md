# Camera Buddy

## Build and validation

- Primary build is CMake; the executable target is `harbour-camera-buddy`.
- Ubuntu 24.04 CI uses this flow:
  ```bash
  cmake -B build -DCMAKE_UNITY_BUILD=ON -Wno-dev
  cmake --build build -- all
  ctest --output-on-failure
  ```
  The CI currently defines no test cases, so `ctest` is a build-integrity check only. There is no single-test command or test framework configured.
- The local dependency-free first configure still needs Qt5, SailfishApp, and their development packages. CMake builds libtool, libusb, and libgphoto2 2.5.29 from archives under `dependencies/` as ExternalProjects.
- A normal out-of-source development build is:
  ```bash
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DQT_QML_DEBUG=yes -DSANITIZER=none
  cmake --build build --parallel
  ```
  `SANITIZER` supports `address`, `undefined`, and `thread`; the default is `none`.
- Sailfish OS SDK deployment:
  ```bash
  ./deploy.sh
  ```
  It configures the SDK target and deploys debug build through `sfdk`; `ARCHITECTURE` defaults to `aarch64`.
- For all configured architectures, use `./build-all-arch.sh`. It builds `aarch64`, `i486`, and `armv7hl`.
- RPM builds use `rpmbuild` conventions in `rpm/harbour-camera-buddy.spec`; the production configuration is `RelWithDebInfo`, without QML debugging or sanitizers.
- No lint, formatting, or static-analysis command is configured.

## Architecture

- `src/CameraBuddy.cpp` owns `main()`, initializes libgphoto2 and Qt/Sailfish application state, registers QML types and metatypes, creates the global `Settings` and `CameraModel`, exposes them as `cameraModel`, `settings`, and `cameraBuddy` context properties, and starts `qml/main.qml`.
- `src/CameraModel.*` is the USB/PTP-IP camera inventory. It is a `QAbstractListModel`, scans in background work, owns per-camera GPhoto contexts and thread pools, and reports connection/busy state to QML.
- `src/PhotosModel.*` is a `QAbstractListModel` for one selected camera. It recursively scans camera folders, provides selection and thumbnail roles, and loads thumbnails/photos without blocking the UI thread.
- `src/DownloadModel.*` implements queued batch downloads as another `QAbstractListModel`. Downloads use a camera-specific thread pool and 512 KB initial chunks, with adaptive chunk sizing and progress callbacks.
- `src/Settings.*` persists the PTP/IP address with `QSettings`.
- `qml/main.qml` creates the Sailfish `ApplicationWindow`; `qml/pages/` contains the page flow, `qml/dialogs/` contains dialogs, and `qml/custom/Global.qml` is the download-progress singleton shared with the application cover.
- The data bridge is a mix of globally exposed C++ objects and QML-instantiated Qt types:
  - `CameraModel`, `PhotosModel`, and `DownloadModel` are registered with the `harbour.camera.buddy` module.
  - `cameraModel`, `settings`, and `cameraBuddy` are root context properties.
- CMake uses `SailfishApp::pathTo()` paths at runtime for QML and translations. It installs icons, desktop metadata, QML, translations, and bundled GPhoto/libusb libraries.

## Repository conventions

- Preserve C++20 and Qt5 compatibility. Classes use Qt moc metadata, `Q_PROPERTY`, `Q_INVOKABLE`, signals/slots, and Qt container types where they cross the QML boundary.
- Keep GPhoto/libusb operations off the UI thread. `QRunnable` work generally belongs to `QThreadPool`; use the selected camera's dedicated pool for operations that share a `Camera*` and `GPContext*`. Return model mutations and UI-facing signals to the GUI thread with `QTimer::singleShot(0, ...)`.
- For `QAbstractListModel` changes, update the backing Qt container under the appropriate mutex and mutate model state through `beginResetModel`/`endResetModel` or row insert/remove APIs. Notify relevant properties/counts explicitly.
- QML delegate values come from model `roleNames()` and typically use camel-case names such as `cameraModel`, `selected`, and `thumbnailData`. Avoid changing role enum values or names without updating matching QML delegates.
- Use `qsTr(...)` in QML and `QObject::tr(...)`/`Class::tr(...)` in C++ for user-visible text. The build's `qt5_create_translation` target updates `translations/en.ts`, `translations/cs.ts`, and `translations/nb.ts` and compiles `.qm` files.
- Use `SailfishApp::pathTo()` instead of assuming build-relative paths for application resources. Sailfish organization/application names are intentionally set in `main()` for Sailjail and `QSettings`.
- Keep GPhoto2 and libusb bundled under the app data library path and preserve the packaging RPATH assumptions in `CMakeLists.txt` and `rpm/harbour-camera-buddy.spec` when changing install locations.
