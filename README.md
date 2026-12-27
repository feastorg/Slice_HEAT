# DC Heating Element Controller (HEAT)

HEAT runs two resistive DC heaters from a 12 V supply, each with a type K
thermocouple read by its own MAX31855K. Each channel has a high-side
P-channel MOSFET (AOD4185) that is on only while the bus E-stop and the
Nano's enable are both high, and a low-side N-channel MOSFET (AOD4184A)
switched by the Nano's PWM. A B340A freewheel diode sits across each
output.

**Board:** S, 70 × 100 mm · **MCU:** Arduino Nano ·
**Generation:** G3 · details in [`slice.yaml`](slice.yaml)

**Site:** [schematic, board renders, fab outputs and case](https://feastorg.github.io/hardware/Slice_HEAT/)

## Connections

J4-J6 and J3 sit on the right-hand edge, top to bottom, and wires enter
from that edge. Each position of J3 is marked beside it. The bodies of J4-J6
cover their own names once fitted, so the front also has a legend at the top,
which names them from the top down, and marks to the left of them: on each, the upper terminal is + and the lower
one is -. The back names all six. The bus socket on this board is J2.

| Ref | Label on the board | What it carries |
| --- | --- | --- |
| J4 | HTR1+ / HTR1- | heater 1: pin 2 HTR1+, pin 1 HTR1- |
| J5 | HTR2+ / HTR2- | heater 2: pin 2 HTR2+, pin 1 HTR2- |
| J6 | VHTR+ / VHTR- | 12 V heater supply in: **pin 2 VHTR+**, pin 1 VHTR- (PGND) |
| J3 | TC2- TC2+ TC1- TC1+ GND TH2 GND TH1 | pins 5/6 TC1+/TC1- (U2), pins 7/8 TC2+/TC2- (U3), pins 1/2 TH1 (TMSTR1)/GND, pins 3/4 TH2 (TMSTR2)/GND |
| J1 | 5V BUS, NOT QWIIC (back) | JST SH, 4 pin: pin 1 GND, 2 +5V, 3 I2C_DAT, 4 I2C_CLK |

J1 has the Qwiic plug and pin order, but it is not 3.3 V Qwiic: its supply
pin is +5V, and SDA and SCL are the slot bus lines, untranslated. Do not plug
in a 3.3 V Qwiic module.

J4-J6 are Phoenix Contact SPT 2,5/ 2-H-5,0 (1990973): 2-position
push-in, 5 mm pitch, 24 A, 0.2-4 mm2 rigid or 0.2-2.5 mm2 flexible
wire, 10 mm strip length. J3 is a Phoenix Contact PT 1,5/ 8-3,5-H
(8-position push-in, 3.5 mm pitch); its pin 1 (TH1) is the bottom
position. The thermistor inputs have 10k pull-ups to +5V (R1/R2). Each reaches
the Nano through 1k (R21/R22) and a clamp to GND and +5V (D5/D6, BAT54S), so
12 V on TH1 or TH2 by mistake puts about 7 mA into the clamp and does not reach
A0 or A1 unlimited (calculated). They are for thermistors only: never more than
12 V.

J4-J6's holes are 1.3 mm. Phoenix asks for 1.2 mm, but at JLC's tolerance such a hole can come
out at 1.12 mm. Phoenix's sheet gives no pin size. The 3D model draws the pin 0.8 mm square, which
is 1.13 mm across its corners.

## Nano pin map

| Pin | Net | Purpose |
| --- | --- | --- |
| D2 | ESTOP_SNS | E-stop input (buffered bus E_STOP), LOW = stop |
| D3 | INT | bus INT |
| D4 | SYNC | bus SYNC |
| D5 | LED | WS2812B status LED |
| D6 | SS2 | thermocouple 2 chip select |
| D7 | DATA | MAX31855 SO |
| D8 | SS1 | thermocouple 1 chip select |
| D9 | CLK | MAX31855 clock (software SPI, 3.3 V shifted) |
| D10 | PWM2 | heater 2 low-side gate |
| D11 | PWM1 | heater 1 low-side gate |
| D12 | HTR_EN | high = high-side switches may turn on |
| A0 / A1 | TMSTR1_ADC / TMSTR2_ADC | thermistor inputs TH1 / TH2 (unused by the sketch) |
| A4 / A5 | I2C_DAT / I2C_CLK | bus I2C |

## Status

- Built: not yet built. The silkscreen title reads
  `BREAD Slice / Heating Element / Controller / SLC_HEAT / G3 r1 12-2026`.
- Assembly: snap the JLC panel's rails off and sand the edge before soldering the
  hand parts; a break-off tab sits partly in front of D1.
  Hold J1 while snapping: the other tab sits in front of its mounting pad next
  to pin 4 (SCL).
- Tested: no bench records yet. The sketch compiles but has not run on
  hardware. The 3.5 A thermal check is
  [#4](https://github.com/feastorg/Slice_HEAT/issues/4).
- Known issues:
  [#4](https://github.com/feastorg/Slice_HEAT/issues/4) (bench check at
  3.5 A),
  [#5](https://github.com/feastorg/Slice_HEAT/issues/5) (firmware past
  the draft),
  [#15](https://github.com/feastorg/Slice_HEAT/issues/15) (a schematic
  tidy-up on the max31855k sheet).

## Use

The 5 V buck starts at about 7.6 V on the bus (8.1 V at most) and stops at about 6.7 V (7.4 V at
most), so it stays off while only USB feeds the Slice. USB still puts about 4 V on the bus of an
unpowered Loaf: do not plug USB into a Slice there. Unplug it before you switch the Loaf off: other
Slices may lack this protection.

Without USB, a bus dip below about 7.4 V resets the Nano: both heaters go off and stay off until you
send a new target.

Firmware: [`firmware/HEAT.ino`](firmware/HEAT.ino), a draft. It reads the
e-stop (D2 on a Nano) with no internal pull-up, as
[Slice firmware](https://github.com/feastorg/bread-infra/blob/main/spec/slice/firmware.md#e-stop-input)
requires of a G3 board.

### Ratings

- Heater supply: 12 V only, on its own terminal block J6 (VHTR+ and
  VHTR- = PGND), not from the bus. Fit an external 8 A slow-blow fuse
  in the + lead, at the supply.
- Up to 3.5 A per channel, 7 A for both together.
- Resistive heaters: up to 3.5 A per channel. An inductive load (solenoid,
  fan, pump) relies on the on-board freewheel diodes D3/D4 alone, and they
  are B340A parts rated 3 A average: keep inductive loads to 3 A per
  channel.
- PGND meets the logic ground at one point on the board, through R23 (100 Ω, 1 W). So the
  heater current stays in J6's wires, also when the heater supply shares its negative with the
  Loaf's: in simulation 3 mA of 7 A goes through the bus ground. With a separate supply, R23
  holds PGND within 0.2 V of the logic ground between switching edges, which the low-side
  gates need.
- The bus ground (J2 pins 1, 5 and 10, GNDPWR) meets the logic ground
  only at NT1, beside the buck converter.
- Copper: 1 oz (35 µm) on both layers of a 1.6 mm board. The
  narrowest cut through the heater supply (VHTR) and return (PGND)
  copper is 4.79 mm, a rise of about 9 K at 7 A by IPC-2221 (external
  layers); each channel's own path rises 6.5 K or less at 3.5 A.
- FET heat: the drain tabs of Q2-Q4 sit on 1.74-1.93 cm2 of 1 oz
  copper each (F.Cu and B.Cu, joined by thermal vias; Q1 4.95 cm2), less
  than the 1 in2 of 2 oz behind the datasheets' RθJA. At 3.5 A and
  100 % duty, with RDS(on) at TJ 125 C, the AOD4184A low side dissipates
  0.20 W and the AOD4185 high side 0.38 W, so TJ at 50 C ambient is at
  most about 70 C and 88 C. These are estimates: RθJA is assumed to be
  100 C/W, not measured. Bench check before relying on 3.5 A: run
  both channels at 3.5 A for 30 minutes with a thermocouple on each FET
  tab (Q1-Q4).

### Warnings

- **Fit an independent thermal cut-off in series with each heater**, rated for
  its current and set above its working temperature. The E-stop on this board
  is one chain: if U4 fails with its output high, the P-FETs stay enabled and
  D2 reads the same wrong level, so neither the hardware nor the sketch sees
  the stop.
- Connect J6's minus first and remove it last, with the supply off. With plus
  connected and minus loose, the heaters stay cold: PGND rises to about 3 V, and
  only about 30 mA returns through R23 and the bus ground (simulated, for a supply that
  shares its negative with the Loaf's).
- Thermocouples: use insulated (sheathed or ungrounded-junction) probes.
  A junction touching a live heater conductor puts up to 12 V on T+/T-,
  far past the MAX31855's absolute maximum of VCC + 0.3 V (3.6 V on its
  3.3 V supply), and can destroy it. In a tank, a grounded junction or a bare
  bead also joins the water to the Loaf's ground, as the probes of AQPH, AQOR,
  AQEC and AQDO do, and upsets their readings.
- Heater supply polarity: J6 pin 2 is + (VHTR+), pin 1 is - (VHTR-).
  Reversed, the TVS D2 and the MOSFET body diodes with the freewheel
  diodes conduct straight across the supply until the external fuse
  opens, and C18 (polarised) is reverse biased. There is no
  reverse-polarity protection on the board: check the polarity before
  connecting the supply.
- The heater supply may also be the Loaf's supply, or share its negative. Swapped wires at J6
  then short it through D2 and the MOSFETs, as with any supply, and only the fuse at the
  supply's + opens it. R23 keeps that short off the bus ground: about 0.1 A goes that way, and
  R23 takes 0.6 W, or up to 1.4 W if D2 burns open first and no fuse is fitted.

### E-stop

The bus E_STOP line (J2.6) must be high for the heaters to run.
Unwired, a 100 k pull-down (R17) holds it low and the heaters stay off: the
74LVC1G17's input leakage (up to 5 µA) lifts it at most 0.5 V, below the
1.21 V low threshold.
JP1 (BENCH, open by default, marked OPEN IN LOAF) pulls the line high
through R18 (10 k) for use off the Loaf; leave it open in a Loaf.

### Running the sketch

> **Draft firmware.** `firmware/HEAT.ino` is a minimal first sketch: it
> compiles but has not run on hardware, and it needs review and revision.
> Still to come: per-channel I2C reads (a read now returns channel 1
> only, and an I2C write sets both channels), a command watchdog, and the
> port to bread-slice-core ([#5](https://github.com/feastorg/Slice_HEAT/issues/5)).

> **If the Loaf's controller dies, the heaters keep going** to their last target. The
> e-stop does not trip by itself: a crashed controller that still has power holds
> the line at run.
>
> **The I2C address is 22 (0x16).** Up to 2026-12-27 it was 6, one of those that I2C reserves
> (0 to 7). A controller set up for 6 no longer finds a Slice with this sketch: set it to 22.
> To keep the old number, add the line `build_flags = -DI2C_ADR=6` to
> `firmware/platformio.ini` and build the sketch again. If there is a `build_flags` line
> already, add `-DI2C_ADR=6` to it.

> **What the sketch does not guard against.** A thermocouple that has fallen off the
> heater, or one stuck at a believable temperature, is only caught by the no-rise
> fault below, after minutes at full power, and not if its reading still rises. A
> reading near the target gives less than full power, and takes longer. And there is no command
> timeout: a target stays until a new command, a stop, a fault or a reset. Give
> every heater its own thermal cutoff.

Build it with `pio run` in `firmware/`; `make -C test/host` there runs its host
tests, after `pio pkg install`. Over serial at 115200 baud send `<ch>,<target C>,<ramp C/min>` (ch 1, 2 or 0
for both; target up to 90, 0 or less is off; ramp 0-10000, 0 steps straight to
the target). `OFF` turns both heaters off at once, `OFF 1` or `OFF 2` one of them, and
sets the target to 0; it clears no fault and no E-stop latch. It counts in lower case too, and at the
end of any line, also behind half a line that was cut, in a line that is too long or one with a zero byte:
refused there, it would leave the heater on. So `1,60,0 OFF` turns both off. With anything but spaces
behind it, it is no `OFF`.
Two of them in one line, as when the line end between `OFF 1` and `OFF 2` was lost, turn both heaters off.
A line that stops for 5 s before its end is dropped then, with the answer
`ERR: line cut, send it again`, so half a target cannot heat later. An `OFF` that waits like that counts
then, and one in dropped input when the drop ends. A line that is malformed or out of range answers `ERR` and changes
nothing; a good one has no reply. End each line with LF or CR LF: with CR alone nothing runs, and an
`OFF` takes 5 s. The sketch prints
setpoint, temperature and duty for both channels once a second. Its I2C address is
22, the slice's default in `slice.yaml`. An I2C write of two floats, target and
ramp, sets both channels. It has the same limits; a target outside them is ignored,
and `ERR: I2C target refused` is printed on serial.
Earlier versions of the sketch took targets up to 100. One above 90 is refused now,
and the target from before it stays in force: an I2C controller gets no answer, so send
ramp 0 and read the setpoint back. Such a target could overshoot into the over-temperature fault at 100 °C.
In simulation with heaters of 20 to 1000 J/K at 42 W, and a sensor that lags up to 30 s,
a target of 90 overshoots to 95 °C at most.
The last command counts, whether it came over I2C or serial: an I2C target or the byte
0x43 replaces the serial lines begun before it that still wait, and each answers
`ERR: STALE, send it again`. Only an `OFF` always counts, however old it is, and also
while input is dropped after `ERR: OVERRUN`; a target of 0 does not. I2C has no `OFF`: a target of 0 with ramp 0 turns both heaters off, but
like any target it also clears a fault. After an E-stop, leave a pause between the 0x43 and a
target: one that arrives before the sketch has acted on the 0x43, at most one loop
pass or about 11 ms, is dropped with no message.

A controller that keeps sending its target wins against a line typed by hand: it drops
what has been typed so far. In simulation, with a target every 100 ms, 1 of 60 typed
`0,0,0` got through, and 59 of 60 sent in one go. Even those last only until the
controller's next target. An `OFF` gets through, but lasts no longer. So send whole lines, and to stop the heaters while a controller is running, use the
E-stop.

A heater goes off on the first bad reading of its thermocouple, and heats again
only after four good ones in a row, one second. A bad reading is any fault the
MAX31855K reports (open, shorted to GND or VCC), a frame that is no reading at all,
as from a converter that is dead or has no supply, and a temperature below -40 °C or
above 1350 °C, as from a reversed thermocouple on a hot heater; it prints as `nan`. Three in
a row on either channel, or a temperature above 100 C, are a fault: the sketch drops
HTR_EN and both PWMs until the next command, and sets both targets to 0, so a command
for one channel does not restart the other. That goes for a channel you do not use
too, so both need a thermocouple.

**A shorted low-side FET.** A FET that fails usually conducts all the time, and its
heater is then at full power whenever the high-side switches are on. So the sketch
raises HTR_EN only while one of the PWMs is above 0. Without a target, and after an
`OFF`, such a heater stays off. In use alone it still holds its target: HTR_EN switches it
on and off four times a second at most. In simulation it overshoots a target of 60 °C by up to 13 °C; near
90 °C a fast heater can so pass 100 °C, which is a fault.

HTR_EN is shared, so while the other channel heats, the shorted one heats with it. When
a channel's PWM has been 0 for a minute, and its temperature then rises to 10 °C above
its lowest reading since, and 5 °C above the hottest that the other channel has been in
that time, the sketch prints
`ERR: WARMING WHILE OFF on channel 1, heaters off` and holds both heaters off as for any
other fault. In simulation that comes after 1 to 46 minutes, depending on the heater. What it does not see:

- a shorted FET while the other channel is off, since HTR_EN then switches the heater;
- one while the other channel is hotter, or has been since: the heater can get about 10 °C
  hotter than that, and a fast heater more;
- a heater so fast that it passes 100 °C first, which is the over-temperature fault.

Something else that heats the channel by 10 °C while it is off, such as hot water, sets
off the fault too. So can a small heater whose sensor is much faster than the other
channel's, when the two share heat. A new command clears it, but does not repair the FET, and it allows
another minute and another 10 °C: in simulation a shorted heater of 200 J/K went to 70,
75, 94 and then 100 °C with four commands, one after each fault. A controller that keeps
sending its target does the same by itself. So send `OFF`, let the heater cool down, and
if the fault comes back, take the board out of use.

**No rise.** When a heater has been at full power for 120 s in all and its temperature
has risen less than 2 °C in that time, the sketch prints
`ERR: NO RISE on channel 1, heaters off` and holds both heaters off as for any other
fault. A false trip only turns the heaters off, so I chose a short time, which stops a
loose thermocouple early. The two numbers are starting points, not measurements, and a
slow heater needs a longer time.

A heater slows down as it gets hot, so what counts is the time it takes for 2 °C just
below its highest target. With 120 s, a healthy heater that rises less than 1 °C a
minute there faults on its way up. To measure yours:

1. Build with `-DNO_RISE_MS=0`, which switches the check off (`build_flags` in
   `firmware/platformio.ini`). Stay with the heater until the check is on again.
2. Heat to the highest target you will use, with the largest load and the lowest
   supply voltage.
3. Watch the status lines, and time the last 2 °C on the way up over which they show
   100 %.
4. Set `-DNO_RISE_MS=` to twice that, in milliseconds, but not below 120000: a shorter
   time stops a fast heater before its sensor has warmed up.

A heater too weak to reach its target ends at full power with no rise, and faults with
any time: lower the target. `-DNO_RISE_DELTA_C=` changes the 2 °C. After a cold load has
taken the heater down, 2 °C above the lowest reading when the time is up is enough.

The time counts from full power. A reading stuck closer to the target gets there later,
so the fault takes longer:

| Stuck under the target by | Fault after |
| --- | --- |
| 13 °C or more | 120 s |
| 12 °C | 123 s |
| 5 °C | 182 s |
| 2 °C | 335 s |
| 1 °C | 590 s |
| 0.25 °C | 2120 s |

A noisy reading takes longer still: at 1 °C under the target with 0.5 °C rms of noise,
half of 20 simulated runs took over 28 minutes and the longest 140, and with 1 °C rms it
was not caught in 4 hours. So one
stuck within about 1 °C of the target may never be caught. The heater's own thermal
cutoff has to cover that.

Leave a pause between commands, otherwise bytes are lost: the receive buffer
holds 63. When it has been full, the sketch turns both heaters off, sets both
targets to 0, prints `ERR: OVERRUN, heaters off`, and drops everything it receives but
an `OFF` until the line has been idle for 100 ms. It does that because the lost bytes may
have been a target of 0, and what is left can join up into a target that was never
sent. A new command heats again. An I2C target is taken meanwhile; if the buffer fills
up again after it, both heaters go off again, without a new message.

Watchdog: a 250 ms hardware watchdog resets the Nano if the loop hangs. HTR_EN and
the PWMs then float, which turns both heaters off, and the sketch starts with both
targets at 0. It prints `HEAT ready.` and what reset the Nano, for example
`Reset: watchdog.`; optiboot hides that from the sketch, and it then usually says
`unknown`. A reset also ends the E-stop latch, but heating needs a new target.
Recovery works with the "New Bootloader" (optiboot) and with no bootloader. With the
old one (ATmegaBOOT) the Nano may keep resetting before it reaches the sketch, until
its power is cycled: I read that in the bootloader's source and have not tested it.

The E-stop latches. E_STOP low (read on every loop pass, and caught between
passes by a falling edge on D2/INT0) turns both heaters off and sets both
targets to 0, and the sketch ignores commands while latched, over I2C too. Releasing
the E-stop does not restart anything: clear the latch with `C` on serial
or the single byte 0x43 over I2C (it clears only with E_STOP high), or
reset the Nano, then send a new target. A line begun before a stop or a fault,
or during a stop, does not count afterwards, except an `OFF`: it answers
`ERR: STALE, send it again`.
The hardware cut through the
high-side P-FETs works without the sketch.

The status LED is blue while the sketch starts, green while it runs, red while E_STOP is
low, and amber while a fault or the E-stop latch holds the heaters off.
