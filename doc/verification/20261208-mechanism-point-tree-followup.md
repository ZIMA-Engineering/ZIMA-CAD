# Mechanism Point Tree follow-up

Status: implementation prepared; native/GUI verification pending.

The Manipulation Point command creates one ordinary native Assembly Point.
Previously it appeared under Assembly until motion preparation added a second
Tree alias under the mechanism. A fresh opening never displayed that alias.

The Tree now groups a Point beneath each spatial mechanism whose moving member
owns all its attachment references. Motion and Tree grouping share the same
occurrence lookup. Root attachments, mixed-member references, grounded members,
and Points outside a mechanism remain ordinary Assembly rows. Broken or
suppressed attached Points stay discoverable for repair, but cannot drive motion.
Evaluation can discover more members and relocate existing Point rows without
rebuilding the model scene. Shared members can expose one Point in multiple
mechanisms; its native definition and identity remain unique.

Rows keep the ordinary construction role for selection, reference entry,
double-click inspection, history operations and deletion. The existing Point
Properties and mechanism context Delete action are reused. No native format,
placement solver, geometry calculation or user-visible translation changes are
introduced. Localization review: all affected labels/actions reuse existing
five-language keys.

GUI assertions cover grouping immediately after actual Point creation, before
motion preparation on an opened robot, after evaluation, and after context-menu
Delete/Undo. The existing six-axis test also covers position and XYZ orientation
gestures, exact Escape restoration, Redo and native save/reopen.

The user's GP10 saved at 22:39 retains all seven members and six joints, including
the two wrist joints. Its mechanism definitions match the verified six-axis
fixture; it currently contains no authored Points. Missing wrist angle limits do
not remove those joints. The previously reported end-handle behavior therefore
still requires the exact interactive case; no solver defect is inferred from
missing bounds alone. User originals are read-only during this investigation.

Additional performance work separates Tree expansion capture from retirement in
the existing command profiler. No further speedup is claimed before measuring
complete operations with equivalent output.

Windows follow-up on commit `ea1aea6ce` passes the complete GP10 GUI contract
in 51.712 seconds, including the new native Point Tree assertions and both
wrist joints. Across the six orientation gestures, joint 5 moved by up to
0.285379 radians and joint 6 by 0.408615 radians. Endpoint error remained below
1.9e-12 model units in these gestures. Material calculation and base geometry
upload counts stayed zero. This confirms the known six-axis fixture, not the
user's unrecorded transient handle state. Results are in
`build/verification/robot-native-point-followup-1208/`.
