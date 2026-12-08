# UniVNI 0.1.14

Independent Windows Telex front end, created 2026-11-05 for personal use.

Engine derived from OpenKey by Tuyen Mai and Vikey contributors under GPL-3.0.
Original copyright headers remain in Engine/. The existing Telex dispatch is
enabled from the engine inherited from OpenKey/Vikey; it has not been reimplemented
in the front end.
The starting engine is Vikey commit 350efb25f49f1462814f69532c55c6e80ab4eb90
plus the local Backspace r3 changes. This is not an official OpenKey/Vikey release.

UniVNI front-end, Telex-mode changes and tests are also distributed under
GPL-3.0. See LICENSE. Complete corresponding source accompanies the installer.

Build Windows x64 with Visual Studio C++ Build Tools and CMake:

    cmake -S source -B build -G "Visual Studio 18 2026" -A x64
    cmake --build build --config Release
    build\Release\vni-tests.exe

Build installer with Inno Setup 7:

    ISCC source\UniVNI.iss

No analytics, typing log, network client or upstream updater is included in
the front end. Vietnamese Telex composition is always active; there is no
English dictionary detection, automatic language switching, or raw-key boundary
restoration. URL/code-like context protection covers tokens with `://`, `_`,
backslash, `@`, or a non-Vietnamese dot separator. No online service or typing
log is used.
Settings: HKCU\Software\UniVNI. Optional autostart: HKCU Run value UniVNI.
The installer and process identity are separate from Vikey.
