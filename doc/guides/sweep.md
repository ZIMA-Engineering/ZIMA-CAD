# Sweep

## Before you start

Activate an editable Part Body. Choose **2D sweep**, **3D sweep** or
**Helix Sweep** according to the path you need; they are separate tools.

## Steps: 2D Sweep

1. Place the container and select its **XY / XZ / YZ** path plane.
2. Open **Path sketch…**. Draw one connected open path or a supported closed chain. An open path can start away from the Origin; its authored direction determines the first station. Finish the Sketch.
3. Open the first station's **Sketch** and define a nonempty profile. Its plane
   is perpendicular to the path tangent.
4. Add later profiles where needed. An empty later station inherits the preceding profile; the closing station of a closed path uses the first profile. A different supplied profile creates a transition.
5. Select **Body**, **Thin feature** or **Face**, review the material operation and
   confirm **OK**. **Cancel** discards pending edits.

## What to check

A thin-wall result needs a thickness and side; a surface result is uncapped and additive only. In 3D sweep,
use **Point order** to match profile boundaries. Helix Sweep requires its base
circle/start point, radial guide, pitch and cross-section.

**Custom precision** changes body approximation tolerance in millimetres, not
just display quality. Preserve the accuracy required by your model.

See [2D Sweep](../SWEEP_2D.md), [3D Sweep](../3D_CURVE_AND_SWEEP.md) and
[Helical Sweep](../HELICAL_SWEEP.md).

## Hose or cable

In **Flexibility properties**, select **Hose or cable**. Pick a face or the Tree item of an open 2D or 3D solid sweep. Use a separate Body for this sweep. Set the minimum bend radius, or enter 0 to disable the check. A bias of 0.5 distributes the bow symmetrically.

Choose **Try** and drag the purple control. The last end moves along its chord. Each interval keeps its length. Intermediate grips stay put and allow rotation unless a 3D tangent fixes the direction. For linear travel, you can link the input to a sliding joint. A taut hose limits travel. An impossible bend retains the last valid pose.

![Hose or cable](images/en/hose.png)

In **Mechanism properties**, choose **Add flexible input**. Select **Moving fittings** for the hose and choose a mechanism member for each end. Select the hose itself to keep an end fixed relative to its Body. The initial pose sets the mounting offset and orientation. Place the ends on the fittings and leave slack for bending before starting. After preparing motion, drag a moving fitting or turn its rings within the available joint freedoms. X follows the tangent.

![Moving fittings](images/en/hose-ends.png)
