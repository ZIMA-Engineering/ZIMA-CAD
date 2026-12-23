# AI in the CAD console

For a separate headless workspace, see [MCP for external clients](MCP.md).
The controls below apply to the desktop console. The optional
[live MCP bridge](MCP.md#connecting-to-a-live-desktop) shares this console's
active document with one local client. Enabling the console alone does not
open a listener. Live writes require working-directory access in the desktop
preferences and a matching writable client. Review mode permits reads only
through the bridge.

The desktop console can use Codex as an engineering collaborator through the
official [Codex App Server](https://learn.chatgpt.com/docs/app-server).
The native provider follows ZIMA-CAD-Parts' account and process integration;
CAD work uses ZIMA-CAD's existing shared GUI/CLI command host.

## Choose a provider

Open **Settings > AI** and choose a provider. The console displays the active
provider and model. The same CAD command host and permission checks apply to
every provider. Sent messages include CAD context, indicated objects and tool
results. Choose a server you trust with this information.

- **Codex** uses the account flow described below.
- **Ollama** connects to the local [OpenAI-compatible API](https://docs.ollama.com/api/openai-compatibility)
  at `127.0.0.1:11434`. Enter the exact name of an installed model with tool support.
- **OpenAI-compatible server** takes an API base URL such as
  `https://api.openai.com/v1`. The client appends `/chat/completions`.
  Use HTTPS except for a loopback server. Do not put credentials in the URL.
  The API key is optional for servers that allow anonymous requests.
- **Claude** uses the [Messages API](https://platform.claude.com/docs/en/api/messages/create).
  **Gemini** uses the [OpenAI compatibility endpoint](https://ai.google.dev/gemini-api/docs/openai).
  Both require an API key and a model name from the selected provider.

For HTTP providers click **OK** to activate the selection. Only the server
address, provider ID and model are saved as connection settings. API keys stay
in memory for the session. Use **Forget API key** to clear the active key.
Switching to a different provider or endpoint clears it too. An API account
may incur charges. The console handles one tool request at a time and rejects
redirects and malformed tool calls. Use `/new` to discard the current conversation.

## Start Codex

1. Open **Settings > AI**. The panel uses the existing internal Settings window.
2. Select a native Codex executable. Windows also discovers the executable
   installed with the Codex desktop application. The installation help button
   opens the official CLI instructions. Shell wrappers such as `.cmd` and `.bat`
   are not accepted.
   When a Windows desktop update removes the previously selected version's
   `codex.exe`, Settings and Connect rediscover the installed native executable.
   An existing selected executable is retained; a missing custom path outside
   the managed desktop installation still requires correction. Opening Settings
   does not connect or save the recovered preference; OK saves it normally.
3. Click **Connect**, then **Sign in with ChatGPT** if requested. Complete sign-in
   in the browser. Each user uses their own account and its usage limits.
4. Select an available model, or keep **Codex default**. Click **OK** to save the
   executable and model preferences.
5. Click **AI** on the main toolbar or choose **Tools > AI assistant**.
   In the ordinary CAD console (**Ctrl+Shift+C**), enter `ai`. The previous
   `codex` command remains an alias. The title and status show the provider.
   Use **Connect** in the console to reconnect with the saved settings.
   The toolbar preserves an unfinished CAD command until you return with
   `/exit`. Each mode has its own input history.

For example: "Inspect this part and tell me its dimensions" or "Create a box
30 by 20 by 10 mm in this part." By default, the console asks for confirmation
before each change. It reports rejected and failed commands.

`/new` starts a new conversation. `/exit` returns to ordinary CAD commands.
**Stop** cancels the request and discards pending approval; reconnect to continue.
Completed CAD operations remain in their normal history and may be undone where
the underlying CAD command supports Undo. Stop does not undo completed work.
While a request is running, the input remains editable. Its draft is never
submitted automatically after completion.

## AI permissions

Choose **Settings > AI > AI permissions**, then click **OK**. The console
shows the current mode and, when changes are enabled, the working directory.

| Mode | What happens when the assistant requests a command |
| --- | --- |
| Confirm each change (default) | Queries run immediately. Review each permitted change before it runs, including opening or switching documents, regeneration and saving. |
| Read only | Only queries about the current CAD session run. Open files yourself to bring them into the session. |
| Write without confirmation | Supported commands run immediately and the console records their results. Saving can include edits you made before the request. |

Both write modes use the same boundary. Only CAD files in the working directory
and its subdirectories can be modified. Confirmation cannot extend that boundary.
Factory catalogues, application configuration, configured resource directories
and File Manager sources marked read-only stay protected even inside the working
directory. To customize a catalogue component, save a copy into an unprotected
project folder, open the copy and edit it. An external document may be opened
and inspected. A copy leaves the original open and retains the working directory.

The host checks the active document, explicit destinations and the entire native
save plan, including dirty linked documents, before writing. It rejects unsafe
paths, links below the working directory and hard-linked targets. Choose a
project folder rather than a drive root. AI cannot change the working directory,
delete or rename files, discard unsaved changes, modify the browser or perform
cross-document appearance and title write-back. The ordinary CAD interface and
manually entered CAD commands keep their existing permissions. These controls
apply to the assistant's CAD tools. They do not change operating-system access
rights or prevent other processes from changing files.

## Dictation and pointing

Choose **Dictate** to open the selected microphone. **Stop recording** ends the
recording, with an automatic stop after 90 seconds. **Cancel dictation**,
closing the console, `/new` and `/exit` discard pending audio and stop a running
transcription. The local decoder appends text to the draft in the interface
language. The assistant expands the dock and gives the draft three visible
lines with wrapping and scrolling. Shift+Enter inserts a line break. Use
**Send** or Enter to send. Returning to CAD restores the previous dock
height and single-line editor. A recording never submits a
message or executes a CAD command on its own.

**Point in 3D** arms one left click on an object in a Part or Assembly. Use the
ordinary right-click candidate cycle to choose a detail before clicking. Esc
disarms pointing. The console lists the picks in order and briefly shows a
numbered marker in the view. Repeat for up to 16 references per request, also
during dictation. **Clear picks** removes all attached references. Pointing
leaves ordinary selection and model history intact.

The request includes `pointedReferences` with the owner, semantic key,
candidate type, geometry source and occurrence path, plus the pick order and
elapsed recording time when applicable. The marker is visual only. A change
of document, occurrence, working directory or revisions invalidates pending
picks. Sending then stops and keeps the text for review. No screen image or
audio is attached. Hiding the console clears the pending references.

### Optional offline speech setup

Use Python 3, Git, CMake, Ninja and a C++ compiler. On Windows run the following
from an x64 Visual Studio developer shell. Use a terminal on Linux.

```sh
python tools/install-local-dictation.py
```

The installer builds [whisper.cpp](https://github.com/ggml-org/whisper.cpp/tree/v1.9.6)
at a pinned commit, downloads the multilingual
[Whisper large-v3-turbo Q5_0 model](https://huggingface.co/ggerganov/whisper.cpp),
verifies SHA-256, preserves license notices and tests an upstream WAV sample.
The [decoder](https://github.com/ggml-org/whisper.cpp/blob/v1.9.6/LICENSE)
and [Whisper model weights](https://github.com/openai/whisper#license)
use the MIT license. The program and weights are installed separately from CAD.

The default location is `ai/speech` under the Qt application-local data
directory, normally `%LOCALAPPDATA%/ZIMA-CAD` or `~/.local/share/ZIMA-CAD`.
For upgrades use `--destination <new-directory>` and select the new program
and model under **Settings > AI**. The installer preserves existing directories.
To change versions, update the source revision, model pin and checksums together
with the CLI compatibility test. Check license terms before redistribution.

The microphone defaults to the system input. A missing explicitly chosen device
requires reselection. Choose only a trusted native decoder. It receives mono
PCM16 WAV through stdin and writes UTF-8 text to stdout. The supplied decoder
processes the recording locally. CAD keeps the recording in memory and never
writes an audio file. Voice and pointing preferences take effect on Settings OK.
Typed conversation and 3D pointing work without installing speech recognition.

## Active document and review

Each request captures the active **Part**, **Assembly** or **Drawing** tab, the
displayed document, active occurrence, confirmed selection, working directory and
document revisions. In an Assembly, an activated component remains the editing
document while the top-level Assembly remains the displayed context.

The initial prompt contains document metadata and confirmed selection. The AI
can inspect further persisted model data through the command catalog. It cannot
invent references or recalculate bodies during ordinary inspection. Engineering
reasoning follows the bundled [ZIMA Engineering Reasoning](AI/ZIMA_ENGINEERING_REASONING.md).

The adapter exposes three CAD tools.

| Tool | Behavior |
| --- | --- |
| `cad_help` | Searches the current shared command catalog in pages of 12. |
| `cad_context` | Reads the captured context and open-document revisions. |
| `cad_command` | Requests one command under the current permissions. |

In review mode, permitted commands marked `changes_state` require **Allow command**
or **Deny** directly in the console. The review includes the target document, reason, command and exact
arguments. Approval consumes that retained request once. Normal host validation,
ownership checks, explicit calculation, transactions and save behavior apply.
Saving is a separate command; an in-memory edit does not imply a saved file.

If the active or displayed document, occurrence, selection, working directory,
permissions, catalogue roots or revisions change before execution, the pending command fails with
`context_changed`. A new user request captures the new context. Moving the mouse,
hovering or navigating the camera does not invalidate review. State produced by an
executed command becomes the baseline for subsequent commands in the same request.
Switching tabs or active occurrences starts a fresh provider conversation on the
next request, even when the documents share a directory.

## Background modelling

**Show AI modelling steps in the active document** is on by default. Turn it
off to run a write-enabled request in a separate native CLI process while
you work in the desktop. The worker starts from a native copy of the active
Part, Assembly or Drawing, including unsaved changes in that document.
The copy has a new identity and lives in `AI-<uuid>` under the working
directory as `Result.prtz`, `Result.asmz` or `Result.drwz`. A linked Drawing
copy includes its primary model. Assembly copies retain component links.
Save component changes before relying on them in a separate process.

Starting without a document gives the worker an empty workspace. A protected
Part must first be copied to an editable location using Files. If the worker
fails, the request stops. Read-only requests still inspect the desktop.

Ask the assistant to **save** before finishing. Use **Open saved result**
to inspect the separate document. Changes are never merged into the original.
Stop terminates the job and discards unsaved work. The snapshot and previously
saved files may remain on disk. A request using Review asks for approval
for each background CAD command. Use `cad_context` to verify its target.

## Account, settings and data

Opening CAD or Settings does not start Codex or sign in. Connect, sign-in and
sign-out are explicit immediate actions. OK saves preferences; Cancel discards
pending preference edits without reverting an already completed account action.

Requests, supplied context and requested command results are sent to OpenAI.
Model metadata and query results can contain project names, paths and geometry.
The provider uses a dedicated `ai/codex` profile below Qt's application-local data
directory. It does not copy credentials from Parts or the Codex desktop profile.
Authentication uses Codex's OS keyring storage. No API key or access token belongs
in CAD configuration or release archives. See [Codex authentication](https://learn.chatgpt.com/docs/auth).

The shared installation `config/config.ini` holds `AI/Access` (`review`,
`read-only` or `working-directory`), `AI/Model` and the platform
specific `AI/CodexExecutableWindows` or `AI/CodexExecutableLinux`. Voice preferences
use `AI/Windows` or `AI/Linux` keys for `Microphone`, `SpeechExecutable` and
`SpeechModel`. The marker uses `AI/ShowPointer`. Project configuration cannot
choose an executable. Runtime version
switches preserve this shared configuration. Codex is optional and installed
separately; it is not bundled into the CAD portable archive.

The App Server runs with a dedicated profile, a read-only sandbox, native tools
disabled and only the supplied dynamic CAD tools. Unsupported native-tool or
approval requests close the provider. Stderr is drained without displaying
possible credentials. Protocol responses, prompts, tool output and tool counts
are bounded. The adapter does not execute shell commands from AI output.

## Verification

`zima_ai_contract` uses a local stdio provider fixture and the real CAD command
host. It covers protocol initialization, dynamic tools, conversation separation,
sign-in notifications, malformed responses, unsupported native tools, Stop,
catalog discovery, retained approval, denial, single execution, Undo, revision and
selection changes, Part/Assembly/Drawing switching, editable drafts and settings.
Temporary documents exercise the three permission modes, local creation,
regeneration, export, copying catalogue entries, protected destinations,
approval invalidation and refusal of linked saves. On Windows, set
`ZIMA_AI_TEST_JUNCTION` to a test directory with an `alias` junction pointing
outside it for an additional read-only path check.
The same fixture checks the local transcription pipe, editable drafts, cancellation,
point order, stale targets and preferences. Set `ZIMA_AI_TEST_JFK` to an absolute
path to whisper.cpp's `samples/jfk.wav` for an additional real decoder test with
the default installation. No account or paid inference is needed for these tests.

`zima_cpp_assistant_ui_contract` opens the main toolbar action and points at a
real model. It checks the provider name, unchanged selection and revisions,
and restoration of the CAD command. The Settings check exercises the speech and
pointing controls in all five supported languages.

The existing Updates GUI contract also checks the real internal AI Settings tab,
no automatic connection, Cancel and OK persistence. Native Codex
`0.154.0-alpha.6.2` accepted initialization, a signed-out account query and the exact
experimental `thread/start` payload in an isolated profile. This verifies the
installed protocol, not a live authenticated model response. The later live
verification below extends that initial acceptance.

Acceptance logs: `build/ai-contract.log`, `build/ai-final-contracts.log`,
`build/ai-windows-ui.log` and `build/ai-regression.log`. The Windows console review,
real AI Settings and document-switch hover/pressed captures were visually checked.
The related UI contract also verifies both wheel directions in every combination
of orthographic/perspective projection and ordinary/fly navigation.
The final console state/target-label follow-up passed `zima_ai_contract` again
(`build/ai-console-final.log`). Those initial GUI, CLI and updater checks used
build `2026091505`.

### Executable recovery and live verification — 2026-10-10

The user's saved Windows executable pointed into a retired Codex desktop version
directory and no longer existed. The installed runtime was Codex
`0.162.0-alpha.2`. The provider had rejected the saved path before initializing
the server. Configuration recovery is now limited to a missing native
`codex.exe` directly below a version directory in `%LOCALAPPDATA%/OpenAI/Codex/bin`.
The existing discovery path is reused; valid custom executables and missing
unmanaged custom paths retain their established behavior.

The current native provider connects successfully using the CAD's existing
dedicated ChatGPT profile. A live read-only request over a temporary Part named
`AI-Integration-Diagnostic` calls `cad_context` and `cad_help`, then completes
with a Czech model response naming that Part and confirming catalog access.
Both the explicit current executable and the formerly broken saved path pass
the live roundtrip. Each run records one successful context call, one successful
catalog call, zero proposed mutations, an unchanged complete Part serialization,
and no provider failure or timeout. Credentials are not copied from the desktop
profile, and the diagnostic does not sign in, sign out or edit user documents.

`zima_ai_contract` passes after extending its coverage with desktop discovery
without PATH, retired-version recovery, existing/custom-path preservation,
unmanaged path rejection, preserved model selection, no automatic connection,
Connect's actual selected path and no preference write on Settings close.
The original protocol, review, denial, single execution, Undo and context-binding
checks also pass. The actual internal Settings GUI contract passes Cancel/OK
and silent opening; source localization coverage, placeholder/catalog validation
and all five language checks pass. No product-visible strings were changed.

Developer diagnostics can use `zima_ai_contract_tests --probe-codex <executable>`
to report connection/account state without inference. Adding `--live` performs
the temporary read-only CAD roundtrip; it requires an already signed-in CAD
profile and uses that account's inference allowance. An optional profile path
may follow the executable. The live diagnostic is opt-in, not part of CTest;
ordinary regression tests still require no account or network.

Evidence: `build/ai-investigation-contract.log`, `build/ai-investigation-account.log`,
`build/ai-investigation-live.log`, `build/ai-recovery-contract.log`,
`build/ai-recovery-live.log`, `build/ai-recovery-ui.log` and
`build/ai-recovery-locales.log`. The local native application is rebuilt.
Live model mutation/review and Linux execution remain unverified by this
investigation; mutation/review behavior is covered by the local protocol fixture
and real CAD command host. The fix is included in the new Windows build
`2026101002`; previously released archives remain immutable.
