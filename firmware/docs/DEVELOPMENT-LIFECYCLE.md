# Development Lifecycle

## Workflow

```
Feature Idea
    ↓
[1] Plan (Architect mode)
    ↓
[2] Implementation (Code mode)
    ↓
[3] Format and compile (`pio run`)
    ↓
[4] Test (`pio test`)
    ↓
[5] User Validation
```

## Optional Artifacts

For complex features, additional planning artifacts can be created:

| Artifact  | Purpose                      | Location              |
| --------- | ---------------------------- | --------------------- |
| PRD       | What & why (no tech details) | `docs/prd/PRD_*.md`  |
| ADR       | How (technical decisions)    | `docs/adr/ADR_*.md`  |
| Plan      | Implementation breakdown     | `plans/PLAN_*.md`    |
| Milestones| Phased delivery plan         | `plans/MILESTONES_*.md` |

When using PRD/ADR workflow:

- Forward references are disallowed: PRD must not reference an ADR, ADR must not reference code
- Only backward references are allowed: code may reference ADR/PRD, ADR may reference PRD
- PRD and ADR must be timeless — no temporal references like "the current/previous implementation"
- PRD must not contain technical decisions; ADR contains the technical decisions

## Quick Reference

| Step | Mode      | Check                              |
| ---- | --------- | ---------------------------------- |
| 1    | Architect | Plan exists                        |
| 2    | Code      | Source files                       |
| 3    | Code      | `pio run` success                  |
| 4    | Code      | `pio test` success                 |
| 5    | User      | User confirmation of requirements  |
