# Shared operation activity

The primary indicator shows elapsed seconds at the center of the visible
model or Drawing View, above an overlapping Properties window. A shared
Properties confirmation also shows a compact animated indicator beside OK.

## Shared progress bubbles

`ui::OperationBubble` owns the rounded background, border, text style and
spacing for the three floating progress displays. The owner chooses the
contents, position, timing and input policy.

- Ordinary document activity shows seconds only. The compact inline
  indicator beside OK retains its spinner.
- A document import shows a bubble near the top of its own view. STEP
  reports a phase, any available phase counts, the file name, elapsed
  time and Cancel. Long names are shortened before the counters. Changing
  tabs hides the panel and keeps the import running in its original tab.
- [Press brake](PRESS_BRAKE.md) shows a bubble immediately on Calculate
  in the playback area. It reports search trials, completed forward
  checks or preparation for playback. Stop, a parameter change or
  completion retires the bubble. No estimated percentage is displayed.

Embedded status bars and numerical progress controls retain their roles.
For a visual check, set `ZIMA_VERIFY_BUBBLE_CAPTURE` to a private output
directory during the activity, direct import and press brake UI tests.
The checks capture the actual Qt panels in that directory. The Windows
check on 2026-12-30 covered STEP and IGES import, tab switching and
completion, the ordinary time indicator and the first Calculate message
in all seven languages. It also checked that Stop removed the message
without changing the Part revision.

## Lifecycle

`ui::OperationActivity` presents explicit work only. It does not calculate,
regenerate or commit documents. Its scoped lifecycle starts on shared Properties
confirmation, explicit regeneration and console commands. Existing file-operation
phases reuse the same controller. Nested phases update the message; completing a
phase restores its parent. Exiting an owning operation retires unfinished child
phases too. Success, rejected validation and exceptions retire scoped activity.

Ordinary activity is delayed by 250 ms so fast actions, including unchanged OK, do not
flash. Resize and workspace changes keep the panel centered on the visible View.
The existing status progress bar retains real measured progress where available.
The central activity panel itself never claims a completion percentage.

## Responsive calculations

The GUI installs a scoped calculation runner while an explicit operation is
active. The shared Workspace calculation entry points can then dispatch Part
candidate calculations and resolved Assembly cuts to a worker and wait while Qt
paints the activity indicator. They still calculate the same candidate, references
and geometry. Their caller commits the result on its original owner thread.
Native and CLI callers use synchronous execution unless they explicitly install
a runner. Worker execution temporarily clears the owner-thread runner, preventing
recursive dispatch even when a supplied runner executes inline.

Calculations read existing source packets and edit their private pending candidate;
they do not move live Workspace commits, Tree updates or viewer publication to the
worker. The shared background-task wait blocks competing mouse, keyboard, shortcut
and close input while it processes paint and timer events. Input blocking belongs
to actual background execution: validation prompts in an OK handler must remain
interactive. Confirmation also disables its buttons and rejects reentrant submit.

This is a reusable lifecycle, not a claim that every expensive application path
has been audited or moved to a worker. A new integration must distinguish private
calculation from live model mutation and GUI work. Synchronous export preparation
or other uncovered work requires its own ownership audit before worker dispatch.
Do not wrap arbitrary GUI command bodies in a worker to obtain animation.

The 2026-10-23 integration covers File Manager archive discovery/hashing, Copy,
Move and recycling. It uses the common wait in `zima/ui/background_task.hpp`,
extracted without changing the existing Workspace wait/input-gate behavior.
Worker inputs contain paths and captured source policies, not widgets or
`QFileSystemModel` objects. Confirmation and errors remain on the owner thread;
the indicator is anchored to the visible utility tab when the model View is hidden.

Inline dimension changes enter the same activity scope after unchanged-value
rejection. Native Part/Assembly candidate calculations use the existing scoped
runner. A Sketch dimension or corner-radius solve owns a private Sketch copy on
the worker; its result is adopted by the existing owner-thread transaction.
Rejected solves leave the live Sketch unchanged. The GUI interaction matrix is a
separate acceptance gate from the shared activity regression.

## Verification status

The focused regression covers delayed appearance, the panel's center and stacking
over Properties, simultaneous OK activity, successive animation frames during a
dispatched calculation job, blocked conflicting input, exception cleanup and nested
phase retirement. It compares worker and synchronous geometry and preserves the
read-only source document. The press brake progress check covers all seven supported languages.

The Windows focused activity, catalog and shared dialog regressions passed.
The animation fixture includes a controlled 700 ms worker delay followed by a
real kernel calculation; it does not claim to sample a particular OCCT subcall.
The layout matrix checks 370 language/dialog/size combinations. Actual FORM Sweep,
placed external-reference reprojection, Boundary/Thicken, Assembly refresh and
new-document GUI checks passed. The combined console GUI check passed on Windows
(168.34 s) after its outdated confirmation, unit and library-Sketch assertions
were updated to the established native Part ownership and editing contracts.
Subsequent feature-authoring changes
require rerunning the affected checks before a release.
Linux execution belongs on the Linux host. No native document format changes or
new user settings are required by this presentation.
