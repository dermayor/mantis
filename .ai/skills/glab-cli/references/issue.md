# `glab issue` — full subcommand map

Covered in the main SKILL.md already: `create`, `note`, `view`, `list`.

| Subcommand | What it does | Notes |
|---|---|---|
| `close [<id>\|<url>]` | Close an issue | Write action — confirm |
| `reopen [<id>\|<url>]` | Reopen a closed issue | Write action — confirm |
| `delete <id>` | Delete an issue entirely | Write action — confirm; not the same as closing |
| `update <id>` | Edit title/description/labels/assignees/milestone/weight/due-date/confidentiality | Write action — confirm content first |
| `subscribe <id>` / `unsubscribe <id>` | Toggle notifications for yourself | Low-stakes write, fine to just do if asked |
| `board [command]` | Work with issue boards (list/view board columns) in the project | Mostly read-only viewing; check `--help` for any write subcommands |

`glab issue create` supports `--linked-mr <iid>` and `--linked-issues <iids>` for wiring up relationships
at creation time, and `--template` to pull from `.gitlab/issue_templates/`. `-c`/`--confidential` marks the
issue confidential — worth calling out to the user since it changes who can see it, even though it's a
"safer" direction than making something public.

`glab issue note <id> -m "text"` posts a plain comment (no threaded-discussion subcommands like `mr note`
has — issues just have flat comments).
