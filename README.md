# Tune 971P

Shows and changes the settings of the Samsung SyncMaster 971P on 64-bit Windows 11, as MagicTune did. One small program, no driver needed, any graphics card.

![The main window](Tune971P/screenshot.png)

*The monitor in the picture is simulated.*

- Brightness, contrast, MagicBright, color tone, red, green and blue, MagicColor, sharpness, gamma, fast response (RTA), and what the button on the stand does.
- With two monitors it controls the one that its window is on. Drag it to the other one to change that, or change both together.
- An icon next to the clock. Right-click it to choose another MagicBright mode.
- "Ask the monitor..." shows everything that the monitors tell about themselves.
- In Ukrainian on a Ukrainian Windows, otherwise in English; a button switches the language. It does not start while Windows is set to rusian.

## Install

1. Download `Tune971P.exe` from the [latest release](../../releases/latest) and start it. Windows may show "Windows protected your PC", because the program is not signed by a publisher: click "More info", then "Run anyway".
2. The app asks whether to install itself. It copies itself to `C:\Program Files\Tune971P` and goes on from there. Windows asks for administrator permission this one time. Click Cancel to run it without installing.

A new version is installed the same way. Your settings stay. The rest of the manual is in [README.txt](Tune971P/README.txt).

## Build

Open `Tune971P/source/Tune971P.sln` in Visual Studio 2019 with the workload "Desktop development with C++", choose Release and x64, and build. A Debug build does not offer to install itself. The released exe was built with MinGW-w64 GCC 13.
