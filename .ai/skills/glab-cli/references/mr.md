# `glab mr` — full subcommand map

Run `glab mr <subcommand> --help` for the complete flag list on any of these; this is a map of what
exists, not a full reprint. `-R`/`--repo` (on nearly every subcommand) targets a project other than the
current directory's.

Covered in the main SKILL.md already: `create`, `note`, `view`, `list`, `merge`, `diff`.

| Subcommand | What it does | Notes |
|---|---|---|
| `checkout [<id>\|<branch>\|<url>]` | Check out an MR's branch locally | Read-only-ish (fetches + switches branch); `--branch` renames the local branch |
| `update [<id>\|<branch>]` | Edit title/description/labels/assignees/reviewers/target-branch, mark ready/draft | Write action — confirm content first |
| `close [<id>\|<branch>]` | Close an MR without merging | Write action — confirm |
| `reopen [<id>...\|<branch>...]` | Reopen a closed MR | Write action — confirm |
| `delete [<id>\|<branch>]` | Delete an MR entirely | Write action — confirm; this is not the same as closing |
| `approve [<id>\|<branch>]` | Approve an MR | Write action — confirm (it's a review signal, not neutral) |
| `revoke [<id>\|<branch>]` | Revoke your own approval | Write action — confirm |
| `approvers [<id>\|<branch>]` | List who's eligible to approve | Read-only |
| `rebase [<id>\|<branch>]` | Rebase the MR's source branch onto its target | Write action — rewrites history on the remote branch, confirm |
| `for` | Create an MR directly from an issue (`-i`) | Same considerations as `create` |
| `issues [<id>\|<branch>]` | List issues that will auto-close when the MR merges | Read-only |
| `subscribe` / `unsubscribe [<id>\|<branch>]` | Toggle notifications for yourself on an MR | Low-stakes but still a write; fine to just do if asked |
| `todo [<id>\|<branch>]` | Add the MR to your GitLab to-do list | Low-stakes write |

## `glab mr note` in depth

The bare form (`glab mr note -m "text" <id>`) posts a plain comment — this is what SKILL.md's "Comment on
an MR" workflow uses. Subcommands give finer control over threaded discussions:

| Subcommand | What it does |
|---|---|
| `note create [<id>\|<branch>]` | Same as the bare form but explicit; supports starting a new discussion thread |
| `note list [<id>\|<branch>]` | List existing discussions/notes (read-only) |
| `note update <note-id> [<id>\|<branch>]` | Edit an existing comment's body — write action, confirm |
| `note delete <note-id> [<id>\|<branch>]` | Delete a comment — write action, confirm |
| `note resolve <discussion-id> [<id>\|<branch>]` | Mark a review thread resolved |
| `note reopen <discussion-id> [<id>\|<branch>]` | Reopen a resolved thread |

These are marked EXPERIMENTAL by glab itself as of 1.108 — flag counts and behavior may shift between
versions, so cross-check with `--help` if something doesn't match.
