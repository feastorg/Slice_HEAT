---
title: "Testing"
description: "First power-up and first checks for the heater slice."
---

# Testing

The board is not built, so nothing has been measured. Values marked "calculated" are mine. The sketch,
`firmware/HEAT.ino`, is a draft and has not run on a board. Its host tests are in `firmware/test/host`.

- **You need:** two bench supplies, 12 V and 5 A with a current limit, a multimeter, an oscilloscope, a
  thermometer with an insulated tip, three 1 kΩ, two 100 Ω (3 W) and one 3.3 Ω (100 W, on an aluminium plate
  of about 200 × 200 mm or a heat sink) resistors, an 8 A slow-blow fuse, a breadboard strip and jumper
  wires, and a Loaf with an [e-stop
  chain](https://github.com/feastorg/Loaf_x004/blob/main/docs/controller-wiring/index.md#e-stop). The
  chain's 5 V comes from a Pi or a USB charger, minus to the Loaf's GND. For step 16: a heater with its own
  thermal cut-off, and an insulated type K thermocouple.
- **The danger is a heater that stays on.** Up to step 14 the loads take 1.4 W each, even if they never go
  off. Steps 15 and 16 can burn you and start a fire: stay, a hand near the heater supply's switch.
- **"Switch on"** means: the Loaf's 12 V, then USB, then the heater supply on J6. **"Switch off"** means:
  `OFF`, the heater supply off, USB out, the 12 V off, then wait until C10 reads below 1 V.
- **If something smokes, gets hot, or a heater does not go off: the heater supply first, at its output
  switch, then the 12 V, then USB.**

## Before power

1. The Nano is not on the board: fit it in a socket, or solder it in after step 6. Look at the board:
   - U1's pin 1, at the `*` on the back, is wetted to its pad: open, it lets +5V rise far too high.
   - The stripes: D2's points to D3 and D4, and those of D3 and D4 point to the top edge. Turned round, D2
     shorts the heater supply, and D3 or D4 shorts it when that heater switches on. C18's + is at the top.
   - JP1 (OPEN IN LOAF) is open, and stays open. Closed, it makes an open e-stop line read as run.
2. Measure resistance, the red lead on the first point. C10 and C11, beside U5, have GND at their upper end.
   The lower end of C10 is +5V, and that of C11 is +3.3V.
   - J2 pin 2 (12V) to pin 1 (GND), C10, C11, and J6 + to J6 −: all climb while the capacitors charge, and
     end well above 100 Ω. Near 0 is a short: find it before any power.
   - U1 pin 1 to the lower end of C10: below 1 Ω. If not: solder it again. A probe can hide an open joint.
   - J6 + to J4 + and to J5 +, then J4 − and J5 − to J6 −: above 10 kΩ. Near 0: Q1 to Q4 has a short, do not
     go on. J6 − to GND: 95 to 105 Ω (R23).
3. Plug the Nano, still off the board, into USB, and run `pio run -t upload` and `pio device monitor --echo`
   in `firmware/`. It prints `HEAT ready.`, then a line each second that ends in `ESTOP` or `FAULT`. If not:
   do not fit this Nano. Either way close the monitor and unplug USB.

## First power

4. Lay the board on something that does not conduct. Nothing on J1 and J3 to J6, and not in the Loaf. First
   supply at 12 V, limit 0.1 A, output off: plus to J2 pin 2 or 9 (12V), minus to pin 1, 5 or 10 (GND). Pin
   1 is the top one, by the gear logo. Pin 3, beside pin 2, is the bus clock: 12 V must not touch it.
   **Check the polarity twice: nothing protects this board from a reversed supply.**
   - Output on. It shows less than 20 mA (calculated), C10 reads 4.9 to 5.1 V, C11 reads 3.2 to 3.4 V. TH1
     and TH2 on J3 read as C10.
   - C10 from 5.1 to 5.3 V: write it down and go on. Anything else: output off, back to step 1.
5. Output off. Second supply at 12 V, limit 0.5 A, output off: **minus to J6 − first** (the lower terminal),
   then plus to J6 +. A 100 Ω on J4 and one on J5. Outputs on, the J2 one first. The second supply falls
   below 5 mA once C18 is charged. If not: off, back to step 2.
6. The three ways to stop a heater, without a sketch. Switch both outputs off before you move a wire. One
   jumper wire goes from the Nano's 5V hole (right row, fourth from the top) to a breadboard strip. From
   there three wires, each with a 1 kΩ in it: the first to J2 pin 6 (ESTOP), the second to the D12 hole
   (left row, the lowest), the third to the D11 and D10 holes (the two above it).
   - Before you switch on, check that the first wire is in the sixth hole from the top, marked ESTOP. Pin 9
     has 12 V.
   - All three in: the second supply shows 0.22 to 0.27 A (calculated), and J4 and J5 read 12 V each.
   - One wire out at a time, the others in: below 5 mA each time. ESTOP out is the hardware stop alone.
   - If a load stays on with a wire out: outputs off, do not use the board. If none does: outputs off. Take
     the three wires and the leads on J2 off. The loads and J6 stay connected.

## USB and 12 V together

7. Fit the Nano, USB at the edge with D1: turned round, it puts +5V on a wrong pin. On J3 put a short wire
   from TC1+ to TC1−, and one from TC2+ to TC2−: each converter then reads its own temperature. Loaf off and
   empty, the slot guide on: seat the board. Connect the e-stop chain, its 5 V on, and press the stop.
   - Oscilloscope tip on the lower end of C10, its ground spring on the upper end. It is earthed.
   - Loaf supply 12 V, 0.5 A limit, plug centre positive (measure). **This once** USB in first, then 12 V.
   - The peak on +5V stays under 5.5 V. If not: 12 V off, USB out, and stop. Then switch off.

## Functions

Opening the serial port resets the Nano: both heaters go off. J6's supply stays at 12 V, limit 0.5 A.

8. Release the stop and switch on. Each second a line gives target, temperature and duty of heater 1, the
   same of heater 2, and `RUN`. Both temperatures are within 15 °C of the room, the duties are 0, D1 is
   green, and the second supply shows below 5 mA. `nan`, or `FAULT` and amber: check the wires on J3.
9. `1,60,0` (heater 1, 60 °C, no ramp): duty 1 shows 100, J4 reads 12 V, J5 reads 0 V, and the supply shows
   0.11 to 0.14 A. `OFF`: below 5 mA at once. The same with `2,60,0` on J5. The wrong one heats, or one
   stays on: heater supply off, and stop.
10. A broken sensor. `1,60,0`, then pull one end of the wire at TC1. The load goes off within a second,
    `nan` shows, and then `FAULT` and amber. If not: heater supply off, and do not use the sketch. Switch
    off, wire back, switch on.
11. A sensor that has fallen off. `1,60,0`, and wait. After 2 minutes
    `ERR: NO RISE on channel 1, heaters off` shows, and the load is off. If the reading rises by 2 °C it
    takes longer. After 10 minutes without it: `OFF`, and do not go on.

## E-stop

12. `0,60,0`: both loads on. Press the stop: both go off, D1 is red, and the lines end in `ESTOP` with
    targets 0. If one stays on: heater supply off, and do not use the board.
13. Release the stop. Nothing comes on, and D1 is amber. `1,60,0` does nothing. `C`: `RUN` and green, still
    off. Then `1,60,0` heats again. If a load comes on sooner: heater supply off, do not use it.
14. Load 1 on. USB out: it stays on, because the sketch has no command timeout. If it goes off, the computer
    reset the Nano: write it down. Then the Loaf's 12 V off, with the heater supply still on: the load goes
    off. The 12 V on again: it stays off. If not: heater supply off, and do not use the board. Either way
    switch off, loads off.

## At its limits

15. 3.5 A, one heater at a time ([#4](https://github.com/feastorg/Slice_HEAT/issues/4)). **If a heater stays
    on, only you stop it: at 3.5 A neither the supply's limit nor the fuse opens.** The 3.3 Ω stands on
    metal or tile, away from all that burns: 40 W, too hot to touch. The fuse goes in J6's plus wire.
    - Everything switched off. The 3.3 Ω goes on J4, the wires on J3 stay. J6's supply at 12 V, limit 4 A.
      Switch on, `1,90,0`, and turn the supply down until it shows 3.5 A (about 11.7 V). J6 + to J4 + reads
      0.20 V or less, and J4 − to J6 − 0.15 V or less (calculated).
    - **30 minutes, and every 90 s send `OFF` and at once `1,90,0`.** The sketch takes this load for a
      sensor that has fallen off, and switches it off after 2 minutes. That is what protects you if you are
      called away. Duty 1 shows 100. If `ERR: NO RISE` comes, send `1,90,0` and add the time that it was
      off.
    - Read the tabs of Q1 and Q2 after 5, 15 and 30 minutes, just before an `OFF`: **stop at 85 °C**, my own
      limit. The tabs are live: an insulated tip only, and never the board's own thermocouples.
    - While it is hot, press the stop: below 5 mA. If not: heater supply off, and do not use the board.
      Either way switch off and let it cool. Release the stop. Then the same on J5 with `2,90,0`, Q3 and Q4,
      and `OFF` instead of the stop. Switch off, and take the load off.

    **If you have an electronic load** (60 W or more), it replaces the 3.3 Ω. With everything off: its plus
    on J4 +, its minus on J4 −. Its minus must not be earthed: that would bypass Q2. Constant current, 0 A
    before every `1,90,0`, and back to 0 A after every `OFF`, stop or fault: at 0 V it acts like a short.
    Heater on, then slowly up to 3.5 A. That is again every 90 s, so for the 30 minutes the resistor is
    easier.

16. One real heater on J4, in its place (in water, if it is made for that). Everything switched off first.
    - Its own two wires read 3.4 Ω or more, and over 1 MΩ to its metal case. Its cut-off sits on the heater
      itself, in series, and conducts. The 8 A fuse is in J6's plus wire. **The cut-off is what stops a fire
      if both transistors fail.**
    - Take the short wire off TC1. The thermocouple goes there, fixed firmly to the hottest part of the
      heater. The short wire on TC2 stays for now.
    - **Before any heat:** 12 V and USB on, J6's supply still off. Warm the thermocouple's tip in your hand:
      temperature 1 rises. If it falls, swap its wires. If it does not move, it is on the wrong input or a
      short wire is still in: do not go on.
    - J6's supply at 12 V, limit 4 A, on. `1,40,0`, and stay. The temperature rises within a minute, levels
      off near 40 °C, and the duty falls.
    - **Above 50 °C, or full duty with no rise after a minute: the heater supply off first, then `OFF`.**
    - `OFF`, wait until it is cold, switch off. For heater 2 on J5, **move the short wire from TC2 to TC1**
      and the thermocouple to TC2. Then do all of this again with `2,40,0`, from the resistance on.

**A board that passes this page is still not ready to heat unattended.** The sketch is a draft: it has no
command timeout, so a heater runs on when the controller dies. Every heater keeps its cut-off and the fuse.
Also not tested: 3.5 A on both at once (8 A supply), the bus, thermistors and the watchdog.

## Results

Write the values here, then make a
[bench record](https://github.com/feastorg/bread-infra/blob/main/spec/slice/bench-records.md) with the
board's stamp, the instruments and the sketch's commit.

| What (step first) | Expected | Read | Date |
| --- | --- | --- | --- |
| 2: 12V, +5V, +3.3V and J6 to GND or − | well above 100 Ω | | |
| 2: Q1 to Q4 across / J6 − to GND | above 10 kΩ / 95 to 105 Ω | | |
| 4: supply current / +5V / +3.3V | below 20 mA / 4.9 to 5.1 V (5.3 V at most) / 3.2 to 3.4 V | | |
| 6: all three wires / each one out | 0.22 to 0.27 A / below 5 mA, three times | | |
| 7: peak on +5V | under 5.5 V | | |
| 9: load 1 / load 2 / `OFF` | 0.11 to 0.14 A, twice / below 5 mA | | |
| 11: time to NO RISE | 2 minutes or more | | |
| 15: drop, + side / − side / hottest tab | 0.20 V / 0.15 V or less / below 85 °C | | |
| 16: highest temperature, heater 1 / 2 | below 50 °C | | |
| 16: heater 1 / 2, to its case | 3.4 Ω or more, over 1 MΩ | | |
| 3, 10, 12, 13 and 14: as written | yes | | |
