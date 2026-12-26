# Development Lifecycle

## Workflow

```
Feature Idea
    ↓
[1] Plan (Architect mode)
    ↓
[2] Implementation (Code mode)
    ↓
[3] Format (`clang-format -i`) and compile (`pio run`)
    ↓
[4] Test (`pio test -e native`)
    ↓
[5] User Validation
```

## Optional Artifacts

For complex features, you can create extra planning documents, such as a PRD (Product Requirements Document) or an ADR (Architecture Decision Record):

| Artifact  | Purpose                      | Location              |
| --------- | ---------------------------- | --------------------- |
| PRD       | What & why (no tech details) | `docs/prd/prd-*.md`  |
| ADR       | How (technical decisions)    | `docs/adr/ADR_*.md`  |
| Plan      | Implementation breakdown     | `plans/PLAN_*.md`    |
| Milestones| Phased delivery plan         | `plans/MILESTONES_*.md` |

Rules for PRDs and ADRs:

- Refer only to earlier documents: code may refer to an ADR or PRD, and an ADR may refer to a PRD
- Do not refer forward: a PRD must not refer to an ADR, and an ADR must not refer to code
- Write PRDs and ADRs in timeless language: no phrases like "the current/previous implementation"
- Put technical decisions in the ADR, not in the PRD

## Quick Reference

| Step | Mode      | Check                              |
| ---- | --------- | ---------------------------------- |
| 1    | Architect | Plan exists                        |
| 2    | Code      | Source files                       |
| 3    | Code      | `pio run` success                  |
| 4    | Code      | `pio test -e native` success       |
| 5    | User      | User confirmation of requirements  |
