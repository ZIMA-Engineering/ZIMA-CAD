# File Manager

Right-click a `.prtz` Part in the file list and choose **Open**. Double-clicking its name does the same. If the Part is already open, its tab becomes active and retains unsaved edits.

## Working directory

The house returns you home. The folder with an arrow sets the displayed directory as your working directory.

## Select a folder

Click P-102 to see its contents. The last header icon restores the full source and selects the working directory.

## Catalogues

Click the heading to collapse or expand the list below the tree.

## Manufacturer libraries

Use **Add from catalogue…** to install the full ITEM or HIWIN folder tree with models, previews and links. **Update this folder…** replaces revised catalogue parts without backing up your edits to those originals. Save variants under a different name. Files you add stay local.

## Rename linked files together

Check at least two files (.prtz, .asmz, .drwz or .toolz) in the same folder. Choose **Batch rename…** on the bottom toolbar or in the context menu of a checked row. Select a parent folder containing the related Assemblies and Drawings. The scan skips closed documents outside this folder.

In `ZE0026-0100-0001`, select `01` at positions 8 and 9 and replace it with `02`. The `0001` and `0002` suffixes stay intact. For a sequence, enter the first number and step. Review the preview including matching Drawings, keep the backup enabled, click **Check links** and confirm with **OK**.

## Restore a folder backup

Right-click the folder and choose **Version history…**. Select a backup date, then a file, a subfolder or the entire folder. Review the destination and the list of changes. **OK** creates missing items and overwrites the listed files. It leaves other files in place. Close affected documents first. To keep the current state, use **Back up folder…** before restoring.

## Back up personal sources over SFTP

In global settings, open **Backups**, choose **SFTP · File copy**, enter a destination folder and select sources with different folder names. Verify the host in SSH known_hosts first. Start the backup to use a key file or SSH agent. If authentication fails, enter the server password for this run only. Each source gets its own readable folder. The copy compares size and modification time, skips symbolic links and keeps files removed locally. Replacements have no version history.

## Convert drawings to PDF

Choose **PS2PDF** from the folder menu. ZIMA-CAD lists PS, EPS and PLT files containing PostScript. You need Ghostscript. Choose the output folder and select the source files.

An existing PDF disables its row. Select **Overwrite existing PDFs for selected files**, review the warning icons and click **OK**. Select just one source per PDF. Changing the output folder clears overwrite permission. A failed conversion keeps the original PDF.

![Convert drawings to PDF](images/en/ps2pdf.png)

## Try the PDM preview

Use only sample data in the **PDM** tab. The preview runs locally. Anyone at this computer can switch between the four simulated identities.

As Eva, assign work to Jan and choose a folder and number range. Switch to Jan and reply on the work card. After submission, attach feedback to the specific version. Filter the work list by assignee and status.

![Try the PDM preview](images/en/pdm.png)
