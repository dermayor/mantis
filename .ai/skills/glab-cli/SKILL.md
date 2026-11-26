---
name: glab-cli
description: Work with GitLab from the command line via the `glab` CLI — creating and updating merge requests, commenting on MRs or issues, checking CI pipeline status, managing issues, and anything else glab can do. Use this whenever the user asks to open/create an MR (merge request), comment on or review an MR or issue, check pipeline/CI status on GitLab, list or look up MRs/issues, or mentions `glab`, GitLab merge requests, or GitLab issues — even if they don't name the CLI explicitly (e.g. "can you open an MR for this", "leave a comment on !42", "is the pipeline green").
---

# glab CLI

`glab` is GitLab's official CLI — the GitLab equivalent of GitHub's `gh`. It talks to whichever GitLab
instance the current repo's remote points at (gitlab.com or a self-hosted instance), authenticated via
`glab auth status` / `glab auth login`.

## Before doing anything

1. Confirm you're in a git repo with a GitLab remote, or pass `-R OWNER/REPO` / `--repo` to target a
   different one. If it's unclear which project you're operating on, run `glab repo view` or check
   `git remote -v` rather than guessing.
2. If a command fails with an auth error, run `glab auth status` and report what it says — don't try to
   silently work around it or prompt for a token yourself.

## The rule that matters most: confirm before you write

`glab` can take actions that are visible to other people and hard to undo, in exactly the same category as
`git push` or commenting on a GitHub PR: creating an MR, posting a comment, merging, closing, reopening,
deleting, or updating title/description/labels. Before running any of these, show the user the exact
command (and the full text of any comment/description body) and get their go-ahead — the same way you'd
confirm before `git push` or posting to Slack. Don't pass `--yes`/`-y` to skip glab's own confirmation
prompt unless the user has already told you to proceed.

Read-only commands (`view`, `list`, `diff`, `note list`, `ci status`, `auth status`, etc.) need no
confirmation — run them freely to gather context.

## Common workflows

**Open an MR from the current branch:**
```bash
glab mr create --fill                                    # title/description from commit history, prompts before submitting
glab mr create --title "Fix login bug" --description "…" --label bugfix --assignee username
glab mr create --fill --draft                             # mark as draft/WIP
```
`--fill` alone still shows a confirmation prompt unless you add `--yes` — which, per the rule above, only
add once the user has confirmed the title/description/labels themselves. `-R`/`--repo` targets a repo other
than the cwd; `--target-branch` overrides the default base branch.

**Comment on an MR or issue:**
```bash
glab mr note -m "your comment text" <mr-id-or-branch>
glab issue note <issue-id> -m "your comment text"
```
Show the user the exact comment text before running this — it posts immediately and is visible to
everyone on the MR/issue.

**Look up / list MRs or issues (read-only, no confirmation needed):**
```bash
glab mr view 123 --comments        # full MR detail including discussion
glab mr list --assignee=@me --draft
glab issue list --label bug
glab mr diff 123                   # see the actual code diff
```
Add `--output json --jq '<expr>'` to any list/view command for scriptable, filtered output instead of
parsing the text table.

**Check CI/pipeline status:**
```bash
glab ci status                     # pipeline for the current branch
glab ci view                       # interactive job list for the current branch's pipeline
glab ci list
```

**Merge an MR** (write action — confirm first, and note the default auto-merge-on-green behavior):
```bash
glab mr merge 123                  # waits for pipeline to pass, then merges (auto-merge is on by default)
glab mr merge 123 --auto-merge=false --squash
```

For anything not covered above — labels, milestones, releases, repo settings, CI job control, snippets,
etc. — check `references/` first, then fall back to `glab <command> --help` or `glab <command> <sub> --help`
directly; glab's own help text is thorough and authoritative over anything restated here.

- `references/mr.md` — full `mr` subcommand map (checkout, rebase, approve, subscribe, todo, …)
- `references/issue.md` — full `issue` subcommand map
- `references/other.md` — `repo`, `ci`, `label`, `release`, and other top-level commands worth knowing about

## Output format

There's no fixed report format here — just run the relevant `glab` command(s) and relay the result
(or, for write actions, the proposed command and content) to the user in plain language. For list/view
output, prefer letting `glab`'s own formatting show through rather than re-rendering it as a table or
JSON dump.
