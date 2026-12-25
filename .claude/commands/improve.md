---
description: Full improvement cycle for WellD. Runs the agents whose files the change touches, in order, then the senior review.
---

You are orchestrating a full WellD improvement cycle. Follow this exact sequence:

## Step 1 — Understand the change scope
Take the scope (hardware, firmware or both) from the request, or from the changes against `master` if the request doesn't say. Ask the user only if neither shows it.

Then, based on the scope, follow the appropriate track below.

In every track, spawn only the agents that have work: skip z2m-converter when no endpoint or payload field changes, case-engineer when neither the board layout nor the enclosure changes, docs-writer when nothing documented changes, and ci-engineer when no build, test or workflow step is affected. Never skip test-engineer or senior-reviewer. Say in the final summary which agents were skipped and why.

---

## Track A: Hardware change (PCB or case)

### Phase 1 — PCB (sequential, must finish first)
Delegate to pcb-engineer:
- Review and implement the requested PCB changes in hardware/pcb/
- Output: updated GPIO map, board dimensions, BOM diff, any constraints for downstream agents

### Phase 2 — Parallel (wait for Phase 1)
Spawn those of these that have work, simultaneously:
- firmware-engineer: update pin assignments and any driver changes based on PCB agent output
- case-engineer: verify board fit, update enclosure if dimensions changed
- z2m-converter: update converter if new sensors or payload fields were added

### Phase 3 — Sequential (wait for Phase 2)
- test-engineer: run all tests, fix regressions, report results
- docs-writer: update README tables (GPIO map, BOM, config options, MQTT payload)
- ci-engineer: check if any new CI steps are needed for the changes

---

## Track B: Firmware-only change

### Phase 1
Delegate to firmware-engineer:
- Implement the requested firmware changes
- Output: summary of what changed, any new config options, any payload changes

### Phase 2 — Parallel (wait for Phase 1)
Spawn those of these that have work, simultaneously:
- test-engineer: run host tests and Z2M tests, fix regressions
- z2m-converter: update converter if payload fields changed

### Phase 3
- docs-writer: update README config table, payload example, HA entity table
- ci-engineer: flag if new CI steps needed

---

## Track C: Both hardware and firmware

Run Track A in full. Firmware changes are handled in Phase 2 of Track A.

---

## Final Phase — Senior review (all tracks)

After all other phases complete, always spawn `senior-reviewer` as the last step:
- It diffs against `master` (`master...HEAD`, plus any uncommitted work) scoped to `hardware/pcb/`, `main/`, and `components/`, and runs the checks that apply
- If none of those paths changed in this cycle, it self-skips and the cycle completes normally
- If **CRITICAL** issues are found, **stop immediately** — surface the full report to the user and do not mark the cycle complete
- Include the full review report in the end-of-cycle summary regardless of verdict

---

## Rules for all tracks
- Never run pcb-engineer and case-engineer on the same files simultaneously
- Always run test-engineer before docs-writer — docs should reflect passing state only
- Always run senior-reviewer last — after test-engineer and docs-writer, before declaring the cycle complete
- If an agent reports a failure that isn't fixed within the cycle, stop and surface it to the user before continuing; list the fixed ones in the final summary
- If senior-reviewer returns BLOCKED, do not complete the cycle — report the CRITICAL findings to the user
- At the end, summarize: what changed, what tests passed, what docs were updated, senior-reviewer verdict, any open issues flagged
