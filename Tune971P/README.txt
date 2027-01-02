Tune 971P 1.3
=============

Shows and changes the settings of the Samsung SyncMaster 971P on 64-bit Windows 11.
It does what MagicTune did, needs no driver and does not care about the graphics card.


START

1. Start Tune971P.exe. Windows may show "Windows protected your PC", because the program
   is not signed by a publisher. Click "More info", then "Run anyway".
2. The app asks whether to install itself. Click Install and allow it when Windows asks
   for administrator permission. The app copies itself to C:\Program Files\Tune971P, adds
   "Tune 971P" to the Start menu and goes on from there. From then on it needs no
   administrator rights, and the file you started can be deleted.
   Click Cancel to run the app without installing it. It asks again the next time you
   start it.
3. The window shows the settings of the monitor that it is on. Drag it to the other
   971P, and it shows and changes the settings of that one.
4. At the bottom you can tick "Change both monitors together" and "Start with Windows".

Closing or minimizing the window leaves the app running next to the clock. Click the
icon to open the window. Right-click it to choose another MagicBright mode, or to
close the app. Windows 11 hides new icons behind the ^ arrow at the right end of the
taskbar. Drag the icon from there onto the taskbar to keep it in view.

The monitor keeps the settings itself, also without the app and without power.


LANGUAGE AND WINDOWS

The app speaks Ukrainian when Windows does, otherwise English. The button at the bottom
right switches to the other language, and the app remembers it.

It does not start while Windows is set to rusian: display language, regional format or
system locale. It closes when Windows is switched to rusian while it runs.

On a Windows other than 64-bit Windows 11 it warns once that it was not tested there.


THE SETTINGS

MagicBright          Brightness and contrast from the factory for each purpose. When you
                     move a slider, the monitor goes to Custom, which keeps your own
                     values.
Dynamic              The monitor changes the brightness of its lamps all the time to
                     suit the picture. Not every revision has it.
Red, Green, Blue     32 is the middle. Many owners find the monitor too red: take Red
                     down a little.
MagicColor           Stronger colors. While it is on, the monitor may refuse changes to
                     other settings. The app then says "MagicColor locks it".
Sharpness            15 comes from the factory.
Gamma                Three curves. One owner reports that Mode 2 shows dark shades a
                     little lighter than the other two.
Fast response (RTA)  Makes the panel faster. It also causes the reddish and bright
                     trails behind moving things. Untick it if they disturb you; moving
                     things are then a bit softer. Not every revision can switch it off.
Button on the stand  What the button at the left side of the stand does.


WHEN IT DOES NOT WORK

When the app cannot reach the monitor, it tries again by itself, three times within about
15 seconds. Only then it says what is wrong and shows the button "Look again".

"No 971P found"      Windows does not use a 971P at the moment, or it is connected
                     through a USB adapter.
"does not answer"    The monitor is off, or an adapter in the cable does not let the
                     commands through (DDC/CI). A plain HDMI to DVI cable does.

"Ask the monitor..." reads everything that the monitors tell about themselves and opens
it in Notepad: date of manufacture, serial number, revision of the firmware, and all
settings with their numbers. It only reads. It takes about 30 seconds.


NEW VERSION

Start the new Tune971P.exe from anywhere. It offers to replace the installed version and
closes it by itself. Your settings stay.


FILES

%APPDATA%\Tune971P holds the place of the window (Tune971P.ini) and the last answers
(Monitor report.txt).

To remove the app: untick "Start with Windows", close the app, and delete
C:\Program Files\Tune971P, "Tune 971P" in the Start menu and %APPDATA%\Tune971P.


BUILDING IT YOURSELF

Open source\Tune971P.sln in Visual Studio 2019 (workload "Desktop development with
C++"), choose Release and x64, and build. The exe appears in source\bin\Release.
A Debug build does not offer to install itself, it runs where Visual Studio has put it.
The exe in this package was built with MinGW-w64 GCC 13.

source\test\sim.c is a stand-in for the Windows library that carries the commands. It
behaves like two 971P monitors, so a Debug build can be tried without them.
source\icon.py draws the icon.
