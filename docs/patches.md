# Review and apply patches

Open **Changes** and choose **Review** next to a staged or unstaged file. The panel shows the direction of the pending Git change. Select a hunk header, select individual changed rows, or apply the whole file. For unstaged changes, switch to **Review discard** to preview what will be removed or restored in the working tree. Discard requires applying the reviewed selection. **Undo discard** restores the latest discard for the active tab while the protected state still matches its journal.

Stage and unstage use Git's cached patch application for tracked text. The preview keeps exact line endings, including Git's missing-newline markers. Patch application runs as one atomic Git command without relaxed context matching or reject files. The write queue checks the preview again against the current index and file before writing. A changed preview must be opened again.

The preview is limited to 512 KiB and 6,000 lines. Binary, oversized, and unsupported file types cannot be applied through Review. Existing whole-file Stage and Unstage remain available where Git supports them. Additions, deletions, and mode changes use whole-file review. Rename detection is disabled in this view so the source deletion and destination addition can be reviewed and recovered independently. Directory replacement and symbolic-link discard remain outside the recovery contract.

The Linux, Windows, and macOS core fixtures cover selective stage and unstage, CRLF, missing final newline, stale previews, invalid patches, renamed paths, binary and size limits, and recovery after file, hunk, and line discard. The live Qt Quick fixture exercises review, hunk discard, and undo at the minimum window size.
