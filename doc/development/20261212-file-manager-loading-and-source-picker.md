# File Manager loading and component source selection

Home keeps the working folder as the visible tree root. Up stops at that
root. The labeled File Manager action opens the enclosing configured source,
selects the working folder and expands it; the labeled working-directory
action restores the focused view. Explicit address navigation remains available.

Directory scans, metadata reads and overview loading now use the shared azure
operation indicator. Actual QFileSystemModel requests and completion signals
cover asynchronous tree expansion. Scoped loading covers the table and overview,
including exceptions; web loading retires on completion. Short operations retain
the shared display delay. Directory enumeration and closed-document metadata
reads run in owned background tasks. Open documents remain authoritative on the
GUI thread. Painting between rows excludes competing input and is throttled;
there is no fabricated percentage or timer-based completion.

The Assembly **Source file** context action uses the existing Open icon and opens
ComponentFileDialog before Component Properties. Selecting a replacement enters
the existing private Properties draft. Canceling either step leaves the occurrence
unchanged; OK uses the existing replacement and placement transaction. The source
browse control inside Properties uses the same component browser. Missing-file
repair retains its existing document-identity check. No placement solver or native
document format was changed by this UI work.

## Windows verification

- `zima_file_manager_ui_tests --directory-loading`: visible animated shared
  activity in Light/Dark/Light, completion, empty folder, valid metadata-cache
  reuse, exception cleanup and recovery.
- `--folder-navigation`: focused Home, complete source context, root boundary,
  Back/Forward, working-directory selection and actual single/double clicks.
- `--file-controls`: localized controls and protection feedback in all five
  languages, extension filters and real checkbox gestures.
- `--component-picker`: existing Part/Assembly picker behavior.
- `--metadata-protection`: source, own and inherited folder locks, native
  metadata protection, unlock/Cancel and concurrent protection in five languages.
  Its obsolete click on the hidden Home shortcut was replaced with a click on
  the actual working-folder tree row.
- Native application GUI, private Windows desktop: actual component context
  action/icon, picker before Properties, picker Cancel, Properties Cancel/OK,
  Undo and Redo passed. The verified executable SHA-256 was
  `2affe6692b6c5c268eb8f614db9a130ead2734869d04ab5a2d4f2edaf35abd8d`.

Logs are under `build/verification/history-cursor-format-1212` and
`build/verification/source-picker-native-final-1212`. Localization reuses shared
activity and source-selection strings; the new navigation tooltip is translated
in `cs`, `en`, `de`, `fr` and `ru`. No user project was modified. Windows checks do
not establish Linux runtime verification. These checks do not claim a directory
loading speedup or validate the experimental Skeleton evaluator.
