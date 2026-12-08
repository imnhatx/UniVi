# Univi 0.1.14

Windows x64 Telex input app, GPL-3.0. See LICENSE and NOTICE.md.

Univi composes Vietnamese Telex. Repeating the key that just applied a Telex
modifier undoes that modifier and keeps subsequent letters literal until the
next word. For example, `dee` gives `dê`, `deee` gives `dee`, and `deeepseek`
gives `deepseek`. The next word resumes Telex. This uses the keystroke as an
explicit signal, with no English word detection or automatic language switching.
The Telex `ooo` sequence still allows a tone on a Vietnamese double-`o` syllable,
such as `thooongf` → `thoòng`.
Standalone `s S f r x j w W` stay literal when they are not part of a valid
Telex composition. No online service or typing log is used.

`z` removes the tone from the word being composed while keeping vowel shapes,
đ/Đ and case. `tieengsz` becomes `tiêng`, and `dduwowngfz` becomes `đương`.
With no tone to remove, `z` is literal. Standalone `s S f r x j w W`, plain
ASCII input, numbers and invalid Telex bases remain literal. URL/code-like
tokens such as `https://example.com`, `my_var`, `C:\path` and `foo.bar` bypass
composition so paths and identifiers stay as typed; this is context protection,
not language detection.

The tray menu contains the guide, startup preference and Quit. Password bypass,
remote-input bypass, context resets, the startup preference and persistent
remote-app overrides remain separate from language detection.

Windows autostart is enabled by the installer and uses the quoted current
executable path followed by `--startup`. A `--startup` duplicate exits without
opening the guide. Shell notification failures are retried on the existing
timer for a bounded interval and record the stage and Win32 code in
`%LOCALAPPDATA%\UniVNI\startup-errors.log`.

Build with Visual Studio C++ Build Tools, Windows SDK and CMake:

```
cmake -S source -B build -A x64
cmake --build build --config Release
build/Release/vni-tests.exe
build/Release/startup-tests.exe source/UniVNI.iss
```

The live test uses SendInput in a dedicated Edit window. Run it only when this
candidate is the only active Univi instance:

```
build/Release/vni-live-test.exe source/live-cases-univi.tsv
```

Build the installer with Inno Setup: `ISCC source/UniVNI.iss`.
An input injection failure shows a message and exits.
