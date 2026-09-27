# Git hooks for this repo

`.git/hooks/` isn't tracked by git, so hooks that live only there don't ship with a clone. This
directory holds the tracked source; each clone points git at it once.

## Setup (once per clone)

```
git config core.hooksPath hooks
```

## What's here

- `pre-commit` — blocks a commit that adds a `docs/decisions/*.md` entry not using the
  `D-FW-YYYY-MM-DD-NN` ID format. Only checks newly added lines, so existing history (including
  the known pre-2026-09-11 `D-2026-09-11-01` ID collision, kept as-is per
  `HumanoidSkillLibrary/02_standards/knowledge_sync.md`) is never retroactively flagged. Bypass
  with `git commit --no-verify` for a deliberate exception, and say why in the commit message.

Added 2026-09-11 — see `02_standards/knowledge_sync.md` in the knowledge library for the full
decisions.md/open_gaps.md ownership split this enforces one piece of.
