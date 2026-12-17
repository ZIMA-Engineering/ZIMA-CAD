# First macOS build of ZIMA-CAD

Read this before working on the Mac port. The source review on 2026-12-17
used [Windows candidate 2026121702](https://github.com/ZIMA-Engineering/ZIMA-CAD/commit/fd93af5e484353341851cca355cd2421b0045b67).
No native macOS build or hardware test has been verified. Check the current
source before making changes and record the commit and Mac architecture tested.

## Address the 3D controller input first

The GUI links `zima_controller`, which always builds
[`controller_hid.cpp`](../cpp/app/controller_hid.cpp). Its non-Windows branch
includes `<linux/input.h>` and uses Linux evdev, including `/dev/input/event*`,
`input_event` and `EVIOCGBIT`. This blocks compilation against a macOS SDK.

1. In that file, guard the Linux headers, the `LinuxHid` class and the Linux
   return path in `make_hid_backend()` with `__linux__`. Preserve the existing
   Windows Raw Input and Linux evdev implementations.
2. For the first Mac build, an Apple-only implementation of
   [`HidBackend`](../cpp/app/controller_input.hpp) can report an empty device
   list on `scan()` and do nothing on `poll()`. Return a valid object.
   [`InputService`](../cpp/app/controller_input.cpp) calls `scan()` immediately
   and calls both methods from timers. Returning a null pointer would crash.
   Record this temporary limitation as **no native 3D mouse input on macOS**.
   Keep ordinary mouse navigation and the separate serial controller available.
3. For native support, use a Mac-specific adapter such as
   [Apple IOKit HID input callbacks](https://developer.apple.com/documentation/iokit/1588672-iohiddeviceregisterinputvaluecal).
   Connect device discovery, removal, axes and buttons to the existing
   `HidCallbacks`. Keep camera mapping, filtering and time integration shared.
   Link Apple frameworks only on Apple platforms.
4. Check [NaviGo serial discovery](../cpp/app/controller_serial.cpp) separately.
   The current Unix scan looks for Linux serial device names. Verify discovery
   and manual selection of the actual Mac port, including `/dev/cu.*` devices.
   A HID fallback must not disable serial input.

## Prepare a native build

- Start with a clean checkout of [main](https://github.com/ZIMA-Engineering/ZIMA-CAD)
  and a fresh build directory. Use [the C++ CMake project](../cpp/CMakeLists.txt)
  with CMake 3.24 or newer and C++20. The [existing presets](../cpp/CMakePresets.json)
  target Windows and Linux. There is no verified macOS preset yet.
- Keep the Qt modules in a single matching kit. The pinned SDK is Qt 6.11.0.
  Include CorePrivate, Widgets, OpenGL, WebEngineWidgets, WebChannel, Quick,
  PDF, PrintSupport, Multimedia, SVG and the remaining modules listed by CMake.
- Build OCCT 8.0.1 with the [shared Gauss patch and SDK provenance](../tools/dependencies/README.md).
  CMake checks the patch digest in `share/opencascade/zima-sdk.json` under the
  OCCT installation prefix. Preserve the check and the shared geometry code.
- Check the other required libraries in CMake, including OpenSSL 3, zstd,
  zlib, nlohmann_json, FreeType and HarfBuzz. Use one target architecture
  across the compiler and dependencies.

## Verify on the Mac

Build `zima-cad-cli` and `zima-cad-cpp` and check both with `--build-info`.
Start the GUI, test ordinary mouse navigation and open, save and reopen copies
of a Part, an Assembly and a Drawing. Run `zima_cpp_controller_input_tests`
and `zima_cpp_controller_camera_tests`. With hardware available, test connection,
disconnect, buttons, pan, orbit and held zoom. Record what ran on real hardware,
what used replay and what remains untested. Verify Windows and Linux controller
behavior after changing the platform guards.
