# YadoCarry

**English** | [日本語](README_ja.md)

YadoCarry is a strap holder and tabletop stand for the [7 oz paper cup version of YadokariBot](../README.md). The light blue base supports both servo mounts. The yellow latches follow the slope of the servo covers to keep the robot from lifting out.

![Left, YadokariBot with its paper cup shell and strap attached. Right, the empty holder and both latches.](renders/carry.png)

**Prototype.** Both latches have been fitted to a physical robot. Strength, retention after repeated use and balance with a battery installed remain untested. Keep the robot powered off and its legs still while it is in the holder.

## What you’ll need

| Printed part | Qty | Orientation |
| --- | ---: | --- |
| [Holder](stl/yadocarry-01-holder.stl) | 1 | The side of the base with a single raised bump faces the claws. |
| [L latch](stl/yadocarry-02-latch-l.stl) | 1 | The robot’s left, on your right as you face it. |
| [R latch](stl/yadocarry-02-latch-r.stl) | 1 | The robot’s right, on your left as you face it. |

Supply a **strap with a clip at each end**. The eyelets at the top of the holder have a 6.8 mm bore and are 12 mm deep, with 91 mm between centers. If you wear the strap around your neck, choose one with a breakaway clasp.

The holder measures 106 mm wide × 78.6 mm deep × 103 mm tall. It fits the 7 oz paper cup shell. A regular-size Cup Noodles container is too large.

## Print settings

Load all three STL files from the table above into your slicer and lay each latch on its flat side. In Bambu Studio, you can open [yadocarry.3mf](yadocarry.3mf) instead to load the print settings and all three parts on one plate. The illustrations show yellow latches for clarity. The print uses one filament.

| Item | 3MF setting |
| --- | --- |
| Printer | Bambu Lab A1 mini, 0.4 mm nozzle, textured PEI plate |
| Filament | Bambu PETG Translucent |
| Layers and walls | 0.20 mm layers, four walls, five top and five bottom layers |
| Infill and supports | 25% gyroid infill, no supports |
| Slicer estimate | About 2 h 18 min and 39.6 g for all three parts |

In the [Blender model](yadocarry.blend), the three printable parts are in `0_Carry_Print`. Hide `1_Strap_Reference` and `2_Robot_Reference` to see the holder and latches alone.

## Fit and remove the holder

![Both latches slide in from the outside. The thicker lower rail projects toward the face.](renders/insert.png)

1. **Test the latches.** Remove any strings or burrs. Try each latch in the empty holder with the thin spring on top and the thicker lower rail projecting toward the face. If a latch resists, check that it is on the correct side. Never force it.
2. **Seat the robot.** Remove both latches, center the legs and switch off the robot. Lower it straight onto the base so each arm passes between a front and a rear leg. Check that both servo mounts rest on the base and that the wires are clear of the latch slots.
3. **Lock both sides.** Gently pinch the upper and lower tabs together. Slide the latch all the way into the slot from the outside and release the tabs. Check that the small hook springs back into place inside the arm. Give each latch a gentle outward pull without pinching the tabs. Both should stay in place.
4. **Attach the strap.** Clip each end to an eyelet. The latches sit over the servo covers, so check the paper cup separately. If it feels loose, apply thin double-sided tape where the inside of the cup touches the crown.
5. **Check before lifting.** Support the robot by hand just above a padded surface. Check the balance, cup, latches and clips. Do not suspend the robot if a hook fails to spring back, either latch slips or a printed part shows cracks or stress whitening.

![Cross section showing the angled lower edge of the latch above the servo cover, the hook inside the arm and the grip tabs on the right.](renders/section.png)

To remove the robot, set the holder on a table. Pinch each latch and pull it straight out horizontally. Remove both latches before lifting the robot straight up.

## Checks on the 3D model

- The [assembled model](yadocarry.blend) clears the holder over 110 mm of vertical travel with the latches removed and the legs centered. The minimum gap between the servo covers and holder is about 0.78 mm. The feet clear the tabletop by about 3.41 mm.
- Moving the front and rear legs toward each other in 1° increments brought the front legs into contact with the arms at 31° and the rear legs at 21°. The robot cannot detect the holder or stop its legs automatically when mounted.
- With the latches fixed in their nominal positions, lifting the robot level by about 0.55 mm brings the sloped servo covers into contact with the latches. The model also checks 35 mm of outward travel with the grip pressed down by about 3.35 mm. Actual play depends on the clearance in the slots and print tolerances.
- The holder and latches total 18,098 triangles. The STL, 3MF and Blender meshes match. All three parts were sliced together in Bambu Studio.
