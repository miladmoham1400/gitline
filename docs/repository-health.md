# Repository Health

Open **Repository tools → Health → Scan**. Results are snapshots for the active repository tab. Run a fresh scan after making changes.

- **Large files** flags regular files of at least 10 MiB. Findings show the path, size, and source. Working copies of LFS files can be larger than their committed pointers.
- **Possible secrets** uses provider-token patterns, private-key markers, and Shannon entropy for values assigned to credential-like names. Results show the source, path, line, and rule. Inspect the original file locally to confirm a finding.
- **Stale branches** lists local branches with tip commits older than 90 days. Branches checked out in any worktree are excluded. Age alone provides no evidence that a branch can be deleted.
- **Maintenance** inventories loose objects and pack files in the local object store. Review repacking at 1,000 loose objects or 20 packs. A prune plan needs verified backups, retention requirements, reflogs, and all linked worktrees. GL-036 defines the separate execution gate.

The worker scans regular files in HEAD, distinct staged blobs, and tracked working copies that differ from the index. Historical commits, untracked or ignored files outside the index, symlinks, submodules, binaries, and invalid UTF-8 are outside the secret scan. Limits include 256 KiB per text version, 32 MiB of text input, 50,000 entries per traversal, and 200 displayed results per category. A limited or partial scan can miss findings.

The scan runs locally. The app keeps only result metadata in memory and neither persists nor transmits matches. It does not create reports on disk, delete files or refs, or invoke Git maintenance.

Run the core health fixture and the Qt Quick suite to verify large and normal files, positive and negative credential examples, old and recent branches, and redacted output.

    build/bin/gitlane-core-test inspectsRepositoryHealthWithoutPersistingSecrets
