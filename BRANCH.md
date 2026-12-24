# Branch `upstream-fixes`

This branch is permanent. It contains libbacktrace as found in the original repository **plus** reviewed bug fixes that
have not been merged there yet.

| | |
|---|---|
| Original repository | <https://github.com/ianlancetaylor/libbacktrace> |
| Starting point | `0b9b49cf4a2c9229fc052d6716e1528b2f23e91a` (2026-09-03) |
| Created | 2026-12-24 |

## Why a separate branch

Upstream is slow to accept changes; some pull requests have been open for years. This branch makes the fixes available
earlier. `master` remains an unmodified mirror of the original repository, so it is always clear how this fork differs:

```sh
git log --no-merges master..upstream-fixes
git diff master...upstream-fixes
```

## What belongs here

- Open upstream PRs that have been reviewed and found to be good
- Our own fixes for open upstream issues
- Tests and documentation for these fixes

New features unrelated to an upstream PR or issue, pure reformatting and unreviewed changes do **not** belong here. The
smaller the difference, the easier it is to stay in sync with upstream.

The reasons for the selection are documented here:

- [UPSTREAM-PRS.md](UPSTREAM-PRS.md): assessment of the open pull requests
- [UPSTREAM-ISSUES.md](UPSTREAM-ISSUES.md): assessment of the open issues, with solutions

## Rules

1. **One commit per fix.** The message names the upstream PR or issue with its full URL.
2. **Preserve the origin.** Adopt PRs by others with `git cherry-pick -x`, so that the author and the original commit
   remain visible. Adjustments go into a separate commit.
3. **Tested.** `make check` must pass before every commit. Where possible, add a test for the bug.
4. **No rewritten history.** No rebase and no force push, because others may build on this branch.
5. **Maintain the table.** Every fix is listed below.

## Syncing with upstream

First bring `master` up to date with upstream, then merge it into this branch:

```sh
git fetch https://github.com/ianlancetaylor/libbacktrace.git master
git switch master && git merge --ff-only FETCH_HEAD
git switch upstream-fixes && git merge master
```

If upstream has adopted a fix itself, the upstream version takes precedence in conflicts. The entry in the table then
gets the status "in upstream". Once upstream contains all fixes, this branch is no longer needed.

## Included fixes

None so far. The source code still matches the starting point.

| Upstream | Fix | Commit | Status |
|---|---|---|---|
