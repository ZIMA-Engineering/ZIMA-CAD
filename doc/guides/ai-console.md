# AI console

Click **AI** on the main toolbar or type `ai` in the console (Ctrl+Shift+C). Enter sends, Shift+Enter starts a new line. Check the draft and references first. The provider receives text and selection data. Audio stays local. Writes are limited to the working directory and its subdirectories. Catalogues remain protected.

## Connection and permissions

Select Codex and a permission mode in AI settings. Connect and check the provider. By default you confirm each change.

## Dictation

Configure local whisper-cli and a model, then start and stop dictation. Edit the transcript before sending. Recording stops after 90 seconds.

## Geometry references

In a Part or Assembly, choose **Point in 3D**. Right-click to cycle candidates and left-click to pick one. Repeat for up to 16 references.

## External MCP client

Configure your external assistant to launch the local `zima-cad-cli` program with `--mcp`. It runs in a separate workspace. To inspect a Part, add `--mcp-document` followed by its path. Enable writes only for a trusted project with `--mcp-write` and `--working-directory` followed by the project path. Changes then run without individual prompts. Catalogues remain protected.
