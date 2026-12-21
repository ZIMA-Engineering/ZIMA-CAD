# Mechanism load transfer, rotor statics and Storage preview

## Load ownership

The player edits a prescribed scalar history in memory. Copy to FEM takes an immutable snapshot of the input knots, axis, quantity, repeat mode and current coordinate. A main window owns at most one snapshot. Changing the graph or closing the player leaves that copy intact. Another copy replaces it for subsequently opened dialogs. A new process starts with no copy. The Wankel example always supplies its pressure difference, including when displaying a derived result.

A matching Part or Assembly condition offers the snapshot. Its slider spans the first and last knots. The numeric field also permits signed unwrapped angles or times outside the interval under the existing repeat and hold rules. Moving the slider or entering a coordinate only previews a value. Use value fills the ordinary field at its six-decimal precision. The existing field range applies. The picker disables transfers outside the representable range and for nonzero values smaller than half a display unit. Negative pressure selects the reversed normal with a positive magnitude. Force and heat retain their signs. Current has no corresponding condition.

The existing condition confirmation, Cancel and document persistence paths still apply. The model stores a static scalar. There is no live cross-document link, transient integration or new file format.

## Rotor model

The optional Gmsh build offers an explicit solve for the compatible example drive described in [Prescribed loads](20261221-prescribed-loads.md). The coupling identifies the moving Part by occurrence. The player reads the same authoritative source snapshots as the motion controller. It resolves the first material boundary of the single Body, completing a deferred boundary in a private copy if necessary. Later features, including the toothed ring, are outside this model.

The calculation uses the native cylindrical references for the 32 mm bore radius and the selected chamber flank, both spanning 80 mm. It requires unique matching references. The bore is fixed in all translations. One flank receives uniform inward pressure. Material values are assumed for this example, with E = 210 GPa and Poisson ratio 0.30. The mesh uses first-order tetrahedra and an 8 mm maximum size. There is no contact, inertia, combustion model, thermal strain or deformation feedback into the motion. Peak stresses near a fixed edge are mesh sensitive. This demonstration has no mesh convergence or strength qualification.

The linear static solution at 1 MPa supplies a signed reaction component along the outward flank bisector and unsigned displacement and von Mises peaks. The solver sums the bore reaction and checks the vector against projected area times pressure within a relative tolerance of 1e-5. The imposed load scales the reaction linearly and scales the peaks by its absolute value. The plot inserts zero crossings for the unsigned curves. A new source or motion preparation discards the solution.

The section colours exterior elements on the front plane. The legend spans zero to the 3D maximum at the largest absolute input knot. This keeps the same stress scale for a complete history. The indexed image is only a display cache. The graph uses the original numerical peaks over the entire volume. Video export still records the rigid View.

## Windows development verification

Both published rotors passed the native pressure test. Separately solved +0.10 MPa and −0.35 MPa loads on each mesh agreed with the scaled response to within 0.01 N for the reaction and 1e-6 in MPa and µm for the peaks. The checks include zero input, missing geometry rejection and unchanged Part revision. The geared example produced 14,398 tetrahedra and 758 front triangles on this machine. At 0.1 MPa it gave approximately 1,454.92 N, 0.25389 MPa and 0.06123 µm.

The geared player check used an isolated assembly copy. It exercised the actual solve button and pressure history, force and heat transfers, reversed pressure, Cancel, scalar confirmation, cycle edits, zero crossings, a fixed-scale colour change at the same pose and return to the original motion plot. One private material calculation occurred during explicit solve. Subsequent scrubbing and edits preserved the camera, mesh uploads, native serialization and revision. The Czech run measured 495 ms from solve click through painting. These observations apply to the test machine.

## Web browser

A user-initiated same-origin Storage preview targeting a new window uses a dedicated page on the browser profile. A temporary directory holds the PDF until its native tab closes. The handler checks the response URL, media type and PDF header. Closing the preview returns to its source tab if still open. The ordinary download action and ordinary web popups use their original destinations.

The local HTTP test sent an HttpOnly, SameSite=Strict cookie and exercised a real click on a new-window link with an encoded path, mixed-case extension and suppressed referrer. It verified a one-page native preview, original page, unchanged download directory, removal after close and invalid content rejection. A URL handler intercepted the external browser action in the test. Local guides cannot use that action to send a local file.

The Qt 6.11 Windows WebEngine build reported no H.264 or AAC support in the HTML media and Media Source probes. VP9 with Opus in WebM reported probable support and a positive Media Source result. The toolbar can explicitly send a web page URL to the default browser. It does not copy the WebEngine profile or bundle any additional codecs. See [Qt WebEngine audio and video codecs](https://doc.qt.io/qt-6/qtwebengine-features.html#audio-and-video-codecs).

Live authenticated Storage and Facebook playback were outside this test. Linux and macOS execution remain unverified.
