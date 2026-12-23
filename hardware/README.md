# Building YadokariBot with a 7 oz paper cup

**English** | [日本語](README_ja.md)

Start with the [parts list](../README.md#what-youll-need) and [upload the firmware](../README.md#1-upload-the-firmware) before fitting the legs. For the optional lighting and battery, see [steps 01–09](#add-the-led-strip-and-battery).

## Print the parts

[Assembled view](renders/yadokari-bot.png) · [Body and crown openings](renders/yadokari-bot-openings.png)

One robot needs eight parts made from four models. Choose one of these printing options.

- **STL files** — Load the four files linked in the table below into your 3D printer’s slicer. Use the quantities and orientations shown.
- **Bambu Studio** — Open [yadokari-bot.3mf](yadokari-bot.3mf) to load the part layout and print settings together. Plate 1 holds the body, four legs and the crown. Plate 2 holds both servo covers. Print both plates.

| Part | Qty | Print and fit details |
| --- | ---: | --- |
| [Body](stl/yadokari-bot-01-body.stl) | 1 | The frame is part of the body. Each 17 × 20.5 mm side opening gives access to USB-C and Grove. |
| [Leg](stl/yadokari-bot-02-leg.stl) | 4 | Print the same part four times. Place the flat face with the screw hole on the bed, with the servo horn recess facing up. |
| [Crown](stl/yadokari-bot-03-crown.stl) | 1 | The cup mounting ring has clips for the LED strip and a 36.4 × 17 mm battery opening on the face side of its base. |
| [Braced servo cover](stl/yadokari-bot-04-cover.stl) | 2 | Print the same part twice, with the flat outer face down and the center rib up. Use one per side. |

The 3MF uses a Bambu Lab A1 mini with a 0.4 mm nozzle, Bambu PLA Matte, a 0.20 mm first layer and 15% infill. Bambu Studio estimates **4 h 22 min and 68.2 g** in total.

| Plate | Layer height | Walls | Support | Estimate |
| --- | --- | --- | --- | --- |
| 1 · Body, legs, crown | 0.16 mm | 4 | Automatic tree | 3 h 53 min · 63.77 g |
| 2 · Covers | 0.10 mm | 3 | Off | 29 min · 4.43 g |

## Assemble and wire the body

[Assembly video (1:28)](renders/yadokari-bot-assembly-en.mp4) · [Wiring diagram](renders/yadokari-bot-wiring-en.png)

https://github.com/user-attachments/assets/654ee5ed-4ee1-45df-b60d-2bda238f3fe1

**Keep the U222 servo driver outside the body until all cables are connected.**

Disconnect USB and the battery. Remove all support material from the windows and around the posts. The claws mark the front.

Use one short screw and two long screws from the accessory pack for each FS0307 servo. **Only the two crown screws need to be purchased separately.**

| Part | Qty per robot | Screw diameter × length under the head |
| --- | ---: | --- |
| Servo horns | 4 | Short screws supplied with the servos (likely 1.6 × 3 mm) |
| Servo covers | 8 | Long screws supplied with the servos (likely 1.6 × 5 mm) |
| Crown | 2 | Purchased separately (**M2.5 × 6 mm** recommended) |

Measure length from the underside of the head to the tip. We estimated the sizes of the supplied screws from a photo taken against a 1 mm grid. Use length to tell them apart.

In the model, a 6 mm crown screw passes through the 1.6 mm base and extends 4.4 mm into the body, leaving 0.6 mm clear at the bottom of the 5.0 mm pilot hole.

| Video | What to do |
| --- | --- |
| 0:04 | Lay the 3-pin plug flat, with the contacts in a line from front to back. Slide it horizontally inward through the window just behind the post. Shift the wires forward and lower the servo into its angled seat with the white shaft toward the front. Seat all four servos this way. Leave the screws out for now. |
| 0:10 | Place one cover over the front and rear servos on one side. Fit the center rib between their mounting tabs. Once both ends sit flush, insert the servo mounting screws through the cover and tabs into the body. Tighten gradually in alternating order. Repeat on the other side (four screws per side, eight total). |
| 0:16.5 | Tilt the black housing at the top of Glass2 toward you. Seat the lower edge of the clear panel in the front slot, then pivot the top back toward the frame, keeping the lower edge in the slot. |
| 0:22 | If using the Atomic Echo Base, stack it under the Atom first. Slide the Atom into the upper slot from the rear. Through the side opening, USB-C should be above Grove. |
| 0:29 | Connect the servos to CH0–CH3 in this order, from the robot’s perspective — front left, front right, rear left, rear right. |
| 0:39.5 | Route the first Grove cable under the frame from the front socket on the lower tier of the U222 to the **right socket as you face Glass2**. |
| 0:48.5 | Run the second cable from the **left socket as you face Glass2**, through the side opening to the Atom. |
| 0:57.5 | Slide the U222 in from the rear, lower tier first, until nearly flush. If it catches, withdraw it and check the front plug and wires. |
| 1:01 | [Check the wiring](#wiring-and-leg-fit), center the servos over USB, then disconnect power and secure each horn and leg with a short screw. |
| 1:04.5 | Point the crown window toward the face and fasten the crown from above with the two extra screws (M2.5 × 6 mm recommended). |
| 1:10 | Check the cable paths from all sides. If adding [lights or a battery](#add-the-led-strip-and-battery), leave the cup off and skip ahead to that section. |
| 1:19 | Tuck both side cables inward and seat the cup fully over the crown. |
| 1:23 | The finished robot waves its right front leg, on your left as you face it. |

**Check cover fit before tightening.** The cover reduces screw engagement by about 0.90 mm compared with fastening the tabs alone. If the cover lifts, bows or pinches a wire, remove it and check the rib and the shaft openings. Never pull a raised cover down with the screws.

### Wiring and leg fit

**Check the black wire on each Grove plug.** Facing Glass2, the black wire is at the bottom of the left socket and the top of the right one. Looking straight into each socket, it is at the far right on the Atom with USB-C above Grove, and at the far left on the U222’s lower front socket.

**Fit the legs with the servos centered and power disconnected.** The FS0307 single-arm horn should press fully into the recess by hand with little sideways play. The recess is 6.0 mm across, the arm slot is 3.30 mm wide and the screw seat is 0.52 mm thick. Angle the front legs slightly forward and the rear legs slightly back. Tighten the center screw. A mark across the screw head and leg makes it easy to spot loosening after the first walk.

Continue with the [first walk](../README.md#3-get-walking) and [leg calibration](../README.md#4-calibrate-the-legs).

## Add the LED strip and battery

[Installation video (1:16)](renders/yadokari-bot-options-en.mp4)

https://github.com/user-attachments/assets/271d9944-5f5b-4e51-974d-08f34ce8f200

**Disconnect USB and the battery before changing any wiring.** Read the [power guide](../docs/power.md#before-connecting-power) before using CH7. This project uses CH7 for power, outside [M5Stack’s specified input](https://docs.m5stack.com/en/unit/Unit_8Servos2-I2C). Leave the U222 DC jack empty. Keep the Atom’s USB-C unplugged while the PowerBoost output is connected.

| To install | Follow these video steps |
| --- | --- |
| LED strip only | 01 → 02 → 04 → 05 → 06 |
| Battery and PowerBoost only | 01 → 03 → 04 → 07 → 08 → 09 |
| Both | 01–09 in order, fitting the strip before the battery |

![Wiring diagram for the LED strip on CH4 and PowerBoost on CH7](renders/yadokari-bot-options-wiring-en.png)

| Step | Installation |
| --- | --- |
| 01 | Remove the cup. Slide the U222 out through the back, leaving the servo and Grove cables attached. |
| 02 | Connect the three-pin end of the [A035 strip](https://docs.m5stack.com/en/unit/Unit_RGB_LED) adapter to **CH4**. Black goes to GND, red to 5V and yellow to signal. Leave white disconnected. The spare Grove socket carries I²C traffic that can trigger the LEDs. |
| 03 | Connect the [PowerBoost output](https://learn.adafruit.com/adafruit-powerboost-1000c-load-share-usb-charge-boost/pinouts) to **CH7**, matching 5V and GND. Leave the signal pin open. |
| 04 | Slide the U222 back in until flush, keeping the wires clear. |
| 05 | Pass the CH4 cable through the rear opening in the crown base. Connect it to the strip’s input on the white circuit board. The four positions are black (GND), red (5V), yellow (signal) and white (unused), in that order. |
| 06 | Curve the strip around the inner wall with the LEDs facing outward. Rest the bottom edge on the ledge and tuck the top edge under both clips. |
| 07 | Secure the PowerBoost above the U222 on the back of the frame. Viewed from behind, the components face you, microUSB is on the left and the switch is at the bottom. |
| 08 | Feed the battery plug down through the rear opening. Seat the lower end of the 2400 mAh pack in the front opening and tilt the wire end toward the rear. Secure the pack without squeezing it. |
| 09 | Check polarity on the pack and board. Connect the battery’s JST-PH plug to the white PowerBoost socket last. |

Keep the wires clear of the legs and check that the cup puts no pressure on the pack or connectors.

## Inspect the Blender model

The [Blender file](yadokari-bot.blend) opens with the cup on. In the Outliner, expand `2_Hardware_References` and hide `Paper cup 7 oz` to see inside. Toggle `Cables` for the servo and Grove wiring. Enable `Battery 2400 mAh`, `PowerBoost 1000C` or `LED strip A035` to see each option with its wiring. Plug depths, cable bends and fasteners are illustrative.

The eight objects in `1_Printable_Parts` include the four current legs and `04_servo_cover_R` and `04_servo_cover_L`. Hide `2_Hardware_References` to isolate the printed parts.

[YadoCarry](carry/README.md) doubles as a strap holder and tabletop stand.

[Apache License 2.0](../LICENSE) · [Copyright notice](../NOTICE)
