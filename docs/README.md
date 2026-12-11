# OLSRT documentation index

This directory holds documentation that belongs with the runtime itself: release history, explicit contract tracking, and version-specific notes. The root README is the entry point; this page is the index when you need the deeper records.

## Start here

| Document | Why you’d open it |
|---|---|
| [`CHANGELOG.md`](CHANGELOG.md) | What changed across releases, grouped by version and change type |
| [`CORE_CONTRACTS.md`](CORE_CONTRACTS.md) | The guarantees OLSRT needs to verify around scheduling, threading, ownership, cancellation, synchronization, and cleanup |
| [`releases/v1.3.3.md`](releases/v1.3.3.md) | Bug-fix notes available for the v1.3.3 release record |
| [`releases/v1.3.5.md`](releases/v1.3.5.md) | Release notes for the documentation and CI hygiene work recorded as v1.3.5 |

## How these docs are meant to work together

- The **changelog** records changes that landed.
- A **release note** explains a particular release in more detail, including practical upgrade information.
- The **core contracts** document tracks what the runtime can promise and what evidence is still missing.
- The **roadmap** sequences future work. It is a plan, not a record of completed behavior.

When these documents disagree with the source, fix the mismatch explicitly. Don’t silently turn an intended feature into a shipped claim.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
