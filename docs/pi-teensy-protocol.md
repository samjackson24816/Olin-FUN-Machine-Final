# Pi/Teensy Serial Protocol

Protocol version 8. This file defines the messages, commands, device IDs and limits. Pin numbers are only in [pins.h](../firmware/teensy/pins.h). If this file and the firmware disagree, fix the wrong one in the same change.

Related files:

- Pin numbers and firmware settings: [firmware/teensy/pins.h](../firmware/teensy/pins.h). To change a pin, edit it and upload the firmware again.
- Firmware: [firmware/teensy/teensy.ino](../firmware/teensy/teensy.ino)
- Upload script: [scripts/upload_teensy.sh](../scripts/upload_teensy.sh)
- Pi side: [src/fun_hardware/src/teensy_node.cpp](../src/fun_hardware/src/teensy_node.cpp)

## Design rules

- The Teensy reports inputs and drives outputs. The Pi makes all decisions.
- The Teensy only knows IDs. Names like "start button" live on the Pi.
- Inputs are debounced. Patterns (lamp pulse, strip chase) are one command, not a stream of updates.
- Motors, actuators and the solenoid run for a set time and then switch off on their own. The electromagnet is the exception.

## Transport

USB serial. The baud rate is ignored; use 115200. Messages are ASCII text, one per line, ending in `\n` (`\r` is ignored). Lines longer than 63 characters are discarded. Fields are separated by spaces. Send commands in uppercase; lowercase also works, for typing by hand. Numbers are whole numbers of at most 9 digits; longer ones get `ERR usage`. A command with a missing, extra or non-numeric field is rejected.

## Device IDs

IDs start at 0 and are counted separately for each type. Add new devices at the end so existing IDs don't change.

Inputs:

| Type | ID | Device |
|---|---|---|
| BTN | 0 | Yes button |
| BTN | 1 | No button |
| BTN | 2 | Blue (hand) button |
| BTN | 3 | Spare button |
| BTN | 4 | Big red button |
| BTN | 5 | Start button |
| BTN | 6 | Green button (inside, pressed by the hand actuator) |
| BTN | 7 | Dollar eater limit switch |
| HALL | 0 | Lever 1 (big right lever, with the punch) |
| HALL | 1 | Lever 2 (small left lever that falls off, held by the magnet) |
| KEY | `0`-`9`, `a`-`f` | 4x4 keypad |
| SLIDER | 0, 1, 2 | Sliders 1, 2, 3 |

Buttons and switches connect their pin to GND when pressed, using the Teensy's internal pull-ups.

Outputs:

