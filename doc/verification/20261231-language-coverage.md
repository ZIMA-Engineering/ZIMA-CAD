# Interface and guide coverage for 2026123101

The nine new languages are Spanish, Brazilian Portuguese, Simplified Chinese,
Japanese, Arabic, Persian, Hebrew, Turkish and Hindi. Their initial catalogs
and guides use local machine translation with selected CAD terminology edits.
Native-speaking technical review is pending. Arabic, Persian and Hebrew use
right-to-left widget layout. Drawing templates fall back to English when the
requested language has no factory template.

The Windows runs covered all 16 language catalogs and the bending tools.
The Part dialog test covered 2,304 dialog, language and viewport combinations.
The web check validated 3,650 HTML pages and 154,439 local references. The
capture manifest records 4,099 localized images. The new languages have
native command and dialog images and 14 illustrated overview guides each.
Some supplementary illustrations for FEM, PDM, frame copies and PS2PDF are
still missing. The associated text remains available. Review annotation
positions and terminology with native users, especially in mirrored layouts.

The frame editor initially left the current row unset when opening a joint
in Arabic. It now selects the logical member position cell directly.
The Windows frame layout and frame copy tests open the joint, suppress and
restore a member, click each position in turn and check the selected member
and height handle in all 16 languages. Both tests passed, including
switching back from right-to-left layouts.

The portable updater accepts at most 50,000 files. To keep this contract,
Git archives omit generated guide HTML and the website copies of native guide
images. The authoring text, image originals and website generator stay in
the source tree. Packaging reads the HTML from the same commit, checks the
website manifest and includes the rendered guides and images in the offline
runtime. A package test changes a working copy after committing its page
and checks both the exact committed output and rejection of a stale digest.

This verification covers Windows. Linux packaging uses the shared website
copy function and still needs a native build and runtime check.
