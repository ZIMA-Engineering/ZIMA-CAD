# Container orientation button icons

FRONT/BACK and Rotation reuse the existing flip and quarter-turn icons. Azure
arrows identify the action; the plane outline follows the current text palette.
The shared application button-icon installer supplies 18-pixel icons before the
existing labels, including the current angle. No placement calculations,
reference semantics, numeric values or persisted definitions changed.

The user explicitly requested these shared placement button icons and approved
the azure/neutral treatment on 2026-12-03. Actual placement-dialog captures were
visually checked in Light and Dark themes:
`build/verification/placement-orientation-icons/placement-orientation-light.png`
and `placement-orientation-dark.png`. The existing placement Origin preview
GUI check passed in `build/verification/tab-962517e7`.

No UI strings were added or changed. The five-language translation coverage and
catalog validation gate passed with the current source. Linux rendering was not
verified in this Windows session.
