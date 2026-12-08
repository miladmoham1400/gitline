# Repository Health

Open **Repository tools → Health → Scan**. Results are snapshots for the active repository tab. Run a fresh scan after making changes.

- **Large files** flags regular files of at least 10 MiB. Findings show the path, size, and source. Working copies of LFS files can be larger than their committed pointers.
- **Possible secrets** uses provider-token patterns, private-key markers, and Shannon entropy for values assigned to credential-like names. Results show the source, path, line, and rule. Inspect the original file locally to confirm a finding.
- **Stale branches** lists local branches with tip commits older than 90 days. Branches checked out in any worktree are excluded. Age alone provides no evidence that a branch can be deleted.
- **Maintenance** inventories loose objects and pack files in the local object store. Review repacking at 1,000 loose objects or 20 packs. Select a maintenance operation to review and confirm it separately.

The worker scans regular files in HEAD, distinct staged blobs, and tracked working copies that differ from the index. Historical commits, untracked or ignored files outside the index, symlinks, submodules, binaries, and invalid UTF-8 are outside the secret scan. Limits include 256 KiB per text version, 32 MiB of text input, 50,000 entries per traversal, and 200 displayed results per category. A limited or partial scan can miss findings.

The scan runs locally. The app keeps only result metadata in memory and neither persists nor transmits matches. It does not create reports on disk, delete files or refs, or invoke Git maintenance.

Run the core health fixture and the Qt Quick suite to verify large and normal files, positive and negative credential examples, old and recent branches, and redacted output.

    build/bin/gitlane-core-test inspectsRepositoryHealthWithoutPersistingSecrets


## Reviewed maintenance

Open **Repository tools → Health → Scan → Maintenance**. Close other Git clients and stop Git background jobs for the repository before confirming. Repositories borrowing objects from this object store are outside the supported destructive workflow. Git does not provide an exclusive lock honored by all external commands.

- **Repack** packs reachable loose objects and removes redundant copies through Git.
- **Garbage collection** consolidates packs while keeping unreachable objects and rebuilds the commit graph. Reflogs are retained indefinitely by these operations, even when repository configuration specifies a shorter expiry.
- **Prune** previews the exact object IDs of unreachable loose objects older than 30 days. Git's dry run determines eligibility with refs, reflogs, and the index in scope. Packed unreachable objects are retained. The app declines an ambiguous inventory or more than 2,000 reviewed objects. Run another review for a changed inventory.

The common-directory write queue serializes maintenance with application writes. Maintenance also takes the recovery writer lock, checks for linked worktrees, Git locks, and interrupted operations, and declines shallow, alternate, and promisor stores or an external recent-object hook. A queued job can be cancelled. A running Git command or a backup/removal transaction finishes its current step before cancellation takes effect.

Before removing objects, Prune verifies Git integrity, writes a byte-for-byte backup and SHA-256 manifest under the common Git directory at `localgit-maintenance/prune-*/`, and compares the candidate set again. It checks Git integrity after removal and attempts to restore removed files if a check fails. Backups are retained after successful removal and following a partial failure.

To recover an interrupted prune, stop writers first and locate the backup reported by the maintenance panel or under the path above. From that backup directory, run `sha256sum --check SHA256SUMS`. Restore each missing listed object under the selected repository's Git object directory using its existing two-character directory and filename, preserving the backup file timestamp. Preserve any destination file that already exists. Run `git fsck --full --no-dangling` in the repository after restoring the objects. Keep the backup if a checksum or integrity check fails.

Run `build/bin/gitlane-core-test protectsReviewedRepositoryMaintenance` and the Qt Quick suite to verify the workflow on isolated repositories.
