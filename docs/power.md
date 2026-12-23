# Powering YadokariBot

[日本語](power_ja.md)

Both battery packs listed below (1000 mAh and 2400 mAh) have been tested on YadokariBot. For conversation and expressions at a desk, use the Atom’s USB-C port alone.

| Use | Parts | Battery size and weight | USB connection |
| --- | --- | --- | --- |
| Untethered walking | [DTP673450-2P(PHR) 2400 mAh](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6APF) + PowerBoost 1000C | 34 × 53 × 13.4 mm, ≤50 g | PowerBoost microUSB with the battery attached |
| Lighter build | [DTP603450(PHR) 1000 mAh](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-4YZN) + PowerBoost 1000C + separate charger | 34 × 51 × 6 mm, ≤22 g | Remove the pack to charge separately. **Leave PowerBoost microUSB disconnected.** |
| Desktop use and programming | Atom and a USB cable | No battery | Atom USB-C |

This guide assumes a stock [Adafruit PowerBoost 1000C, #2465](https://www.adafruit.com/product/2465) and the protected LiPo packs listed above. Packs of equal capacity can have different current ratings and connector polarities.

## Before connecting power

**Use one power path into the robot at a time.** Disconnect USB power and the battery before changing the wiring.

- **Running on PowerBoost** — Leave Atom USB-C empty. The assembly example connects the PowerBoost `5V` and `GND` outputs to the corresponding pins of CH7 on the U222 servo driver. Leave the signal pin open. The PowerBoost `USB` pin is a charging input.
- **Using Atom USB-C** — Disconnect both PowerBoost output wires from the robot first, even for flashing. The Grove connection links the supply rails, so switching off boost alone can leave external voltage on the output. See the [Atom schematic](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/681/main_board_schematic.pdf) and [PowerBoost pinout](https://learn.adafruit.com/adafruit-powerboost-1000c-load-share-usb-charge-boost/pinouts).

**Feeding 5 V through CH7 or Grove is a project-specific arrangement outside the manufacturer’s specified input.** [M5Stack specifies 9–24 V through the U222 DC jack](https://docs.m5stack.com/en/unit/Unit_8Servos2-I2C). Leave the DC jack empty in all configurations here. The shared 5 V / 3 A output rating applies when powered through that jack.

Check **positive and negative pin positions** on both sides. Two-pin JST-PH connectors can have reversed wiring. Keep the battery clear of screws, board edges and pressure from the shell. Route wiring away from the legs. Supervise charging and stop using a swollen or unusually hot pack.

## Walking with the 2400 mAh pack

The [DTP673450-2P(PHR)](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6APF) is a factory-built 3.7 V parallel pair. Its [data sheet](https://www.sengoku.co.jp/item/pdf/DTP673450-2P.pdf#page=4) specifies **1.2 A maximum continuous charge** and **2.4 A maximum continuous discharge**. The stock nominal 1 A charge rate is below that charge limit. Whole-robot peak current remains unmeasured.

1. Connect the pack to the two-pin JST-PH battery connector on the PowerBoost.
2. Leave the pack connected and plug a 5 V USB supply rated for at least 2 A into **PowerBoost microUSB**. Yellow indicates charging and green indicates completion.
3. Unplug that USB cable to return to battery operation. Leave the robot wiring in place.

While plugged in, the load takes priority. Walking can slow charging. The battery can supplement the input when needed. Keep the battery attached to operate the PowerBoost. See the [MCP73871 power path, page 20](https://ww1.microchip.com/downloads/en/DeviceDoc/MCP73871-Data-Sheet-DS20002090F.pdf#page=20).

Use the 7 oz crown with the 36.4 × 17 mm front opening. For mounting and cable routing, see “Add the LED strip and battery” in `hardware/README.md` in the repository. [Check polarity](https://learn.adafruit.com/adafruit-powerboost-1000c-load-share-usb-charge-boost) and connect the pack last.

The older 39 × 12 mm opening cannot pass the 13.4 mm pack. Use the current crown and never force the pack through. Check that the shell and terminals exert no pressure and that the legs move freely.

## Reducing weight with the 1000 mAh pack

The [DTP603450(PHR)](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-4YZN) is 6 mm thick and fits vertically behind the body with its top through the crown opening. The [manufacturer’s v2.0 data sheet](https://www.sengoku.co.jp/item/pdf/SPE-DTP603450%28PHR%29-3.7V-1000mAh-en-2.0ver.pdf#page=4) specifies **500 mA maximum continuous charge** and **1 A maximum continuous discharge**.

**Use PowerBoost only for boosting with this pack. Never power its microUSB port while the 1000 mAh pack is attached.** This applies even at full charge or with boost switched off. Charging can exceed 500 mA. A lower-rated USB supply cannot guarantee a safe charge current.

Stop the robot, unplug the pack from PowerBoost and use a compatible single-cell charger with a 4.2 V termination voltage and charge current no higher than 500 mA. Recheck polarity before reconnecting the pack.

At 3.7 V and 90% conversion efficiency, a 1 A battery limit allows about 0.64 A at 5.2 V. Available output falls as battery voltage drops. Check battery current before combining walking, speech and lights.

## Desktop use without a battery

The [AtomS3R Cam USB-C port](https://docs.m5stack.com/en/core/AtomS3R-CAM) supplies the display and legs through Grove in this build. A data cable also supports flashing and serial commands. Some PC ports cannot supply the servo current.

Atom USB-C cannot charge the PowerBoost battery. PowerBoost microUSB cannot program the Atom or carry its serial data.

Cable drag can prevent turns. Leave slack in a flexible cable and keep it away from the legs and the desk edge.

## Choosing another supply

A regulated 5 V supply in the 1 A continuous class is a starting point comparable to the PowerBoost 1000C. The robot’s total maximum current is unknown. A 1 A rating cannot guarantee every motion.

| Check | What to allow for |
| --- | --- |
| Output | Voltage stability at servo startup and reversal, plus the Atom, display, audio and LEDs. |
| Discharge | Battery current at low charge, including margins for protection circuitry, connectors and wiring. |
| Charging | Match chemistry, series count, final voltage and current including tolerances. Use protected 1S packs rated 3.7 V nominal and 4.2 V full with the PowerBoost 1000C. |
| USB operation | For concurrent charging and operation, use a power path that prioritizes the load. Check power bank pass-through limits, switching interruptions and idle shutoff. |

### Estimating current

- **Robot side** — The [FS0307 specification](https://www.pololu.com/file/0J1429/FS0307-specs.pdf) gives 400 mA stall current at 4.8 V per servo. Four stalled servos alone could draw 1.6 A. This is a stall calculation, not a walking measurement.
- **Battery side** — Estimate current as `output voltage × output current / (battery voltage × efficiency)`. Supplying 5.2 V at 1 A takes about 1.56 A at 3.7 V and 90% efficiency, or 1.91 A at 3.2 V and 85%.

### Checking the assembled robot

Clear the legs and test startup, waving, walking and turning in order. Check for resets and flicker at the intended volume and LED brightness. Firmware does not throttle motion based on current.

**The green LED on the U222 warns of undervoltage.** It lights below 4.5 V on the Grove side. Stop and check supply and wiring. The green LED on PowerBoost indicates charge completion.
