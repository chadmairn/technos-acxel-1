# Technos Acxel-1 iPad Bridge

Draw on the iPad, sound comes from the FM-1.

## Steps

1. FM-1 plugged into this computer by USB, turned on, headphones in the FM-1.
2. Double-click **run-bridge.bat**.
3. If Windows Firewall asks, click **Allow access**.
4. The black window shows an address like `http://192.168.1.50:8765/`
5. On the iPad, same Wi-Fi, open Safari and go to that exact address.
6. The Grapher connects by itself. It says Bridge connected.
7. Play a chord on the iPad keys, tap HOLD, draw the red bars.
   Tap GENERATE and MUTATE. Sound comes from the FM-1, iPad stays quiet.
8. Keep the black bridge window open while you play. Close it to stop.

## If it does not connect

- iPad and computer on the same Wi-Fi network.
- FM-1 plugged in before starting the bridge. If not, close the window,
  plug in, double-click run-bridge.bat again.
- Close the Chrome Grapher tab first, Chrome may be holding the FM-1.
- The bridge window lists MIDI devices and says which one it picked.
  It should pick Technos Acxel-1 or FM-1.

Needs Python 3 on the computer (the py launcher that comes with it).
No extra packages. The bridge only talks on your home Wi-Fi.

## Update Dec 29

Fixed a Safari hang: the bridge now handles reused connections
properly, so the page loads fully instead of stopping partway with
"server stopped responding". If you have the old folder, close the
black bridge window, delete the old acxel-bridge folder, unzip the
new one in its place, and double-click run-bridge.bat again.