| Command | ID | Device |
|---|---|---|
| LAMP, LAMPPULSE | 0 | Big red button LED (12 V, through a MOSFET) |
| LAMP, LAMPPULSE | 1 | Start button LED (through a MOSFET) |
| STRIP | - | WS2812B strip, 212 LEDs |
| MOTOR | 0 | Dollar eater motor (DRV8871) |
| ACT | 0 | Punch actuator (BTS7960 #1) |
| ACT | 1 | Hand actuator (BTS7960 #2) |
| MAGNET | - | Lever 2 electromagnet (MOSFET) |
| SOLENOID | - | Marble release solenoid (MOSFET) |

For actuators, positive speed is forward (extend). The strip has 212 LEDs (`STRIP_LEN` in pins.h).

## Teensy to Pi

- `READY 8`: sent once after boot, after waiting up to 2 s for a connection. The firmware is running protocol version 8. The magnet is on at hold level 102 (see "Holding the lever") and all other outputs are off. The Pi should resend any state it wants.
- `BTN <id> <v>`, e.g. `BTN 4 1`: on a debounced change. 1 = pressed, 0 = released.
- `HALL <id> <v>`, e.g. `HALL 0 1`: on a debounced change. 1 = pin pulled LOW (sensor sees its magnet, lever in place). 0 = pin high (lever pulled or removed, magnet more than a few cm away).
- `KEY <key> <v>`, e.g. `KEY 7 1`: on a debounced change. `<key>` is the character on the keypad. 1 = pressed, 0 = released.
- `SLIDER <id> <v>`, e.g. `SLIDER 2 640`: when the value has moved more than 8 since the last report, at most every 20 ms. `v` is 0..1023.
- `PONG`: reply to `PING`.
- `OK <command>`, e.g. `OK LAMP 0 30`: after every accepted command except `PING` and `SNAPSHOT`. The command line is echoed back in uppercase. It means the command was accepted, not that it has finished.
- `ERR <reason>`, e.g. `ERR range`: the line was rejected. Reasons: `unknown` (no such command), `usage` (wrong number or type of fields), `range` (a value or ID is out of range), `toolong`.

## Pi to Teensy

- `PING`: Teensy replies `PONG`.
- `SNAPSHOT`: Teensy reports every `BTN`, then every `HALL`, then every `SLIDER`. Keypad keys are not included.
- `LAMP <id> <v>`, e.g. `LAMP 0 30`: set a lamp to a steady brightness, 0..255.
- `LAMPPULSE <id> <v> <period_ms>`, e.g. `LAMPPULSE 0 150 2000`: the lamp breathes from off to brightness `v` and back, until the next `LAMP` or `LAMPPULSE` for that ID. `period_ms` is 100..60000.
- `STRIP <r> <g> <b>`, e.g. `STRIP 0 255 0`: whole strip to one colour. `STRIP 0 0 0` turns it off.
- `STRIP CHASE <r> <g> <b> [step_ms]`, e.g. `STRIP CHASE 0 255 0` or `STRIP CHASE 255 255 255 250`: marquee with 8 LEDs on and 8 off, moving one LED every `step_ms` (10..10000, default 100).
- `STRIPRANGE <first> <last> <r> <g> <b>`, e.g. `STRIPRANGE 0 46 0 255 0`: LEDs `first` to `last` (inclusive, 0-based) to one colour, all others off. Stops a chase. `first` must be on the strip and `last` must be at least `first`. A `last` past the end means "to the end".
- `MOTOR <id> <speed> <ms>`, e.g. `MOTOR 0 150 500`: run the motor. `speed` is -255..255 and its sign sets the direction. `ms` is 0 or more, capped at 10000. Speed 0 or `ms` 0 stops it.
- `ACT <id> <speed> <ms>`, e.g. `ACT 0 100 200`: same as `MOTOR`, for an actuator.
- `MAGNET <level>`, e.g. `MAGNET 102`: electromagnet on with no time limit, holding at `level` (1..255, 255 = full power). `MAGNET 0` turns it off. See "Holding the lever".
- `SOLENOID <ms>`, e.g. `SOLENOID 100`: solenoid on for `ms`, capped at 500. `SOLENOID 0` turns it off.
- `STOP`: every output off, including the magnet, which releases the lever. Teensy replies `OK STOP`.

A new `MOTOR`, `ACT` or `SOLENOID` command replaces the run in progress and restarts its timer.

## Holding the lever

The magnet turns on when the Teensy boots and stays on until `MAGNET 0` or `STOP`. `MAGNET <level>` turns it back on. The Pi doesn't need to keep sending anything.

To keep the coil cool, the magnet's power changes while it is on:

- While the lever is missing (HALL 1 reads 0), it runs at full power so it can catch the lever when it is put back. Two exceptions: for 3 s after HALL 1 changes to 0 (`MAGNET_PULL_GRACE_MS`) it stays at the hold level, so it doesn't fight the person pulling or snatch the falling lever. If the Pi turns the magnet on during those 3 s, it also starts at the hold level. And full power lasts at most 60 s at a time (`MAGNET_ABSENT_MAX_MS`); after that it drops to the hold level until the lever comes back or a new `MAGNET` turns it on from off.
- For 1 s after the lever arrives (`MAGNET_GRAB_MS`) it runs at full power. HALL 1 reads 1 a few cm before the lever is seated, so this pulls it in all the way. The same grab happens when the magnet turns on from off with the lever in place, including at boot.
- The rest of the time it holds at the last `MAGNET` level, which is 102 (40%) at boot (`MAGNET_BOOT_LEVEL`). Coil heat goes roughly with the level squared.
- Changing the level while the magnet is on takes effect right away, with no grab, so a new level can be tested on a lever that is already held.

On the Pi, `/teensy/magnet` is `std_msgs/UInt8` (0..255, 0 = off). Every scene starts with the magnet at the brain's `magnet_hold_level` parameter (default 102). A scene can set it to full (255, for example in A Big Problem and after the lever is put back) or off (0, to drop the lever).

If the Pi stops, crashes or loses the USB link while the Teensy stays powered, the magnet stays on. If the Teensy restarts, the magnet turns on again even if it had been released, so the Pi must send `MAGNET 0` again if it should stay off. The magnet can't hold the lever without power, or while the Teensy is resetting or being programmed.

## Version history

- 1 (11/15/2026): first draft of the protocol: buttons, halls, sliders, motors, actuators, solenoids, steppers, button LEDs and the strip.
- 2 (11/16/2026): first firmware: buttons, sliders, a proximity sensor (`PROX`), button LEDs (`LED`, `PULSE`) and a solid strip.
- 3 (11/29/2026): final wiring: added halls, the keypad, lamps, `STRIP CHASE`, the motor, actuators, magnet and solenoid; dropped `PROX` (the camera replaced it); steppers never used.
- 4 (12/04/2026): removed `LED` and `PULSE`, because the Pi now drives the button LEDs.
- 5 (12/09/2026): `MAGNET` takes a hold level 0..255 instead of on/off.
- 6 (12/17/2026): added `STRIPRANGE` to light part of the strip.
- 7 (12/17/2026): added the ship/shore switch (`SHIPSHORE`).
- 8 (12/18/2026): removed the ship/shore switch and the `DONE` message, which the Pi never used.
