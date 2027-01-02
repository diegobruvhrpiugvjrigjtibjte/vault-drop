# The apps of Vault Drop

Each one is written in the language of its system. None of them contains a browser.

| System | Code | Needs | Files |
|---|---|---|---|
| macOS | Swift, AppKit (`macos/`) | macOS 11, Apple silicon or Intel | one `.dmg` for both |
| Linux | C++, GTK 3 (`linux/`) | glibc 2.35, GTK 3.24, x64 or ARM64 | `.deb`, `.tar.gz` with `install.sh` |
| Android | Java (`android/`) | Android 11 | `.apk` for arm64, arm and x86_64 |

## One core, three faces

`core/` is a C++17 library that does everything except drawing and choosing files: it finds the devices, agrees on the keys, sends and
receives, makes and opens `.vault` files, moves the bubbles and decides what is written in every window, in both languages. It speaks the
same protocol as the page ([PROTOCOL.md](../PROTOCOL.md)), so an app and a browser can send files to each other.

The interface of the library is four functions (`core/src/api.h`):

- `vd_start` with the folders to use and a function that receives the events, as JSON;
- `vd_send` with a command, as JSON;
- `vd_frame` with the size of the window, which returns the picture of the bubbles as a list of numbers;
- `vd_stop`.

### Events

`state` carries all there is to show: status, code of the room, files ready to leave, transfers, the open window with its parts. The app
compares it with what is on the screen and changes only the differences. The others are `toast`, `sound`, `notify`, `allowNotify`, `pick`
(files, folder, destination, a key), `open`, `reveal`, `url`, `copy`, `saved`, `wave`, `trayEmpty`.

### Commands

`{"do": …}` with `tap`, `add`, `connect`, `settings`, `text`, `link`, `leave`, `everyone`, `mode`, `trayPassword`, `clean`, `emptyTray`,
`card`, `clearFinished`, `sheet`, `destination`, `home`, `key`, `visible`, `wake`, `resend`.

### Picture

| Number | Meaning | Followed by |
|---|---|---|
| 1, 2, 3, 4, 5, 6 | begin, move, line, quadratic, cubic, close | the points |
| 7 | fill | r g b a |
| 8 | stroke | width, r g b a |
| 9 | radial gradient | two circles, how many stops, then offset r g b a for each |
| 10, 11 | clip, restore | |
| 12 | text | index, x, y, size, bold, widest, r g b a |

## Build

OpenSSL and libdatachannel are downloaded by `core/deps.sh`, which checks their SHA-256 and the commit, and applies the patch in
`core/third_party`. Nothing else is downloaded.

```bash
bash apps/linux/build.sh 1.1.0 work/libs work/out     # Ubuntu 22.04, with the packages listed in .github/workflows/apps.yml
bash apps/macos/build.sh 1.1.0 work/libs work/out     # Xcode command line tools and CMake

for t in android-arm64 android-arm android-x86_64; do bash apps/core/deps.sh $t work/libs; done   # ANDROID_NDK_ROOT set
cd apps/android && ./gradlew -Pdeps="$PWD/../../work/libs" :app:assembleRelease
```

The Android package is signed only on the computer of the author; without the key it stays unsigned.

## Tests

[The workflow](../.github/workflows/apps.yml) builds everything on a clean machine, installs the packages and then:

- `core/tests/core-test.cpp`: keys, altered messages, paths, zip, photos, and every sample `.vault` of
  [Simple Vault](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-semplice), from the first version to today's;
- `tests/ui-test.mjs`: opens the real app, connects it to another device and presses the buttons: code, files, short password, password,
  post-quantum, folder, pause, wrong and right password, text, digits, settings, dark theme, Italian, two devices. It compares the files
  received with the ones sent and takes the pictures;
- `core/tests/web-test.mjs`: the app and the page in Chrome send files to each other;
- `tests/android.mjs`: the same `ui-test.mjs` on the emulator.

The code of others used here and its licences are in [LICENSES.txt](LICENSES.txt).
