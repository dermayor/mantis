# Everything else glab can do

For the full top-level command list at any time: `glab --help`. This file covers the ones most likely to
come up beyond MRs and issues; for anything else, `glab <command> --help` is authoritative.

## `glab ci` — pipelines and jobs

Covered in SKILL.md: `status`, `view`, `list`.

| Subcommand | What it does |
|---|---|
| `get` | Details of a specific pipeline (read-only) |
| `lint` | Validate a `.gitlab-ci.yml` file without running it — safe to run freely |
| `run` | Trigger a new pipeline — write action, confirm |
| `run-trig` | Run a pipeline trigger (external trigger token) — write action, confirm |
| `retry <job>` | Retry a failed job — write action, confirm |
| `cancel <command>` | Cancel a running pipeline/job — write action, confirm |
| `delete <id>` | Delete a pipeline record — write action, confirm |
| `trace <job>` | Stream a job's log in real time (read-only) |
| `artifact <ref> <job>` | Download artifacts from the last pipeline (read-only, but writes to local disk) |
| `trigger <job>` | Trigger a manual job — write action, confirm |
| `config <command>` | Inspect/validate CI/CD config |

## `glab repo` — projects/repositories

| Subcommand | What it does |
|---|---|
| `view [repo]` | Show project info (read-only) |
| `clone <repo>` | Clone a project — treat like any other clone, no special confirmation needed |
| `create [path]` | Create a new GitLab project — write action, confirm name/namespace/visibility |
| `fork <repo>` | Fork a project — write action, confirm |
| `delete <name>` | Delete a project — **highly destructive**, always confirm explicitly and make sure the user said this project by name |
| `transfer [repo]` | Move a project to a new namespace — write action, confirm |
| `update [path]` | Change project settings — write action, confirm |
| `archive <command>` | Download a source archive (read-only) |
| `contributors` / `list` / `search` | Read-only listing/search |
| `members <command>` | Manage project members (add/remove/change role) — write action, confirm |
| `mirror` | Configure repo mirroring — write action, confirm |
| `prune` | Delete local branches whose MR was already merged — local-only, low risk, but still mention what it removed |
| `remote <subcommand>` | Manage git remotes for the project |
| `publish <command>` | Publish project resources |

## `glab label` — labels

`create`, `edit`, `delete` are write actions (confirm name/color/description before running). `list` and
`get <id>` are read-only.

## `glab release` — releases

Bundles a git tag with release notes and downloadable assets. `create <tag>`, `upload`, `delete` are write
actions — confirm the tag and asset list first. `list` and `view <tag>` are read-only. `download` writes to
local disk but doesn't affect GitLab state, so it's low-stakes.

## Everything not listed here

`glab --help` lists every top-level command (`milestone`, `variable`, `snippet`, `token`, `alias`, `api`,
`auth`, `container-registry`, `deploy-key`, `gpg-key`, `incident`, `iteration`, `job`, `packages`, `runner`,
`schedule`, `search`, `securefile`, `security`, `ssh-key`, `todo`, `user`, `work-items`, `changelog`,
`cluster`, `config`, and more — some marked EXPERIMENTAL or BETA by glab itself). The pattern holds
throughout the tool: `list`/`view`/`get`/`status` subcommands are read-only, anything that creates,
updates, or deletes a resource is a write action and should be confirmed with the user first, including the
exact content being written. When in doubt about what a command does, `--help` on it before running it.

`glab api <endpoint>` is an escape hatch for anything not covered by a dedicated subcommand — it makes an
authenticated request directly against the GitLab REST/GraphQL API using your `glab auth` credentials.
Useful for one-off queries; treat any non-GET call through it as a write action too.
