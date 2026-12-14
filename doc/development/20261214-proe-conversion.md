# Legacy Pro/E conversion checks

## CADmpeg 0.7.7

On Windows the [official release](https://github.com/cadmpeg/cadmpeg/releases/tag/v0.7.7)
recognized three Wildfire 3.0 PSB inputs as `creo:nd` at L1. The input Part
was 101,312 bytes and had 15 sections, including VisibGeom and NeuPrtSld.
The main Assembly had 11 sections, including NeuAsmSld. A nested Assembly
was also tested. Reproduce in a separate scratch directory with local copies.

```text
cadmpeg inspect 01.prt.1
cadmpeg dump 01.prt.1 -o part.json
cadmpeg convert 01.prt.1 -o part.step
```

All three runs reported `geometry_transferred=false`. The converted STEP files
contained zero ADVANCED_FACE and zero MANIFOLD_SOLID_BREP records despite process
exit status 0. An empty transfer is a failure. Do not feed these outputs to the
CAD import route. No CADmpeg code or binaries are bundled. The tested tool uses
[Apache 2.0](https://www.apache.org/licenses/LICENSE-2.0), which the ASF considers
[compatible with GPLv3](https://www.apache.org/licenses/GPL-compatibility.html)
in this direction. Review redistribution requirements, notices and third-party
dependencies before shipping anything.

## Optional export using the user's own licensed Wildfire installation

The [standalone J-Link example](../../tools/verification/ExportNeutral.java)
runs outside the application. It needs a licensed installation with asynchronous
J-Link, the native libraries for the JVM architecture, and a working PTC startup
profile. It starts its own session, never connects to an interactive session and
does not save the source. It is not a distributable PTC runtime.

Use only trusted model copies. Start with a new directory containing just one
revision per required PRT or ASM, including dependencies. Keep classes, logs
and temporary folders elsewhere. Never use a production working directory.
The application does not run the exporter on double click.

For the tested Windows i486_nt installation, compile the example with the
Eclipse compiler 3.32 using Java 5 source and target compatibility. Set the
boot classpath to `i486_nt/obj/JRE/lib/rt.jar` and the classpath to
`text/java/pfcasync.jar`. Put classes outside the model folder. In a separate
process environment, point PRO_COMM_MSG_EXE to `i486_nt/obj/pro_comm_msg.exe`
and include the i486_nt lib and obj directories and the installation bin
directory in PATH. Run the class from the isolated copies directory with the
bundled Java 5 runtime. The classpath must include the compiled class directory
and pfcasync.jar. Supply two arguments, the full PTC startup command (proe.exe
with its proe1.psf profile and `-g:no_graphics -i:rpc_input`) and the exact
model filename such as `01.prt.1`. The PTC paths tested had no spaces.

For an assembly, use its filename instead and a fresh set of copies. Verify
that the full dependency set was resolved in Pro/E. Keep the emitted NEU
siblings together and import the root file into a new Assembly. The [NEU
subset and checks](20261214-proe-neutral-reader.md) apply. This procedure
converted the test Part and nested Assembly to 46,390.575343 and
139,171.726028 mm³ respectively, matching the independently exported NEU set.
