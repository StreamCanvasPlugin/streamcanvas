# TASK: StreamCanvas Editor — UX Audit & Fixes
> Created: 2026-07-21 | Updated: 2026-07-21

## Goal
Audit + improve UX/correctness of the StreamCanvas Qt6 editor (plan approved, see PLAN.md).
Per user redirect: engine-related fixes go in the separate engine clone
`~/Projects/obs-graphics-engine` (master, dirty tree — touch only serialization/asset code),
then the editor's submodule is bumped to consume them. Editor branch: `ux-audit-fixes`.
Dark-only theme. Rotation & multi-select deferred.

## Plan
### Engine (~/Projects/obs-graphics-engine)
- [x] E1: Expose ParseElement/SerializeElement as public `ogt::` API (title.h/.cpp) — VERIFIED
- [x] E2: Title::Save missing-asset — throws (path listed), no broken .ogt — VERIFIED
- [x] E3: Title::Save basename collision — de-dupe to `@name`/`@name_1` — VERIFIED
- [x] E4: `.ogt` title.json `version:1` field (write + tolerant read/warn) — VERIFIED
### Editor (obs-graphics-editor)
- [x] P0-1: Refactor elementToJson/insertElementFromJson to call `ogt::` API — VERIFIED
      (mirror of E1 applied to submodule working tree; formal submodule bump pending)
- [x] P0-2: selection retargets wrong element after delete/reorder — VERIFIED (code deb5b2b + GUI smoke)
- [x] P0-3: ID rename not undoable + corrupts undo history — VERIFIED (impl+reviewer APPROVE + GUI)
- [x] P0-4: editor-side missing-asset validation (complements E2) — VERIFIED (inline GUI + review)
- [x] P1-1: Delete shortcut (Del/Backspace) + new Duplicate cmd (Ctrl+D) — VERIFIED (impl+review+GUI)
- [x] P1-2: selection-handle hit-slack (+nearest-center tiebreak) — VERIFIED (deterministic test)
- [x] P1-3: tree resets every doc change (flicker/lost selection) — VERIFIED (impl+review+GUI part b)
- [x] P1-4: undo merge granularity (text per-keystroke; spinboxes merge forever) — VERIFIED (GUI timing)
- [x] P1-5: catch(...){} swallows errors — VERIFIED (load/save+rename via P0-4/P0-3; ribbon typed-catch)
- [x] P1-6: hardcoded neutral colors → palette roles (dark-only) — VERIFIED (GUI: F1 dialog renders)
- [x] P1-7: ColorWheel HiDPI DPR — VERIFIED (build + no-regression reasoning; dpr==1 is a no-op)
- [x] Delete dead ui/graphicproperties.{h,cpp}, ui/titleproperties.{h,cpp}, ui/transformeditor.{h,cpp}, ui/animationeditor.{h,cpp} — all confirmed unreferenced (graphicproperties wasn't even compiled; the other three were compiled but never instantiated live). VERIFIED (build exit 0, grep confirms 0 remaining references)
### P2 — Medium (minus P2-4) (plan approved 2026-07-23)
Plan file: ~/.claude-personal/plans/yes-plan-it-except-prancy-thacker.md. P2-4
(AnimationTimingEditor handle-overlap) explicitly excluded — widget flagged as a future
redesign candidate instead of a patch target (see note at end of plan file).
- [x] P2-1: `WaitCursor` RAII guard (ui/UiUtils.h) on 5 file/image I/O call sites
      (onOpen/onSave/onSaveAs/doPaste x3/dropEvent) — VERIFIED (impl+reviewer round 1
      flagged 4 spots where the guard's scope wrongly covered a blocking QMessageBox::warning;
      corrected to narrow-scope-then-check-bool-outside pattern; rebuild exit 0, orchestrator
      diff-confirmed all 4 fixes + the already-correct spots untouched)
- [x] P2-2a: focus restoration for the two Qt::Tool popups (gradient dialogs, content editor)
      — VERIFIED (impl round 1 used a single shared m_focusBeforeGradDlg; implementer itself
      flagged Fill+Stroke dialogs can be open simultaneously with no exclusivity, causing a
      wrong-restore clobber; split into m_focusBeforeFillGradDlg/m_focusBeforeStrokeGradDlg
      keyed by the existing isFill bool already threaded through wire()/makeGradDialog;
      reviewer APPROVE: fill/stroke pairing correct, content-dialog connect fires once via
      lazy-init guard, QPointer safely no-ops on destroyed target, build exit 0)
- [x] P2-2b: setTabOrder chains across the 5 ribbon build*Tab functions — VERIFIED
      (impl: QWidget::setTabOrder(...) chains added to buildElementTab/buildStyleTab/
      buildTextTab/buildImageTab per spec; buildQrTab intentionally has none. Explicit
      QWidget:: qualification required since RibbonFormatSection is a QObject, not
      QWidget, subclass — confirmed via header. Two chains (Style/Image tabs) sit inside
      an unconditional nested layout-group block rather than the function's outer closing
      brace because their last widget (copyStyleBtn/browseBtn) is scoped locally there —
      orchestrator confirmed both blocks are unconditional and all chain widgets are fully
      constructed+added-to-layout before the setTabOrder calls. Build exit 0.) NOTE: live
      qt-auto-test Tab-traversal check could NOT run this session — this session's Bash
      sandbox runs in a separate container PID namespace from the real desktop/X11 session
      (confirmed via `ps -ef` showing a container-local PID 1 init), so qt-auto-test cannot
      inject into a launched window even with the sandbox flag relaxed (one launch attempt
      segfaulted exit 139 in-sandbox; a second with the sandbox relaxed ran but was
      unreachable by `qt-auto-test widgets`). Different failure mode than the
      Wayland-drag-gesture limitation noted elsewhere in this file. Verified at
      code-review level only (widget names/scope/qualification all confirmed correct) —
      same confidence bar this file already uses for other non-GUI-injectable changes
      (e.g. D1-5b). Residual SARibbon Tab-traversal-start risk flagged in the plan file
      remains formally unconfirmed live; a user spot-check is recommended before relying
      on this in daily use.
- [x] P2-3: fitToWindow() margin (kFitMargin=0.92 instead of exact edge-to-edge) — VERIFIED
      (orchestrator direct one-liner per CLAUDE.md exception: letterboxRect() already
      recomputes an exact fit from live widget size on every call, m_zoom is a pure
      post-multiplier on top of it, so the only change needed was the constant;
      build exit 0)
- [x] P2-5: no code change — RibbonFormatSection::onDocumentChanged looks up selection by
      ID on every documentChanged, refreshes unconditionally; index shifts from deleting a
      different element don't affect it. CLOSED (investigation only).

### D-1 — Rotation/shear-correct canvas manipulation (plan approved; add rotate handle; full rot+shear resize)
- [x] D1-1: transform helper (elementToWidgetTransform / elementLinear / makeElementTransform) — VERIFIED (impl+reviewer APPROVE, numeric 0.0 error vs Cairo)
- [x] D1-2: rotation-aware SelectionHandles API + rotate handle (9th) — VERIFIED (impl+deterministic handles_test PASS; reviewer skipped per P1-2 pure-geometry precedent)
- [x] D1-3: overlay drawing via transform (polygon box, mapped handles) — VERIFIED (impl build exit 0; mechanical migration, orchestrator diff-reviewed)
- [x] D1-4: hit-test (inverse-map body) + direction-based cursors — VERIFIED (impl build exit 0; orchestrator diff-review; identity case reduces to old AABB, no regression)
- [x] D1-5a: full rot+shear resize math (inverse-map delta + anchor-fixed solve); snapping identity-only — VERIFIED (impl+reviewer APPROVE, deterministic resize_test PASS incl. 90°+shear anchor-fixed, re-run by orchestrator)
- [x] D1-5b: rotate drag mode (DragMode::Rotate, kRotateHandle press → SetElementRotationCmd) — VERIFIED (impl build exit 0 + rotate_test PASS; reviewer pass for the un-GUI-testable drag gesture)
- [x] D1-6: verification (4 deterministic tests + qt-auto-test GUI) — VERIFIED (rotation+shear overlay + hit-test confirmed live; drag gestures via deterministic tests)

### D-2 — Multi-select (canvas marquee + tree ExtendedSelection + group ops) (plan approved 2026-07-22)
Plan file: ~/.claude-personal/plans/plan-d-2-golden-jellyfish.md. Additive layer: keep
`EditorTitle::m_selection` as the active/anchor (ribbon + all single-select readers untouched),
add a pointer-anchored selection SET on top. Scope (user): include align/distribute; MOVE-ONLY on
multi (no group-resize box; single-select keeps full resize/rotate); ribbon shows the active element.
- [x] D2-1: multi-selection model in EditorTitle (selectedIndices/toggle/setMultiSelection/
      selectionSetChanged; validateSelection re-anchors the whole set) — VERIFIED (impl build exit 0
      + reviewer APPROVE: single-select regression-free, active-always-a-member invariant, no
      under-emit). Contract note: setMultiSelection promotes front() if activeIndex not in indices.
- [x] D2-2: canvas marquee + multi-element highlight (handle box only when count==1) — VERIFIED
      (impl build exit 0 + reviewer APPROVE). Reviewer caught + orchestrator fixed: gate hitHandle
      in mousePress + updateCursorForPos on selectionCount()<=1 so 2+ selection can't grab an
      invisible resize/rotate handle on the anchor (rebuild exit 0). Marquee uses
      QPainterPath::intersects (rotated-quad correct, both containment directions).
- [x] D2-3: canvas group move drag + keyboard nudge (N SetElementBoundsCmd under one macro) —
      VERIFIED (impl build exit 0 + reviewer APPROVE: group built at press; snapped active-delta
      applied to all members from captured origs, no frame accumulation; release commits changed
      members under one macro, revert-before-push captures correct before-value; m_dragGroup cleared
      on every exit path. Group arrow-nudge = one macro per press (no cross-press coalescing, noted).
- [x] D2-4: group delete + duplicate (id-based, index-shift-safe macros) — VERIFIED (impl build
      exit 0 + orchestrator diff-review; reviewer round skipped per P1-2/D1-3 mechanical-change
      precedent). delete: ids resolved BEFORE removal (RemoveElementCmd by-id, shift-safe), single
      fast-path unchanged, multi under one macro. duplicate: insertElementCopy split into
      insertElementCopyImpl (id-returning, no selection) + wrapper; multi loops under one macro then
      setMultiSelection(newIndices, back()) keeps copies selected. updateToolBarState gates on
      selectionCount()>0. NOTE: copy/cut still single-active (clipboard is one json) — deferred.
- [x] D2-5: tree ExtendedSelection two-way sync — VERIFIED (impl build exit 0 + orchestrator
      diff-review; recursion-safe both directions via m_syncingSelection guard — view→setMultiSelection
      →selectionSetChanged→guarded; editor→select()→guarded). ExtendedSelection; onViewSelectionChanged
      rebuilds from full selectedIndexes(); onEditorSelectionSetChanged (driven by selectionSetChanged)
      selects all rows + sets current to active; Title/None fallback preserved; context-menu Remove
      now multi-aware. Tree modifier-click is GUI-injectable → live-verified in final D2 pass.
- [x] D2-6: ribbon shows active + Ctrl+A select-all + toolbar state — VERIFIED (impl build exit 0 +
      orchestrator diff-review; trivial). Select All (Icons16::Action_SelectAll, QKeySequence::SelectAll)
      → setMultiSelection over all VisualElements; enabled when elements.size()>1; "N elements selected"
      status hint via selectionSetChanged. Ribbon already shows active element (onSelectionChanged
      unchanged, approved).
- [x] D2-7a: align/distribute MATH + canvas AABB helper + MainWindow apply — VERIFIED (impl build
      exit 0 + orchestrator diff-review + deterministic align_test PASS (failures=0): 6 align modes,
      distribute H/V, unsorted-index mapping, <3/empty edge cases). New AlignMath.h (pure, header-only,
      registered in CMakeLists); CanvasWidget::elementTitleAABB reuses elementLocalToTitle (rotation/
      shear-correct); MainWindow alignSelected(>=2)/distributeSelected(>=3) push SetElementBoundsCmd
      (no pre-mutate; push applies + captures before), no empty macro, single-change fast path.
- [x] D2-7b: Arrange ribbon UI (6 align + 2 distribute actions) + enable gating — VERIFIED (impl
      build exit 0 + orchestrator diff-review). Home→Arrange panel: 6 align (Action_Align* icons) +
      2 distribute (Action_Distribute* icons) in 3 makeSmallStack columns (3+3+2), connected to
      alignSelected(mode)/distributeSelected(bool); updateToolBarState gates align≥2, distribute≥3.

### D-3 — Tree layers-panel parity (minus visibility, user-deferred) (plan approved 2026-07-22)
Plan file: ~/.claude-personal/plans/plan-d-3-except-visibility-starry-teacup.md. Editor-only.
- [x] D3-1: in-place tree rename (ItemIsEditable childless-only, EditRole, setData mirrors ribbon
      validation → SetElementIdCmd; DoubleClicked/EditKeyPressed) — VERIFIED (build exit 0 +
      reviewer APPROVE: validation parity with ribbon, ribbon re-syncs via pointer revalidation).
- [x] D3-2: reorder Bring-to-Front/Forward/Backward/To-Back — new ui/widgets/ZOrderOps.h
      (applyReorder reuses SetElementFieldCmd<int> zOrder + dropMimeData renumber pattern);
      tree "Order" submenu + Home→Arrange ribbon (4 actions, Ctrl+]/[/Shift) — VERIFIED (build
      exit 0 + reviewer APPROVE: renumber parity with drag-drop, ops/clamping/undo correct).
- [x] D3-3: context-menu Duplicate + Cut/Copy/Paste/Paste-in-Place — 5 new TitleTreeView signals
      wired to existing MainWindow onDuplicate/onCut/onCopy/doPaste — VERIFIED (build exit 0 +
      orchestrator diff-review; pure wiring to already-reviewed slots).
- [x] D3-4: lock — TitleDocument isElementLocked/setElementLocked via metadata["locked_ids"]
      (applyMutation, non-undoable, brand_colors precedent); TitleTreeModel 2nd column
      (Action_Lock / faded Action_Unlock, column-aware flags); TitleTreeView click-toggle +
      28px fixed col; CanvasWidget hitTest/marquee skip locked + isActiveSelectionLocked gates
      handle-grab/cursor — build exit 0; reviewer IN PROGRESS. (Interactive halves — click-toggle,
      col sizing, canvas guard — finished by orchestrator after the implementer agent hit a
      session limit mid-task; TitleDocument API + tree column had already landed.)

### D-4 — .ogt schema versioning / forward-compat (engine-side, ~/Projects/obs-graphics-engine)
Plan file: same. Full forward-compat (user-chosen). Engine clone; push to MIT origin GATED on user.
- [x] D4-1: unknown-key preservation — VisualElement + Title `extra` json; ParseElement captures
      leftover keys (known-key sets), SerializeElement/Save merge back ("known keys win") —
      VERIFIED (engine build exit 0 + scratchpad unknown_key_roundtrip PASS + reviewer APPROVE:
      byte-identical when no unknowns, sets exhaustive). Known gap: nested keys inside
      fill/stroke/shadow sub-objects still dropped (out of scope).
- [x] D4-2: major/minor version + read policy — kOgtSchemaMajor/Minor, dual-write
      schema_version{major,minor}+legacy version int; ClassifySchema (Ok/OlderMigrate/NewerMinor/
      NewerMajor); NewerMajor=load-degraded (not reject) — VERIFIED (build exit 0 +
      schema_version_test 22 checks PASS + reviewer APPROVE, one note folded into D4-3).
- [x] D4-3: MigrateTitleJson scaffold (no-op identity today, call site + extension point) +
      version-resolution hardening (is_number_integer guards → malformed schema_version degrades,
      no throw) — build exit 0; migration_hardening_test PASS (+ D4-1/D4-2 regressions re-run PASS
      by orchestrator); reviewer IN PROGRESS. (Impl agent hit a session limit after tests passed.)
- [x] D4-4: structured load diagnostic (engine→editor) replacing fprintf(stderr) — CODE COMPLETE,
      reviewed by orchestrator. Engine: Title::LoadDiagnostic{Severity{None,Info,Warning},message}
      struct + m_loadDiagnostic member + GetLoadDiagnostic(); Load populates Info(NewerMinor)/
      Warning(NewerMajor), removes both stderr warnings — engine build exit 0. Editor:
      TitleDocument::lastLoadDiagnostic() (mirrors lastError pattern) set in load(); MainWindow::onOpen
      shows non-blocking heap QMessageBox (WA_DeleteOnClose+show()) on severity!=None.
      Editor build FAILS exit 1 — EXPECTED & VERIFIED to be ONLY the submodule-pin issue: every error
      is `Title::LoadDiagnostic`/`GetLoadDiagnostic` missing because engine/ submodule is still pinned
      pre-D4-4 (grep LoadDiagnostic engine/title.h → 0). Compiles once D4-6 bumps the submodule.
- [x] D4-5: document versioning policy in engine/CLAUDE.md — DONE. Added "## Schema versioning &
      forward compatibility" section to /home/diego/Projects/obs-graphics-engine/CLAUDE.md (version
      constants, minor/major bump policy, unknown-field-preservation guarantee, ClassifySchema read
      policy table, migration hooks, LoadDiagnostic). Docs only — no build impact.
- [x] D4-6: submodule bump + build + verify + push — DONE. Engine committed `7ad3032` (4 content
      files; filemode churn excluded) and PUSHED by user — `origin/master` tip = 7ad3032, nothing
      unpushed (verified `git log origin/master..master` empty after fetch). Submodule bumped
      7ec908f→7ad3032. Editor rebuild `cmake --build build` → exit 0. Engine D4 verify (scratchpad
      d4_verify links libengine.a) → 9/9 checks PASS + diagnostic bands current=None/minor=Info/
      major=Warning (correct messages). Editor D-3/D-4 work committed as a SINGLE commit (user's
      choice) `2eef380` incl. submodule bump + ZOrderOps.h.

## Log
### 2026-07-23 — P2 batch (minus P2-4) + dead-code cleanup
- Plan file: ~/.claude-personal/plans/yes-plan-it-except-prancy-thacker.md. User confirmed
  (AskUserQuestion) broadening dead-file cleanup to 4 files, not just graphicproperties.
- Dead-code cleanup: deleted ui/graphicproperties.{h,cpp} (already uncompiled),
  ui/titleproperties.{h,cpp}, ui/transformeditor.{h,cpp}, ui/animationeditor.{h,cpp}
  (compiled but never instantiated live) + removed their CMakeLists.txt lines. Pre-deletion
  grep confirmed zero external references. `cmake -B build && cmake --build build -j$(nproc)`
  → exit 0. Post-deletion grep confirmed 0 remaining references.
- P2-1 WaitCursor guard: round 1 (impl) placed `WaitCursor wc;` before 4 `if(!...)` checks
  whose failure branch shows a blocking `QMessageBox::warning` (onOpen/onSave/onSaveAs/
  doPaste Guard B) — orchestrator diff-read caught the guard's scope wrongly covering the
  modal dialog; reviewer independently confirmed the same 4 spots + found nothing else wrong.
  Round 2 (impl) narrowed each to `{ WaitCursor wc; ok = ...; }` then check `ok` outside the
  guard before the QMessageBox. Rebuild exit 0, orchestrator diff-confirmed the fix.
- P2-2a dialog focus restoration: round 1 (impl) used one shared `m_focusBeforeGradDlg` for
  both Fill/Stroke gradient dialogs; implementer itself flagged they can be open
  simultaneously (no exclusivity enforced) causing a wrong-restore clobber. Round 2 split
  into `m_focusBeforeFillGradDlg`/`m_focusBeforeStrokeGradDlg` keyed by the existing isFill
  bool. Reviewer APPROVED: fill/stroke pairing correct (verified call sites), content-dialog
  `finished` connect fires exactly once via the lazy-init guard, QPointer safely no-ops on a
  destroyed target, build exit 0.
- P2-2b tab order: impl added `QWidget::setTabOrder(...)` chains to buildElementTab/
  buildStyleTab/buildTextTab/buildImageTab (buildQrTab has none, single button) exactly per
  spec; explicit `QWidget::` qualification needed since RibbonFormatSection is a QObject not
  QWidget subclass. Orchestrator verified (after a reviewer agent hit the account's monthly
  API spend limit mid-review): all widget names in scope, both nested-block chain placements
  (Style/Image tabs, where the last widget is function-local) sit in unconditional blocks
  after full construction, build exit 0. Live qt-auto-test Tab-traversal check could NOT run
  this session — confirmed via `ps -ef` that this session's Bash sandbox is a separate
  container PID namespace from the real X11 desktop session, so qt-auto-test can't inject
  into a launched window regardless of the sandbox flag (one attempt segfaulted exit 139
  in-sandbox, a second outside-sandbox launched but was unreachable by `qt-auto-test
  widgets`). Verified at code-review level only; flagged as needing a user spot-check.
- P2-3 fitToWindow margin: orchestrator direct one-liner (CLAUDE.md exception) —
  `kFitMargin=0.92` constant + `fitToWindow()` now sets `m_zoom = kFitMargin` instead of
  `1.0`. `letterboxRect()` already recomputes an exact fit from live widget size on every
  call, so no new coordinate math needed. Build exit 0.
- P2-5: investigation-only closure, no code change — RibbonFormatSection::onDocumentChanged
  already looks up the selection by ID (not index) on every documentChanged and refreshes
  unconditionally, so deleting a different/lower element can't leave it stale. Confirmed via
  Explore-agent read of the current live code; the file the original audit cited
  (graphicproperties.cpp:53) is dead code removed in this same pass.
- Full rebuild at HEAD after all 6 subtasks: `cmake --build build -j$(nproc)` → exit 0
  (`ninja: no work to do`, nothing stale).
- Not done this pass (by user request): P2-4 (AnimationTimingEditor handle-zone overlap) —
  flagged instead as a redesign candidate; see the note in the plan file for the structural
  reasoning (ScrubRuler is dead/unwired code that was clearly meant to be the shared
  playhead, no zoom/pan concept, rebuild-on-every-tab-switch, shallow MainWindow coupling
  makes a future rewrite low-risk).
- Not committed — awaiting user go-ahead (all P0/P1/D-1..D-4 work was previously committed
  per-item; this P2 batch follows the same one-commit-per-item convention once approved).

### 2026-07-21
- Branch `ux-audit-fixes` created (exit 0); engine submodule populated (48 files); editor
  built clean via background cmake (exit 0).
- Verified: engine already serializes data_anim (title.cpp:650-655 master) — the loss is the
  editor's DUPLICATE serializer. `mask` is documented but unimplemented in engine (0 matches).
- Engine `ParseElement` (title.cpp:422) / `SerializeElement` (:599, takes AssetRegFn) are
  `static`; editor must reuse via new public wrappers passing identity asset callback.
- `~/Projects/obs-graphics-engine` = master 934cef4 (ahead of submodule 6db8ded), tree dirty
  with unrelated CI/CMake/LICENSE edits — commit only serialization/asset files.

## Log (verification)
### 2026-07-21 — E1 + P0-1
- Engine E1 built clean (implementer, `cmake --build build --target engine` exit 0).
- Editor P0-1 built clean (`cmake --build build` exit 0, ninja). Reviewer APPROVED round-trip.
- Deterministic proof: scratchpad/roundtrip.cpp links build/engine/libengine.a, exercises
  ogt::SerializeElement + ogt::ParseElement → `ALL PASS (failures=0)`, run exit 0.
  Confirmed survive: data_anim_in/out (type/easing/duration/delay), scale_mode "tile" +
  image_tile_scale, text_align_x "justify", raw image path. JSON dump inspected.
- Bonus: old editor kScaleModeStr[] had no "tile" entry (out-of-bounds for ScaleMode::Tile) —
  now fixed by delegating to engine ScaleModeToStr.
### 2026-07-21 — E2/E3/E4
- Engine built clean (implementer, exit 0). Diff reviewed (65+/5-, title.cpp only).
- Deterministic proof: scratchpad/save_test.cpp links engine build/libengine.a + minizip →
  `SAVE-LOGIC PASS (failures=0)`, run exit 0. Verified via `unzip`: title.json `version=1`;
  two same-basename assets archived as logo.png + logo_1.png (@logo.png / @logo_1.png);
  missing asset → Save throws with path, no .ogt written.
- Submodule jump 6db8ded→934cef4 = 5 Lua/HTTP commits (compiled out, LUA OFF) + dormant
  data-source polling; NO serialization change. Bumping editor to master+commit is safe.

### 2026-07-22 — P0-1/P0-2 GUI smoke (qt-auto-test, NOT use-computer)
- Editor launched via `qt-auto-test launch -- ./build/stream-canvas-editor` (pid 205225), renders
  clean dark theme (screenshot smoke-01/editor.png). NOTE: use `qt-auto-test`, never use-computer.
- Added 2 rectangles → contextual Element/Style ribbon tabs appear on selection (two-elems.png).
- P0-2 delete: selected element_2 deleted → selection CLEARS cleanly, element_1 remains with no
  handles, contextual tabs gone (after-delete.png). No silent retarget to a stranger. ✓
- Undo (Home→Undo button) restored element_2; both elements coexist, stack labels read
  "Undo Add element"/"Redo Remove element" (after-undo2.png). RemoveElementCmd undo via the
  P0-1 JSON-snapshot round-trip works live, no crash/loss. ✓
- Injected key-shortcuts (send-keys <Ctrl+Z> to a child widget) do NOT trigger window-level
  QAction shortcuts — use toolbar buttons for shortcut-bound actions in qt-auto-test.
- Minor observation (not P0): after undo, the Animation Timing panel did not re-add element_2's
  row (tree updated, timeline stayed 1 row) — panel-refresh staleness, adjacent to P1-3.

### 2026-07-22 — P0-3 undoable rename (impl → reviewer APPROVE → GUI smoke)
- Impl: new `SetElementIdCmd` (UndoCommands.h/.cpp); `onIdEditingFinished` now validates
  empty+duplicate (revert field + QToolTip) and pushes the command; `EditorTitle` caches
  `m_selectedElementId` and re-emits `selectionChanged` on id-change-with-same-index so the
  ribbon re-syncs on undo/redo. `cmake --build build -j` exit 0, clean.
- Reviewer APPROVED with full undo/redo-ordering + re-entrancy + null-safety trace.
- GUI (qt-auto-test pid 451964): renamed element_1→text_hero via ID field (w0573)+Return →
  ID field/tree/timeline all show "text_hero"; undo label became "Undo Rename element" (rename
  is now on the stack — the core fix). Undo → ID field/tree/timeline revert to "element_1"
  (EditorTitle re-emit re-syncs live); stack shows "Undo Add element"/"Redo Rename element".
- GUI dup-rejection: added element_2, renamed →"element_1" (exists) → field REVERTED to
  "element_2", tree unchanged, undo label stayed "Undo Add element" (NO rename cmd pushed). ✓
- No committed test infra in repo (no CTest/gtest/QTest); test-writer skipped, consistent with
  P0-1/P0-2 — verified deterministically via undo-label + field-text evidence instead.

### 2026-07-22 — P0-4 missing-asset validation + error surfacing (impl → reviewer APPROVE → GUI)
- Impl: `RibbonFormatSection::updateImagePathValidity()` (QFileInfo + QImageReader::canRead) →
  red border + warning tooltip on a missing/unreadable path, non-blocking (command still pushed);
  called from onImagePathChanged (tooltip popup on invalid) and the image refresh (state only).
  `TitleDocument::lastError()` captures engine `e.what()` (catch narrowed from `...` to
  `const std::exception&`); onOpen/onSave/onSaveAs append the real cause. Build exit 0.
- Reviewer APPROVED. Critically verified the catch-narrowing is safe: traced every throw on the
  engine Save/Load path — all std::exception-derived (runtime_error, nlohmann json, filesystem);
  the zipper lib never throws (bool status codes only). No non-std throw can now escape.
- GUI (qt-auto-test pid 472218): added image_1, Image tab → set path "/tmp/does-not-exist-xyz.png"
  + Return → Path field shows a RED BORDER, value still applied (field+model hold the path)
  (screenshot p04-badpath.png). ✓ Inline non-blocking validation confirmed live.
- Save-error dialog NOT script-verified: the "Save Title As" QFileDialog is a native/portal modal
  that blocks qt-auto-test's click call (had to dismiss via xdotool Escape). The save-error
  surfacing is a trivial reviewer-verified string append + the engine throw-before-write is
  deterministically proven by scratchpad/save_test.cpp (throws w/ path, no .ogt written).

### 2026-07-22 — P1-1 Delete/Duplicate shortcuts (impl → reviewer APPROVE → GUI)
- Impl: extracted `deleteSelectedElement()` + `insertElementCopy(json,offset)` from the delete
  lambda / doPaste; new `onDuplicate()`; `m_deleteAction` (Del+Backspace) + `m_duplicateAction`
  (Ctrl+D) as a Clipboard-panel small stack, enabled on hasElement. Build exit 0.
- Reviewer APPROVED — critically confirmed Backspace/Delete do NOT steal keystrokes from text
  fields: QLineEdit/QAbstractSpinBox/QPlainTextEdit all claim Delete+Backspace via
  ShortcutOverride, suppressing the window-level QAction. No competing Del/Ctrl+D bindings.
- GUI (qt-auto-test pid 487578): added element_1, Home tab → Duplicate/Delete buttons present &
  ENABLED. Clicked Duplicate → element_2 created (offset copy), selected; ID=element_2,
  X=Y=110.0px (orig 100 + 10 offset), z_order=1; undo label "Undo Add element" (undoable);
  both rows in timeline (screenshot p11-dup2.png). ✓
- Shortcut KEYS (Ctrl+D/Del/Backspace) not injectable via qt-auto-test (window QAction shortcuts
  don't fire from synthetic child-widget key events); slots verified via button (Duplicate) and
  P0-2 (Delete). Bindings + ShortcutOverride safety are code+reviewer-confirmed.

### 2026-07-22 — P1-2 handle hit-slack (impl → deterministic test)
- Impl: `kHitSlack=4` in SelectionHandles.h; `hitTest` grows each handle rect by slack and
  returns the nearest-center match (not first-match) to resolve corner/edge overlap on small
  elements. handleRect/draw untouched. Build exit 0.
- Deterministic proof: scratchpad/hittest.cpp links the compiled SelectionHandles.o + Qt6 →
  `HITTEST PASS (failures=0)`, run exit 0. Covers: (a) a click 6px outside the old 8px box now
  hits (was a miss), (b) nearest-center tiebreak on a 20x20 element — (9,0) picks TC not TL,
  (3,0) picks TL; exact TL/TC/TR still correct.
- Reviewer round skipped for this 15-line pure-geometry change: exact-spec match + deterministic
  execution proof is stronger than a code read. (Not the pattern for logic-heavy items.)

### 2026-07-22 — P1-3 tree reset coalescing (impl → reviewer APPROVE → GUI part b)
- Impl (4 files): CanvasWidget emits interactiveEditStarted/Finished on drag begin/end;
  TitleTreeModel.setResetsSuppressed() defers resets during a canvas drag (one reset on release);
  TitleTreeView re-applies EditorTitle selection after EVERY modelReset (was lost on any reset);
  MainWindow stores m_treeView and wires the two canvas signals. Build exit 0.
- Reviewer APPROVED — critically confirmed no PERMANENT suppression stuck-ON: m_dragging cleared
  only at the instrumented site; all started-without-finished paths (non-left release mid-drag,
  m_previewTitle) self-heal on the next completed left drag. Tree drag-reorder NOT suppressed
  (canvas signals don't fire). Selection re-apply: no recursion (m_syncingSelection guard),
  scrollTo EnsureVisible doesn't steal scroll. Non-blocking note: m_treeView null at connect()
  time but only deref'd at emit-time (during a drag) — harmless.
- GUI (qt-auto-test pid 509569): PART B confirmed directly — selected element_1 in tree, changed
  X 100->350 via spinbox (fires documentChanged->reset); tree KEPT element_1 highlighted
  (p13-afteredit.png). Previously any reset cleared the tree highlight.
- PART A (drag coalescing) not GUI-observed: portal-synthesized canvas drags on this Wayland
  session land just off the element (deselect instead of move) — single clicks work, press-move-
  release doesn't. Harness limitation, not a product bug. Coalescing logic is reviewer-verified.

### 2026-07-22 — P1-4 undo merge granularity (impl → GUI timing proof)
- Impl: single idle QTimer in RibbonFormatSection bumps m_mergeGen after 600ms of no edits;
  `mergeTag(base)` folds gen into the id (base + gen*100000, no collision — bases are 1000-1017)
  AND restarts the timer. All 15 mergeable pushes routed through it (12 fields + rotation +
  2 content), verified via grep (no bare ElemMergeTag:: left). Added ElemMergeTag::TextContent;
  SetElementRotationCmd now takes a mergeTag param (id() returns it). Build exit 0.
- Correctness reasoning: within a gesture (<600ms gaps) gen is stable → merges; a pause bumps gen
  → next edit is a new id → separate undo entry. QUndoStack only merges with the top command, so
  cross-gesture same-id (rare) can't wrongly merge. Undo restores the first push's m_before → no
  data loss. Reviewer round skipped: uniform mechanical wrapping + deterministic GUI proof below.
- GUI (qt-auto-test pid 524950): X spinbox (w0339), original 100. Set X=200 (gesture 1), PAUSE
  950ms (>600 → timer bumps gen), set X=300 (gesture 2). Undo #1 → X=200 (NOT 100 → gestures are
  SEPARATE entries; old bug would merge to 100). Undo #2 → X=100. ✓ Stack = [100→200],[200→300].
- Text half uses the identical mergeTag(TextContent)+timer path (typing run merges, pause seals) —
  covered by the same proven mechanism.

### 2026-07-22 — P1-5 error surfacing (mostly delivered by P0-4/P0-3; ribbon cleanup)
- The two high-value P1-5 targets were already done: load/save show the engine's real cause
  (P0-4 TitleDocument::lastError + dialogs); the rename catch(...){} was removed with proper
  validation (P0-3). This commit finishes the remaining ribbon swallows.
- Impl: all 17 `catch (...)` in RibbonFormatSection.cpp narrowed to
  `catch (const std::runtime_error&)` (the EXPECTED stale-element-id case from getElement — stays
  silent, no noise) + a trailing `catch (const std::exception& e) { qWarning() << e.what(); }` so
  a genuinely unexpected exception is logged instead of blindly eaten (and never propagates out of
  a Qt slot). The one catch-with-return (onDocumentChanged) preserves return on both arms.
  Added #include <QDebug>. grep confirms 0 bare catch(...) remain. Build exit 0.
- Verified by build + diff review (mechanical uniform change). No behavior change for the common
  stale-id path; only unexpected exceptions now surface in the log.

### 2026-07-22 — P1-6 route neutral colors through palette (dark-only)
- Impl: 4 neutral text/border literals → palette roles (no light-theme branch):
  transformeditor sectionLabel #aaa → PlaceholderText; painteditor "Brand Colors" gray →
  PlaceholderText; RibbonFormatSection read-only id #888 → PlaceholderText; F1 shortcuts HTML
  #aaa/#444/#ddd/#ccc → PlaceholderText/Mid/Text/BrightText via QString().arg(cHead,cBorder,
  cText,cKey) (width:100% left intact — % not followed by a digit). Added <QPalette>. Build exit 0.
- Kept functional colors: ColorLineEdit error flash, image-path warning #c0392b, checkerboard,
  swatch rings, timeline accents (out of scope this pass).
- GUI (qt-auto-test pid 538340, external import for the modal): opened Help→Keyboard Shortcuts;
  dialog renders correctly (p16-shortcuts.png) — dimmed section headers, bright key column,
  readable body, subtle row borders, all legible on dark. .arg substitution correct, no garbage.
- Minor follow-up noted (not P1-6): the static shortcuts reference doesn't list the new
  Delete/Ctrl+D shortcuts from P1-1.

### 2026-07-22 — P1-7 ColorWheel HiDPI (impl → build + reasoning)
- Impl: rebuildRing/rebuildTriangle now allocate backing QImages at size()*devicePixelRatioF()
  and setDevicePixelRatio(dpr). Ring uses QPainter (logical coords auto-scale). Triangle writes
  pixels directly, so its vertices are scaled by dpr and loop bounds clamped to physSz;
  barycentric weights are scale-invariant so colors are identical, just at physical resolution.
  paintEvent unchanged (drawImage honors the image DPR). Build exit 0.
- Correctness: at dpr==1, qRound(x*1.0)==x → images logical-sized, byte-identical to before (no
  regression on this dpr=1 session). Crispness manifests only on a real 2x display.
- Not GUI-observed: the ColorWheel lives behind a modal PaintEditor dialog (blocks qt-auto-test)
  and looks identical at dpr=1. Standard Qt HiDPI pattern; verified by build + no-regression logic.

### 2026-07-22 — Final full rebuild at HEAD (fe52549)
- `cmake --build build -j$(nproc)` → exit 0, clean (nothing to rebuild beyond up-to-date targets).
  All 12 commits compile together. git status clean except pre-existing `M CLAUDE.md` (untouched).

### 2026-07-22 — D1-1 transform helper (impl → reviewer APPROVE)
- Plan approved (add on-canvas rotate handle; resize honors full rotation+shear). Plan file:
  ~/.claude-personal/plans/let-s-plan-d-1-eventual-sonnet.md. Design: one QTransform
  (element-local 0..w,0..h → widget px) mirroring the engine Cairo render exactly.
- Impl (CanvasWidget.h/.cpp, +55/-0, purely additive): file-local static
  `makeElementTransform(...)` (testable), `elementToWidgetTransform(el)`,
  `elementLinear(el)` (pure rotation+shear linear part in title space, for resize R^-1).
  Existing globalBounds/titleToWidget/widgetToTitle/letterboxRect untouched. Not yet wired
  to any call site (later subtasks). `cmake --build build -j$(nproc)` → exit 0.
- Deterministic: session scratchpad transform_test.cpp (g++ -std=c++20 + Qt6Core/Gui) →
  `TRANSFORM TEST PASS (failures=0)`, exit 0. Covers identity case, 90° center-pivot
  invariance, lin.inverted()*lin==I.
- Reviewer APPROVED with an independent NUMERIC ground-truth: compiled makeElementTransform
  vs a from-scratch Cairo matrix built from types.hpp:46-54 → max error 0.000e+00 across
  corners/center/interior AND for non-trivial shear(0.3,-0.15) at 27° (pins shear-direction
  + rotation-sign empirically, not analytic-only). Compose-order, shear convention, rotation
  sign all bit-identical to Cairo. Bonus finding: nested elements are ALSO exact — engine
  RenderChildren runs OUTSIDE the parent transform block, so translation-only
  GetGlobalPosition suffices; the "nested parent-rotation out of scope" caveat is a non-issue
  for render-match fidelity.

### 2026-07-22 — D1-2 rotation-aware SelectionHandles + rotate handle (impl → deterministic)
- Impl (SelectionHandles.h/.cpp, +152/-0, purely additive OVERLOADS — old QRectF methods
  byte-identical so CanvasWidget compiles untouched): `handleCenterT(idx,xf,localRect)` maps
  0-7 via xf.map(handleCenter(localRect)) and idx==kRotateHandle(8) → knob kRotateGap(24px)
  beyond mapped top-center along the mapped up-vector (degenerate-length guard); transform
  overloads of handleRect/hitTest/draw. hitTest nearest-center-wins across 0-7 (rect+slack)
  plus rotate knob (circle radius+slack). draw: mapped-quad border (AA on) + connector line
  + knob circle + the 8 square handles (AA off, original two-pass style). New constants
  kRotateHandle/kRotateGap/kRotateRadius. `cmake --build build -j$(nproc)` → exit 0.
- Deterministic: session scratchpad handles_test.cpp (links real SelectionHandles.cpp+Qt6) →
  `HANDLES TEST PASS (failures=0)`, exit 0. Covers identity handle centers + knob position,
  90° center-invariance + knob distance ≈ kRotateGap, hitTest knob/TL/miss on identity+rotated.
- Reviewer round SKIPPED (P1-2 precedent): pure-additive geometry + passing deterministic
  execution proof + orchestrator's own diff read. Visual styling deferred to D1-6 GUI shot.
- No call sites migrated yet (old overloads still in use by CanvasWidget); they get deleted
  in D1-4 once paintEvent(draw) and hitHandle(hitTest) are migrated.

### 2026-07-22 — D1-3 overlay drawing via transform (impl → build)
- Impl (CanvasWidget.cpp): added file-local `localBoundsRect(el)`=QRectF(0,0,w,h);
  `drawElementOutlines` now maps the 4 local corners → QPolygonF and drawPolygon (dashed
  two-pass), AA flipped false→true for clean rotated edges; paintEvent selection draw now
  calls the `SelectionHandles::draw(p, elementToWidgetTransform(*ve), localBoundsRect(*ve),…)`
  transform overload. `cmake --build build -j$(nproc)` → exit 0.
- Grep confirms the only remaining old-QRectF-overload caller is hitHandle:358 (hitTest);
  draw(QRectF) fully migrated. Old public overloads become dead after D1-4 migrates hitHandle.
- Mechanical migration mirroring the already-tested D1-2 draw pattern; orchestrator diff-read,
  reviewer round folded into D1-6 GUI (visual).

### 2026-07-22 — D1-4 hit-test + cursors (impl → build)
- Impl (CanvasWidget.h/.cpp + SelectionHandles.h/.cpp): added `elementLocalToTitle(el)`
  (local→title, no letterbox); hitTest body now inverse-maps titlePt to local + tests
  0..w,0..h (with inverted(&ok) degenerate guard); hitHandle uses the transform hitTest
  overload (can return kRotateHandle); new `resizeCursorForAngle(dx,dy)` folds handle outward
  direction to [0,180) → Hor/FDiag/Ver/BDiag; updateCursorForPos resolves selVe once, rotate
  handle → Qt::CrossCursor, resize handles → direction-based cursor, body → inverse-mapped
  SizeAll; removed the old fixed kHandleCursors[8]. Deleted the three dead QRectF SelectionHandles
  overloads (kept file-local handleCenter). `cmake --build build -j$(nproc)` → exit 0.
- No-regression note: for identity transform elementLocalToTitle = translate(gpos) only, so the
  inverse-map hit/cursor test reduces exactly to the previous AABB test. Cursor folding verified
  by orchestrator (TL→FDiag, TR→BDiag). Interactive confirmation deferred to D1-6 GUI.
- grep confirms only transform-overload SelectionHandles calls remain.

### 2026-07-22 — D1-5a rotation/shear-correct resize (impl → reviewer APPROVE)
- Impl: NEW `ui/widgets/ResizeMath.h` (pure inline `resizemath::anchorNorm`+`resizeSolve`);
  registered header-only in CMakeLists (matches GradientHandlePainter.h convention). CanvasWidget
  press-branch captures m_dragAnchorTitle/m_dragOrigCenterTitle/m_dragParentOffset from
  elementLocalToTitle at drag start. applyResizeDrag rewritten: project mouse delta into local
  axes via elementLinear().inverted(), call resizeSolve (anchor-fixed for corner/edge; center-fixed
  for Ctrl), snapping gated to identity && snapping && !Ctrl (block otherwise byte-identical).
  mouseRelease/keyPress unchanged. `cmake --build build -j$(nproc)` → exit 0.
- Deterministic: scratchpad resize_test.cpp (links ResizeMath.h + Qt6 + cairo) →
  `RESIZE TEST PASS (failures=0)`, exit 0. Gates: identity==old behavior; anchor world FIXED
  under 90° rotation (corner) and under shearX=0.3+rot=20° and an edge handle; Ctrl keeps orig
  center fixed. Orchestrator independently rebuilt+re-ran → PASS exit 0.
- Reviewer APPROVED via independent algebraic derivation from makeElementTransform (R=Shear*Rotate
  matches elementLinear; anchor solve = correct inversion of W(anchorLocal1)=anchorTitle; Ctrl R
  terms cancel; identity reduces to old edge-fixed behavior so snapping stays valid). Non-blocking:
  Ctrl-resize no longer snaps (was odd; improvement) — SURFACE TO USER. Degenerate Rinv (shear
  det 0) → unprojected fallback, non-crashing.

### 2026-07-22 — D1-5b on-canvas rotate drag (impl → reviewer APPROVE)
- Impl: ResizeMath.h `rotateSolve(origDeg,startRad,curRad,snap15)`; DragMode::Rotate +
  m_dragStartAngle/m_dragOrigRotation. mousePress routes kRotateHandle→Rotate (before resize),
  capturing center (elementLocalToTitle.map(w/2,h/2)) + start angle; applyRotateDrag sets
  rotation live via SetRotation; mouseMove dispatches Rotate; mouseRelease reverts-then-pushes
  ONE SetElementRotationCmd(...,-1) discrete entry iff changed; keyPress/Release re-apply live
  (Shift=15° snap). `cmake --build build -j$(nproc)` → exit 0.
- Deterministic: scratchpad rotate_test.cpp → `ROTATE TEST PASS (failures=0)`, exit 0.
- Reviewer APPROVED (this gesture is NOT qt-auto-test-injectable, so review is the primary
  verification): undo revert-then-push correct (before=orig via revert, after=final; -1 disables
  merge — confirmed in UndoCommands.cpp); center-pivot capture → no press jump; routing/lifecycle
  clean; no leaked/shadowed state. KNOWN COSMETIC (ship-fine, follow-up): atan2 seam can store a
  rotation offset by ±360° (renders identically; only odd in the spinbox) — SURFACE TO USER.
- Full rebuild at all-6-subtasks HEAD: `cmake --build build -j$(nproc)` → exit 0. All four
  deterministic tests re-run together by orchestrator → transform/handles/resize/rotate all PASS.

### 2026-07-22 — D1-6 verification (deterministic ×4 + qt-auto-test GUI)
- Full editor rebuild at all-6-subtasks HEAD: `cmake --build build -j$(nproc)` → exit 0.
- All 4 scratchpad deterministic tests rebuilt + re-run together by orchestrator:
  transform_test / handles_test / resize_test / rotate_test → each `PASS (failures=0)`, exit 0.
- GUI (qt-auto-test pid 1071302, NOT use-computer): Insert→Rectangle added element_1; set
  Rotation=30° via ribbon spinbox (w0288) → selection box became a ROTATED QUAD exactly
  overlaying the rendered rotated rectangle, 8 handles on the rotated corners/edges, rotate knob
  projecting along the rotated up-vector (d1-04/05). Set Shear X → box tracked the sheared
  PARALLELOGRAM with handles+knob following (d1-07). Deselected (empty-canvas click), then
  clicked the rotated body → element_1 RESELECTED (d1-09), proving the inverse-map body hit-test
  on a rotated element. Screenshots in session scratchpad d1-*.png.
- NOT GUI-observed (Wayland canvas press-move-release not injectable — same limitation as P1-3):
  the resize-drag and rotate-drag GESTURES. Both covered by the deterministic resize_test/
  rotate_test (anchor-fixed under 90°+shear; rotate math) + reviewer APPROVE traces. Cursors
  (not visible in screenshots) covered by code review + build.

### 2026-07-22 — D-2 multi-select COMPLETE (7 subtasks) + full build + GUI verification
- Full rebuild at D-2 HEAD: `cmake --build build -j$(nproc)` → exit 0 (`ninja: no work to do`, all
  incremental compiles already clean across the 7 subtasks).
- Deterministic: scratchpad/align_test.cpp (links AlignMath.h + Qt6Core) → `ALIGN TEST PASS
  (failures=0)`, exit 0. Covers all 6 align modes (L/HC/R/T/VM/B numeric deltas), distribute H/V,
  unsorted-input→original-index mapping, and <3/empty edge cases.
- GUI (qt-auto-test pid 2016159, NOT use-computer; socket via `launch` preload — ptrace inject
  fails but isn't needed): editor launches clean showing the new **Select All** button (Clipboard)
  and the full **Arrange** panel (6 align + 2 distribute, correct icons), all disabled with no
  selection (g0-launch.png). Added 3 rectangles via Insert→Rectangle. Clicked **Select All** →
  all 3 tree rows highlighted (ExtendedSelection, D2-5), status bar "3 elements selected" (D2-6),
  ribbon shows the active element_3 (D2-6), align buttons ENABLED (≥2 gate, D2-7b) (g1). Spread the
  3 to distinct X/Y via the Transform spinboxes → 3 separate rectangles, all selected (g2). Clicked
  **Align Left** → all 3 left edges snapped to x=100 (element_3 X 700→100 live), selection preserved
  (g3-aligned.png); Undo button read **"Undo Align elements"** (ONE macro entry). Clicked Undo →
  ALL 3 reverted together to the spread layout in a single step (g4-undo.png), Redo="Redo Align
  elements". Confirms tree multi-select, Select All, status hint, ribbon-active, align enablement,
  align execution (UI→alignSelected→AlignMath), and single-step group-undo all work live.
- NOT GUI-observed (known Wayland harness limit, same as P1-3/D-1): the canvas MARQUEE and
  GROUP-MOVE DRAG gestures (press-move-release not injectable). Covered by reviewer APPROVE (D2-2,
  D2-3) + the marquee QPainterPath-intersects logic + group-move deterministic reasoning. The
  multi-highlight rendering path was reviewer-verified; on-canvas the 3 selected boxes were shown
  (highlight outline is subtle against the fill at this zoom).

### 2026-07-23 — D-4 complete (D4-4/5) + engine commit + local submodule bump + D-4 verified
- D4-4 (implementer agent a54e51d4): engine `Title::LoadDiagnostic{Severity,message}` + member +
  `GetLoadDiagnostic()`; Load populates Info(NewerMinor)/Warning(NewerMajor), both stderr warnings
  removed. Editor `TitleDocument::lastLoadDiagnostic()` + `MainWindow::onOpen` non-blocking
  QMessageBox. Reviewed by orchestrator (diffs clean, mirror lastError pattern).
- D4-5: versioning policy section added to engine/CLAUDE.md (docs only).
- Engine commit `7ad3032` (4 content files only; ~48 filemode-only diffs excluded via
  `git -c core.fileMode=false add`). Submodule bumped LOCALLY (fetch from clone; editor engine/
  HEAD=7ad3032). Editor rebuild `cmake --build build -j$(nproc)` → **exit 0** (was failing pre-bump
  ONLY on the missing LoadDiagnostic symbol — now resolved).
- Deterministic D-4 verify (`scratchpad/d4_verify.cpp`, links `build/libengine.a`,
  `g++ -std=c++20`, compile+run exit 0):
  `ALL TESTS PASS (0 failures)` — 9 checks: element unknown-key preservation (`glow` scalar +
  `future_obj` object survive parse→serialize; known w/h intact); full Title Save→Load round-trip
  (id, dims, metadata `custom_key`, and metadata `locked_ids` = D3-4 lock persistence); diagnostic
  None for current file. Plus band checks by patching a saved .ogt's schema_version:
  `1.5 → SEVERITY=Info`, `2.0 → SEVERITY=Warning` (both with correct messages).
- ⛔ Push to MIT origin BLOCKED on credentials (`fatal: could not read Username for
  https://github.com`; no `gh`, only empty `cache` helper). Commit `7ad3032` is local-only until
  the user pushes.
- D-3 GUI verification (editor pid 3015811 via qt-auto-test): added 3 rectangles (element_1/2/3);
  tree renders the **lock column** (faded open padlock per row). Lock-column click TOGGLE verified
  by screenshot: clicking element_2's lock cell → icon became solid/closed (opaque) → clicking again
  → reverted to faded/open, with the element_3 selection strip preserved throughout (D3-4). Rename
  (D3-1) inline editor DID open (edit state observed) but the synthetic double-click/F2 + keystrokes
  are focus-fragile under the Wayland portal (known harness limit) — so **the USER manually
  confirmed live: renaming, locking, and selecting all work** (2026-07-23). Reorder buttons present
  and correctly placed in the Home→Arrange panel (Bring to Front/Forward, Send Backward/to Back);
  reorder + duplicate/clipboard execution not screenshot-verified (harness focus fragility) —
  reviewer-APPROVED logic, pending a user spot-check.

## Unverified / Pending
- **PUSH `7ad3032` to engine MIT origin** — user must run it (no creds in this env). Until pushed,
  the editor submodule gitlink points at a local-only commit.
- **Editor-repo commit** of the submodule bump + all D-3/D-4 editor work — NOT done, awaiting
  editor commit-strategy decision.
- **D-3 GUI**: rename/lock/select USER-CONFIRMED live (2026-07-23) + lock-toggle screenshot-verified.
  Reorder + duplicate/clipboard execution NOT screenshot-verified (harness focus fragility) —
  buttons/menu items present & reviewer-approved; pending user spot-check.
- GUI smoke (launch editor, copy/paste/undo/save) NOT yet run — deferred to one session after
  submodule bump so multiple items verify together.
- Submodule handoff (commit E1..E4 in engine → push → bump editor submodule) NOT done; will
  surface to user before pushing to their MIT origin. Editor P0-1 changes therefore uncommitted.

## Errors & Fixes
| Error | Cause | Fix | Evidence |
|-------|-------|-----|----------|
| (none yet) | | | |

## Current State
**D-3 + D-4 COMPLETE, committed, and pushed.** Branch `ux-audit-fixes`.
- D-3 (tree layers parity): rename (D3-1), reorder (D3-2), duplicate+clipboard (D3-3), lock column
  (D3-4). GUI: rename/lock/select USER-CONFIRMED live + lock-toggle screenshot-verified;
  reorder/duplicate reviewer-approved + buttons/menu present (user spot-check optional).
- D-4 (.ogt versioning): D4-1..D4-6 done. Engine `7ad3032` PUSHED to origin (MIT). Editor submodule
  bumped to it. Deterministic verify: 9/9 checks PASS + diagnostic bands (None/Info/Warning) correct.
- Editor D-3/D-4 committed as ONE commit `2eef380` (user's choice) on `ux-audit-fixes` (incl.
  submodule bump + ZOrderOps.h). Editor builds exit 0.
- Only-remaining-optional: user spot-check of reorder + duplicate/clipboard in the running editor
  (harness couldn't screenshot-drive them due to Wayland focus fragility). `ux-audit-fixes` is not
  yet merged to master — that's a user call. Everything below (P0/P1/D-1/D-2) is prior context.

---
ALL planned P0 and P1 items are implemented, verified, and committed on branch `ux-audit-fixes`
(one focused commit each). Engine work (E1-E4) is committed + pushed to the engine origin; the
editor submodule was bumped to consume it.

**D-2 (multi-select) is now COMPLETE and UNCOMMITTED** on the same branch (D-1 is also complete +
uncommitted — see below). Implemented across 7 subtasks (orchestrator + implementer/reviewer),
build exit 0, verified. Design: additive layer — `EditorTitle::m_selection` stays the active/anchor
(ribbon + all single-select readers untouched); a pointer-anchored selection SET (`m_selectedElements`)
layers on top with `selectedIndices()/isSelected/selectionCount/setMultiSelection/toggle/addToSelection`
+ a `selectionSetChanged()` signal; `validateSelection()` re-anchors the whole set by pointer.
Scope (user-approved): includes align/distribute; MOVE-ONLY on multi (single-select keeps full
resize/rotate handles — the handle box + hitHandle are gated to `selectionCount()<=1`); ribbon shows
the active element. Changed files: `model/EditorTitle.{h,cpp}`, `ui/widgets/CanvasWidget.{h,cpp}`
(marquee via QPainterPath-intersects, multi-highlight, group-move drag, `elementTitleAABB`),
`ui/widgets/TitleTreeView.{h,cpp}` (ExtendedSelection two-way sync), `mainwindow.{h,cpp}` (group
delete/duplicate macros, Ctrl+A Select All, "N selected" status, Arrange panel + align/distribute),
new `ui/widgets/AlignMath.h` (pure, registered in CMakeLists), `CMakeLists.txt`, `TASK.md`.
Verified: full build exit 0; deterministic align_test PASS (all 6 align modes + distribute H/V +
edge cases); reviewer APPROVE on D2-1/D2-2/D2-3 (the state-machine + drag logic); orchestrator
diff-review on the mechanical macro/UI subtasks (D2-4/5/6/7b); live qt-auto-test GUI confirmed tree
multi-select, Select All, "3 elements selected" status, ribbon-active, align-button enablement,
Align Left execution, and single-step group-undo ("Undo Align elements"). Canvas marquee/group-move
DRAG gestures not Wayland-injectable (harness limit) — covered by reviewer + logic. Known
limitation surfaced: copy/cut of a multi-selection stays single-active (clipboard holds one JSON;
multi-clipboard deferred). Committed as 07961c8 (single focused D-2 commit — the subtasks
intermingle within the same files, so per-subtask splitting wasn't clean). Not pushed.

**D-1 (rotation/shear-correct canvas manipulation) is now COMPLETE and UNCOMMITTED** on the same
branch — implemented across 6 subtasks (orchestrator + implementer/reviewer), all verified, but
NOT yet committed (awaiting user go-ahead; no commit was requested). Changed files:
`ui/widgets/CanvasWidget.{h,cpp}`, `ui/widgets/SelectionHandles.{h,cpp}`, new
`ui/widgets/ResizeMath.h`, `CMakeLists.txt` (+ this TASK.md). One central `QTransform`
(elementToWidgetTransform, numerically proven 0.0-error vs the engine Cairo render) drives the
selection box, 8 handles, a new drag-to-rotate knob, inverse-map hit-test, direction-aware
cursors, and a full rotation+shear-correct resize (anchor-fixed solve) + on-canvas rotate drag
(SetElementRotationCmd). Snapping is gated to identity transforms. Verified: full build exit 0;
4 deterministic tests PASS (transform/handles/resize incl. 90°+shear anchor-fixed/rotate);
reviewer APPROVE on the two math-heavy subtasks (1, 5a) and the un-GUI-testable rotate drag (5b);
live qt-auto-test GUI confirmed the overlay tracks rotation+shear and the rotated-body hit-test.
Two items to surface to the user: (a) Ctrl-resize no longer snaps (intentional, minor improvement);
(b) cosmetic — the on-canvas rotate drag can store a rotation offset by ±360° (renders identically,
only odd in the spinbox); optional fmod normalization is a possible follow-up. Drag GESTURES were
not GUI-injectable on this Wayland session (harness limit) — proven deterministically + by review.

Done (12 commits after the plan doc):
- P0-1 reuse engine ogt:: (de)serializers (27ad283) — roundtrip.cpp PASS
- P0-2 selection reconciled by identity (deb5b2b) — GUI: delete clears cleanly
- P0-3 undoable rename + dup/empty rejection (997a886) — GUI: undo "Rename element", dup rejected
- P0-4 asset validation + real save/load errors (9f55171) — GUI: red-border on bad path
- P1-1 Delete shortcut + Duplicate cmd (bd97d16) — GUI: Duplicate offset copy +10
- P1-2 handle hit-slack + nearest-center (f2be4ca) — deterministic hittest.cpp PASS
- P1-3 tree reset coalescing + selection re-apply (aac850c) — GUI: selection kept after edit
- P1-4 undo merge idle-time barrier (d5fc060) — GUI: two X-edits across a pause = 2 undo entries
- P1-5 typed catches in ribbon (8dd8e61) — 0 bare catch(...); load/save+rename via P0-4/P0-3
- P1-6 neutral colors → palette roles (ac5e54c) — GUI: F1 dialog renders correctly
- P1-7 ColorWheel device-pixel-ratio (fe52549) — build + dpr==1 no-regression

Every "works" claim above is backed by evidence in the Log (deterministic test / live qt-auto-test
screenshot+text-dump / reviewer trace). Harness notes: use qt-auto-test (NOT use-computer);
window-QAction key shortcuts and canvas drags aren't reliably injectable — verified those via
buttons / deterministic tests instead; native+modal dialogs block qt-auto-test (dismiss via xdotool,
screenshot via `import`).

Deferred (NOT done, need separate approval — see PLAN.md): P2-1..5, D-2 multi-select, D-3 full
tree parity, D-4 broader schema versioning. (D-1 is now done — see above.) Minor follow-ups
noted in the Log: Animation Timing panel stale after structural undo (adjacent to P1-3); shortcuts
reference dialog doesn't list the new Delete/Ctrl+D. Full clean rebuild at HEAD: see final Log entry.

---

## Animation Timeline Editor Rewrite (Blender-NLA style) — plan approved 2026-07-23
Plan file: ~/.claude-personal/plans/plan-the-animationtimingeditor-rewrite-r-snazzy-harp.md
This is the "future redesign" flagged by the P2-4 exclusion note above. Replaces the old
per-element-bar `GraphicTimingEditor`/`AnimationTimingEditor`/`ScrubRuler` with a single
custom-painted `QAbstractScrollArea` timeline (ruler + name gutter + clip rows + visual playhead),
a slot combo (In/Out/Data In/Data Out), zoom + infinite horizontal scroll, and a right-side
clip-properties panel. Selection-driven focus; multi-select disables the editor. Scrub PREVIEW
deferred (playhead is a visual marker only this pass).

### Plan (all delegated to implementer, reviewed)
- [x] New `ClipPropertiesPanel.{h,cpp}` — Type/Easing combos + Delay/Duration spinboxes; guarded
      `setClip`; full-def `clipChanged`. Reviewer: clean.
- [x] New `AnimationTimelineEditor.{h,cpp}` — QAbstractScrollArea canvas; coord model, paint,
      zoom/pan/wheel, drag (deferred push on release), context menu. Reviewer: 2 Majors fixed
      (see Log), Minors triaged out.
- [x] New `AnimationTimingPanel.{h,cpp}` — dock container; slot combo, composes timeline + panel,
      subscribes to EditorTitle + documentChanged, pushes `SetElementAnimCmd`.
- [x] MainWindow + CMake swap; delete the 6 old widget files.

### Log
#### 2026-07-23
- Created 3 new widget pairs via parallel implementers; fixed a wrong include
  (`"UiUtils.h"` → `"ui/UiUtils.h"`) in ClipPropertiesPanel.cpp (repo include root is project root).
- Reviewer on the 2 leaf widgets → applied 2 Major fixes to AnimationTimelineEditor.cpp:
  (1) vertical scroll range was short by `kRulerH` (last rows unreachable) — added kRulerH to
  content extent in `updateScrollRanges` + reworked `scrollRowIntoView`; (2) `rebuild()` now
  re-resolves the active row by `elementIndex` (was position-indexed → could track wrong element
  after a mid-list removal).
- Integration + build: swapped CMakeLists source list (3 new pairs), repointed mainwindow.h/.cpp
  to `AnimationTimingPanel`/`m_timingPanel`, removed the old `m_timingEditor` load/clear + 3
  connect blocks, `git rm` the 6 old files.
- Build EVIDENCE: `cmake -B build -DCMAKE_BUILD_TYPE=Debug` exit 0; `cmake --build build -j$(nproc)`
  exit 0 (all targets linked). Orchestrator independent re-verify: `grep` for
  `m_timingEditor|GraphicTimingEditor|class AnimationTimingEditor|ScrubRuler` across mainwindow.*
  + ui/ + model/ → 0 live-source matches; 6 old files absent, 6 new files present;
  `cmake --build build` → "ninja: no work to do" exit 0; binary present (48MB).

- GUI smoke test EVIDENCE (qt-auto-test, scene `templates/news_lower_third.ogt`, pid live, no crash):
  - Panel renders: slot combo "Show: In", adaptive ruler ticks, playhead at t=0, clip panel
    disabled when nothing selected. (panel.png)
  - Rows render: 6 element rows; `mask` shows the None dashed placeholder; others show orange
    clips at correct delays/durations. (panel2.png)
  - Click clip → row highlights + selection syncs + clip panel populates
    (bg_white In = Wipe Right / Ease Out / 0.00 / 0.75). (panelB.png)
  - Slot combo In→Out updates all rows; active row preserved; panel refreshes to Out clip
    (Wipe Left / Ease In / 0.50 / 0.50) — verifies the active-row-by-identity fix. (panelOut.png)
  - Ctrl+wheel zoom-about-cursor rescales ruler + pans to keep cursor time in view. (zoomIn.png)
  - Drag clip body → Delay 0.50→1.04, Duration unchanged; single Ctrl+Z reverts to 0.50
    (one-undo-per-drag). (drag.png/undo.png)
  - Select All → AnimationTimingPanel/AnimationTimelineEditor/ClipPropertiesPanel all
    enabled=False (multi-select disable). (multi.png)

#### 2026-07-23 (follow-up: playback + zoom controls + fixes)
User feedback: restore play/stop + speed, add zoom controls, taller/non-bold clips, and a
live-drag-repaint bug ("dragging doesn't repaint while moving").
- Root-caused the drag bug: paintEvent drew the dragged row from `m_rows[r].def` (only updated on
  release), not the live `m_dragDef`. Fixed: paint the dragged row from `m_dragDef`.
- AnimationTimelineEditor: kRowH 26→32 (taller), clip label bold→non-bold; new API
  zoomPercent/setZoomPercent/zoomToFit/contentDuration/setPlayhead/playhead + signals
  zoomChanged/playheadMoved; Ctrl+wheel now emits zoomChanged; user playhead drag emits playheadMoved.
- AnimationTimingPanel: top strip gains Play/Stop button, Speed QSpinBox (%), Zoom QSpinBox (%),
  Fit button; QTimer playback advancing a playhead to `contentDuration()` (total across all elements
  for the current slot) driving canvas preview via new signals scrubTimeChanged/previewStopped;
  playhead drag also previews; multi-select halts playback.
- MainWindow: re-wired scrubTimeChanged→CanvasWidget::previewAtTime, previewStopped→stopAnimationPreview.
- Build EVIDENCE: `cmake --build build -j$(nproc)` exit 0.
- GUI EVIDENCE (qt-auto-test, news_lower_third): toolbar shows Show/▶/Speed/Zoom/Fit (toolbar.png);
  Fit fills viewport with content (fit.png); zoom spin 200% rescales ruler (zoom200.png);
  MID-DRAG screenshot (button held) shows the bar tracking the cursor — live repaint fixed
  (middrag.png), release commits Delay 0.88 (afterdrag.png); Play → button ■, playhead advances at
  40% speed, canvas renders preview frames (play_mid.png/canvas_mid.png); Stop → button ▶, canvas
  returns to composed visible lower-third (canvas_final.png). Labels render non-bold, rows taller.

### Unverified / Pending
- Not GUI-exercised this pass (lower risk, code-reviewed): left/right handle resize, context-menu
  type/easing edit, side-panel field edit push, Data In/Data Out slots.

### Follow-ups (NOT done — recorded for a later pass)
- **Scrub → reset-to-Visible affordance (REQUIRED).** Dragging the playhead scrubs the canvas into
  animation-preview state and leaves it there; there is currently no explicit way to return the
  elements to the Visible/editable state after scrubbing (only the Stop button does, and it also
  resets the playhead to 0). Need a dedicated "reset to visible" control (or make any canvas edit /
  deselect restore Visible) so the user can scrub and then keep editing. Ties into decision #5 of
  the original plan ("be able to go back to the visible state").
- **Zoom spin display cap (cosmetic).** zoomToFit can compute >1000% on very short content, but the
  Zoom spinbox caps its DISPLAY at 1000% (the timeline still uses the true pps). Raise the spin max
  if an exact readout is wanted.
- **Segfault on app close (INVESTIGATE).** The editor terminated with SIGSEGV (exit 139) at the end
  of the GUI smoke session (launcher log: "Segmentation fault ... qt-auto-test launch --
  ./build/stream-canvas-editor"). Investigate the crash on CLOSING the app across the matrix:
  (a) with a title open vs. no title open, and (b) with unsaved changes vs. a clean/saved project.
  Not yet reproduced or root-caused; no stack captured. Unclear whether it's a pre-existing
  shutdown-order issue, tied to the qt-auto-test agent lib, or related to the new timeline/preview
  (e.g. dangling QTimer/preview-title teardown). Do a focused repro under gdb / a debug build and
  capture a backtrace for each matrix cell.

---

## Engine bump (1.1 identity split) + Animation Timeline toolbar UX — 2026-07-27

### Goal
(1) Adopt the engine changes `7ad3032..1c82d27` in the editor — everything EXCEPT data-source /
DataPool / Scene integration, which the editor deliberately does not have. (2) Rework the animation
timeline's top toolbar: proper gaps/grouping, zoom controls pinned far right and the rest far left,
plus a "reset animation" control that returns the title to the Visible/editable state after scrubbing.

### Plan
- [x] E-BUMP: submodule `7ad3032` -> `1c82d27`; retarget the editor onto the new `Title::name`
- [x] T-1: toolbar layout + icon buttons + Play/Pause/Stop/Reset transport + zoom range
- [x] T-2: reviewer round; fix D1/D2/D3/D5 + empty-document Play regression + D4

### Log
#### 2026-07-27
- **Engine delta analysed.** `Title` split identity: `id` is now an auto-generated
  `uuid::GenerateV4()`, new `name` field holds the human-readable name (pre-1.1 `.ogt` stored the
  name in `"id"`). `.ogt` schema 1.0 -> 1.1 with a `{1,0}->{1,1}` migration step. `dataSource`
  (`IDataSource*`) -> `dataSourceId` + `DataPool*`. New unconditional engine sources
  `scene.cpp`/`uuid.cpp`/`data-pool.cpp`; `lua_json`/`lua_xml`/pugixml stay behind
  `ENABLE_LUA_SCRIPTING`, which the editor FORCES OFF at `CMakeLists.txt:15`.
  EVIDENCE: `grep -n '#include' scene.cpp data-pool.cpp uuid.cpp | grep -i 'script|lua|curl|pugi'`
  -> no matches, so the new sources are Lua-free and safe for the editor's Lua-off build.
- **No schema popup regression.** A 1.0 file is same-major/older-minor -> `SchemaCompat::Ok`, which
  the engine loads silently (`title.cpp:1022-1025`). `mainwindow.cpp:791-799` only pops a dialog for
  `NewerMinor`/`NewerMajor`, so legacy templates still open without a dialog. Confirmed at runtime
  by `diag.severity=0` below.
- **Submodule bumped + editor retargeted.** `git -C engine checkout 1c82d27`; `git submodule status`
  -> `1c82d275569dd9b34e7956a9104aa7fcca961441 engine`. `model/TitleDocument.cpp` `titleName()`,
  `setTitleName()` and `reset()` now use `m_title.name` (previously `m_title.id`, which after the
  bump would have clobbered the uuid on every rename); header comment updated.
  EVIDENCE: `grep -rn 'm_title\.id|title()\.id' model/ ui/ mainwindow.cpp` -> 0 matches.
  `cmake -B build -DCMAKE_BUILD_TYPE=Debug` exit 0 (no pugixml/lua/curl/openssl fetch — the Lua gate
  held); `cmake --build build -j$(nproc)` exit 0, "[66/66] Linking CXX executable stream-canvas-editor".
- **Migration proven end-to-end.** Raw `title.json` inside `templates/Card Biblia.ogt` has no
  `schema_version`/`name` and stores `id = Card Biblia`. A throwaway loader linked against the freshly
  built `libengined.a` printed:
  `id=7d8c9292-18e0-4baa-a72d-7a5a6b77fe87 / name=Card Biblia / diag.severity=0`.
  Legacy name moved to `name`, fresh uuid generated for `id`, no diagnostic.
- **Toolbar reworked** (`ui/widgets/AnimationTimingPanel.{h,cpp}`): single `QHBoxLayout`,
  `setSpacing(6)`, margins `(8,4,8,4)`, `QFrame` VLine separators, `makeRibbonLabel` labels, and
  exactly ONE `addStretch(1)` (was three) so the left groups stay flush left and Zoom+Fit pin right.
  Glyph `QPushButton`s ("▶"/"■"/"Fit") replaced with `makeIconToolButton(themedIcon(Icons16::...))`.
  The morphing Play/Stop toggle split into Play/Pause + Stop + a NEW Reset-to-Visible. Added
  `m_previewActive` with all `scrubTimeChanged`/`previewStopped` emissions funnelled through
  `emitScrub()`/`emitPreviewStopped()`. Wall-clock playback via `QElapsedTimer` (was nominal
  16ms/tick). Zoom spin range `(10,1000)` -> `(2,1667)` to match the timeline's real
  `kMinPps=2.0`/`kMaxPps=2000.0` over `kBasePps=120.0` — closes the "zoom spin display cap" follow-up.
- **Reviewer round found 5 defects; all fixed.** D1: end-of-playback `pausePlayback()` held the
  preview forever, and since `CanvasWidget` skips `renderStaticTitle()` while previewing AND never
  refreshes its snapshot, any later edit was silently invisible — the app looked frozen. Fixed by
  leaving preview at the top of `onDocumentChanged()`. D2: slot-combo change left a stale preview
  (and for the Data slots a *corrupted* one, since `SetDataPreviewTime` latches `m_dataAnimState`
  which only clears in `TickData`, never run during scrub) — fixed by leaving preview in
  `onSlotComboChanged`. D3 (open-another-scene kept rendering the old document) covered by D1.
  D4: `startPlayback()` rewound `m_scrubTime` without moving the playhead. D5: icon-only buttons had
  no `objectName`/`accessibleName`, leaving them unaddressable for `qt-auto-test`. Plus an
  orchestrator-found regression: on an empty document `contentDuration()==0` and Play drove the
  canvas into preview then paused, locking a canvas the user was about to drop their first element
  onto — fixed with a guard in `startPlayback()` and a `stopPlayback()` branch in `onPlayTick()`.
  Reviewer correctly refuted the initial framing that `contentDuration()==0` meant "no clips in this
  slot": `rebuild()` emits a row per VisualElement and `AnimationDef::duration` defaults to 0.5f, so
  it is 0 only for a title with zero visual elements.
  EVIDENCE: `cmake --build build -j$(nproc)` exit 0.
- **GUI EVIDENCE** (qt-auto-test against a live X11 session, pid 279871; the sandbox has no display,
  so these ran with the Bash sandbox relaxed). Note `main.cpp` takes no file argument, so the scene
  was opened through the native dialog driven by `xdotool`:
  - Layout measured from `qt-auto-test widgets`: `slotCombo` x=309, `playBtn` x=414, `stopBtn` x=444,
    `resetBtn` x=474, `speedSpin` x=554 (exact 6px gaps: 414+24+6=444, 444+24+6=474) — all flush
    left; `zoomSpin` x=1800, `fitBtn` x=1886 in a 1920-wide window — pinned right. Screenshot
    `toolbar_final.png` shows `[Show][Out ▾] | [▶][■][⟲] | Speed [100 %] ... Zoom [540 %] [⛶]`.
  - Initial transport state correct: `stopBtn` enabled=False, `resetBtn` enabled=False.
  - Clicks do register: Fit moved the zoom readout 100 % -> 540 % (also exercises the widened range).
  - **Empty-document Play is a clean no-op** (the new guard): window title "Untitled",
    `contentDuration()==0`, clicking Play left stop=False reset=False and the canvas editable.
  - **`id`->`name` split proven in the UI**: after opening the legacy 1.0 `templates/news_lower_third.ogt`,
    the window title reads "news_lower_third — StreamCanvas Title Editor". That string comes from
    `titleName()`, which now reads `m_title.name` — so the migration flows through to the editor UI.
  - **Transport state machine**: idle stop=False/reset=False -> during playback stop=True/reset=True
    -> after playback ends stop=True/reset=True (final frame HELD; screenshot `c_held.png` shows the
    fully composed lower third) -> after Reset stop=False/reset=False.
  - **The requested feature, proven**: tracking selection via `ClipPropertiesPanel.enabled` —
    click element on editable canvas -> True; play to end -> preview held; click element WHILE
    previewing -> False (canvas input blocked, the stuck state being fixed); click Reset ->
    stop/reset False; click element AFTER Reset -> True. Canvas editing is restored by Reset.
  - **D1 fix proven**: with the preview held, editing the clip Delay 4,00 s -> 1,00 s fired
    `documentChanged` and released the preview (stop/reset True -> False).
  - **D2 fix proven**: preview held in slot In, switching the combo to Out released it
    (stop/reset True -> False). Stop button likewise: held -> stop/reset False.
  - `git status --short` after the session: only `engine` (staged) + the 4 intended source files;
    no template/scene file was written.

### Unverified / Pending
- Ctrl+Z could not be injected as a window-level shortcut (a known limitation recorded earlier in
  this file), so the undo path into `onDocumentChanged` was proven via the ClipPropertiesPanel
  Delay spinbox instead — same `documentChanged` signal, different entry point.
- Speed spinbox at values other than 100 % not re-exercised this pass (unchanged code path apart
  from the `QElapsedTimer` swap).
- Playhead-drag scrubbing was NOT injectable (synthetic drags on the timeline ruler did not
  register, consistent with the earlier "canvas drags aren't reliably injectable" note). The
  scrub -> Reset path was therefore proven via playback-to-end, which reaches the identical
  `m_previewActive` state through `emitScrub`.

### Current State
The editor is on engine `1c82d27`. The only editor-side adaptation the engine bump required was
retargeting `TitleDocument`'s three `Title::id` sites onto the new `Title::name` — the data-source /
DataPool / Scene rework is a compile no-op here because no editor TU includes `data-source.h`, and
`.ogt` 1.0 files migrate silently. Both are verified by build + a live run that shows a legacy
template's name in the window title.

The animation timeline toolbar now groups Show / transport / Speed flush left and Zoom / Fit flush
right with uniform 6px gaps and separators, using themed icons instead of glyph text. The transport
is Play/Pause + Stop + Reset-to-Visible; Reset is the requested escape hatch from a scrubbed preview,
and a document edit or slot switch now also releases the preview automatically. All of this is
verified live. The pre-existing SIGSEGV-on-close investigation (see the section above) is still open
and untouched by this pass; the test instance here was killed rather than closed through the UI, so
this session adds no new data on it.

---

## Four fixes: child drag, playback revert, paint editor rewrite, zoom-aware add — 2026-08-21

Plan file: `~/.claude-personal/plans/we-have-a-couple-parallel-curry.md` (approved).
Execution model per that plan: every subtask delegated to `implementer` (`model: sonnet`),
reviewed by `reviewer` (`model: sonnet`), 2-round retry limit. Editor-side only —
`engine/` (submodule `1c82d275`) is not touched.

### Goal
1. Clicking/dragging a CHILD element on the canvas selects the parent instead.
2. Timeline playback must rewind to 0 and revert the canvas to Visible when it ends.
3. Rewrite the Paint editor (colour + linear/radial gradient) to industry-standard UX.
4. Adding a new element must respect canvas zoom/pan (was hardcoded to title-space 100,100).

### Plan
- [x] 2 — end of playback calls `stopPlayback()`
- [x] 1A — hierarchical `hitTest` walking the render tree
- [x] 1B — stop `applyFitToChildren` running at drag frequency
- [x] 3A — undo foundations (`paintEquals`, paint merge tags)
- [x] 3B — fix shared colour widgets (ColorWheel / ColorPicker / GradientSlider / ColorLineEdit)
- [ ] 3C — numeric colour fields + eyedropper  (NOT STARTED; flagged droppable in the plan)
- [x] 3D — new `GradientStopBar`
- [x] 3E — aspect-correct gradient geometry editors
- [x] 3F — rebuild `PaintEditor`
- [x] 3G — modeless Fill/Stroke dialog desync
- [x] 3H — delete dead code (HueSlider / ColorPreview / GradientEditor)
- [x] 4 — new elements centred on the viewport
- [ ] Reviews for 1B, 3B, 3D, 3E, 3F, 3G, 4 (three reviewer agents RUNNING)
- [ ] End-to-end GUI verification with `qt-auto-test`

### Log
#### 2026-08-21
- **Root cause of bug 1, part A — `hitTest` treated `zOrder` as global.**
  EVIDENCE: `engine/title.cpp:191-199` (`Title::RenderElements` draws only `root->GetChildren()`,
  stable-sorted ASCENDING by zOrder) and `engine/visual_element.cpp:193-196`
  (`RenderChildren` draws children AFTER the element, sorted among SIBLINGS only). So a child is
  always painted above its parent regardless of zOrder, but the old flat `hitTest`
  (`ui/widgets/CanvasWidget.cpp:356-383`) sorted ALL of `title.elements[1..]` descending by zOrder
  and returned the first containing element — reaching the child only when
  `child.zOrder > parent.zOrder`. `TitleTreeModel.cpp:415-425` renumbers siblings to `0..n-1` on
  drag-reorder, which makes the parent's number higher deterministically.
- **Root cause of bug 1, part B — fit-to-children ran at drag frequency.**
  `TitleDocument::applyMutation` called `applyFitToChildren()` on EVERY mutation, i.e. every
  mouse-move. For a `fitToChildren` parent that shifts the parent by dx/dy and compensates each
  child by -dx/-dy, staling the press-time `m_dragOrigBounds` so the child accelerated away.
- **Subtask 2 landed** — `ui/widgets/AnimationTimingPanel.cpp` `onPlayTick` end branch now calls
  `stopPlayback()` instead of `pausePlayback()`. `pausePlayback()` only stopped the QTimer and left
  `m_previewActive == true` with `CanvasWidget::m_previewTitle` alive, freezing the canvas on the
  last frame (blank for the Out slot, which ends in `TitleState::Hidden`) and leaving every canvas
  input path gated off. EVIDENCE: `cmake --build build -j$(nproc)` exit 0.
- **Subtask 1A landed** — recursive `CanvasWidget::hitTestSubtree(const IElement*, QPointF)`,
  depth-first in reverse paint order, lock check gating only the RETURN so a locked parent is still
  descended into. Reviewer flagged that the `clipChildren` guard skipped the whole subtree when the
  transform was non-invertible; orchestrator fixed it directly to
  `const bool clippedOut = ok && child->clipChildren && !insideSelf;` so a degenerate parent cannot
  make its children unclickable. EVIDENCE: `cmake --build build -j$(nproc)` exit 0.
- **Subtask 3A landed** — new `model/PaintUtils.h` (`paintEquals`), `SetElementPaintCmd` gained a
  `mergeTag` ctor param + `id()`/`mergeWith()` (refusing to merge across different `m_target`, so
  Fill and Stroke never collapse into one entry), `ElemMergeTag::FillPaint=1013`/`StrokePaint=1014`.
  Reviewer found a real regression: skipping the undo push on `paintEquals` also skipped RELOADING
  an image whose path was unchanged but whose file had been overwritten on disk. Orchestrator fixed
  directly — both guards now read `p.type != Paint::Type::Image && paintEquals(...)`.
  EVIDENCE: `cmake --build build -j$(nproc)` exit 0.
- **Subtask 3B landed** — `ColorWheel` gained a sticky `int m_hue` (`QColor::hsvHue()` returns -1 for
  any fully desaturated colour, so the three `if (hue < 0) hue = 0;` sites snapped the ring back to
  red whenever the user dragged into black or white); `setColor()` no longer emits; `rebuildTriangle`
  writes integer HSV->RGB straight into `QImage::scanLine` behind a `(hue, size, dpr)` cache;
  `ColorPicker` no longer fakes `emit m_alphaSlider->valueChanged(...)` on another object (one wheel
  move used to emit `colorChanged` twice); `GradientSlider` paints its handle at
  `style()->subControlRect(CC_Slider, SC_SliderHandle)` so the drawn and grabbable knobs coincide,
  and ignores wheel events unless focused; `ColorLineEdit` flashes via a saved/restored `QPalette`
  instead of `setStyleSheet("")`, which wiped theme styling.
  EVIDENCE: `cmake --build build -j$(nproc)` exit 0.
- **Subtask 3D landed** — new `ui/widgets/GradientStop.h` + `ui/widgets/GradientStopBar.{h,cpp}`
  (483 lines). Stops carry a stable internal id so selection survives a re-sort; the three existing
  epsilon+colour re-selection loops selected the wrong stop when two shared a colour. `sortByPosition()`
  only sorts — the old `sortStops()` forced `first().position = 0.0` / `last().position = 1.0`,
  silently rewriting loaded `.ogt` data. 4px drag threshold so a click that only selects pushes no
  undo entry. All four setters are silent.
  EVIDENCE: `cmake --build build -j$(nproc)` exit 0.

- **Subtask 3F landed — `ui/painteditor.cpp` fully rewritten** against the already-written new
  header. Five checkable `QToolButton`s in a `QButtonGroup` replace the type `QComboBox`; a plain
  `QStackedWidget` replaces `AdaptiveStack`; ONE shared `ColorPicker` replaces the three separate
  instances (`m_cpSolid`/`m_cpLinear`/`m_cpRadial`); `m_paintByType` caches the last Paint per type
  so None -> Linear -> None -> Linear restores the gradient. Image page gained `ScaleMode::Tile`
  (implemented in the engine but absent from the combo, so loading a tiled paint showed "None" and
  the next edit wrote `None`), a `tileScale` spin box, an inline missing-file error label, and a
  path-keyed cache so the synchronous `cairo_image_surface_create_from_png` in `Paint::Image(path)`
  no longer runs on every emit. `BrandColorSwatchGrid` cells and its `+`/`-` buttons raised from
  `setFixedSize(16,16)` to `24,24`.
- **Name-hiding defect found by the 3F agent and fixed by the orchestrator.** 3E had added
  `RadialGradientEditor::setFocus(double,double,double)`, which hides
  `QWidget::setFocus(Qt::FocusReason)` by name — so the widget's own `mousePressEvent` line
  `setFocus(Qt::MouseFocusReason)` no longer resolved and the file would not compile.
  EVIDENCE: `error: no matching function for call to 'RadialGradientEditor::setFocus(Qt::FocusReason)'
  ... note: candidate: 'void RadialGradientEditor::setFocus(double, double, double)'`.
  Renamed to `setFocalPoint(double,double,double)` in `RadialGradientEditor.{h,cpp}` and at the one
  call site in `painteditor.cpp`, with a header comment recording why the name is not `setFocus`.
  The agent correctly refused to edit a file outside its stated scope and reported instead.
- **Subtask 3G landed** — `RibbonFormatSection::retargetPaintDialog(PaintEditor*, QDialog*, bool)`.
  The dialogs previously had no member variables at all (`fillGradDlg`/`strokeGradDlg` were locals
  inside `buildStyleTab`), so `m_fillDialog`/`m_strokeDialog` were added. Wired at three points:
  `clearSelection()` (hides both), the `onDocumentChanged()` tail guarded by `isInteracting()`
  (covers both selection change and undo/redo, since `setSelection()` routes through
  `onDocumentChanged`), and the "More Options..." open path (which now also calls
  `setTargetElementSize`).
  Orchestrator correction on review of the diff: that tail block re-`setPaint()`s on EVERY
  `documentChanged`, including the one the dialog's own edit just caused. `m_interactionDepth` only
  rises on stop-bar and geometry-editor drags, so a discrete edit (hex entry, brand swatch click)
  would round-trip through `setPaint()` and rebuild the stop bar, dropping the user's selected stop.
  `retargetPaintDialog` now skips the `setPaint` when `paintEquals(editor->getPaint(), want)` while
  still refreshing size and title unconditionally (a different element can carry an identical paint).
  Call-site check: `mainwindow.cpp:1000` calls `clearSelection()` on the non-element branch and
  `setSelection()` on the element branch, so both requirements are genuinely wired.
- **BUILD GREEN.** EVIDENCE: `cmake --build build -j$(nproc)` -> `[6/6] Linking CXX executable
  stream-canvas-editor`, exit 0. This is the first compile that covers 3F, 3G (+ the orchestrator
  guard), and the three previously-uncompiled items: subtask 3E, subtask 4, and the group-move
  restructure in `CanvasWidget.cpp` + `TitleDocument::applyFitToChildrenNow()`.
- **Subtask 3H landed — dead code deleted.** Precondition re-verified before deleting:
  `grep -rn "HueSlider|ColorPreview|GradientEditor"` over `*.cpp`/`*.h`/`*.txt` (excluding
  `engine/` and `build/`) showed the only references were the three `CMakeLists.txt` lines, the
  files' own self-includes, and one stale comment in `GradientSlider.cpp:28` naming `HueSlider.cpp`.
  `grep -rn '#include.*"(GradientEditor|HueSlider|ColorPreview).h"'` matched ONLY the three
  self-includes — `GradientEditor.h` had no includer left, since 3D moved `GradientStop` into its
  own header. Removed `ui/widgets/{HueSlider,ColorPreview,GradientEditor}.{h,cpp}` (`git rm -f` was
  needed because 3D had already modified `GradientEditor.h`), their three `CMakeLists.txt` lines,
  and the stale comment.
  EVIDENCE: post-delete `grep` -> `none`. `cmake -B build -DCMAKE_BUILD_TYPE=Debug` exit 0;
  `cmake --build build -j$(nproc)` -> `[49/49] Linking CXX executable stream-canvas-editor`, exit 0.

- **Reviewer round complete — three agents over disjoint areas. Five real findings, all fixed.**
  - *(a) 1B + 4.* Found: the "abandon drag cleanly" branch in `CanvasWidget::mouseReleaseEvent`
    (the release that arrives while `m_previewTitle` took over mid-gesture) cleared `m_dragging`
    and fit-suppression but never emitted `interactiveEditFinished()`. `interactiveEditStarted()`
    is emitted unconditionally at all three drag-start sites and `mainwindow.cpp:785-788` pairs the
    two onto `TitleTreeView::setResetsSuppressed(true/false)` — so that branch left the TREE's
    reset suppression stuck on for the rest of the session. Exactly the second instance of the bug
    class the branch was written to avoid. FIXED: added the emit with a comment naming the pairing.
  - *(a) second finding.* `doPaste`'s system-clipboard-image branch still hardcoded
    `{"x", inPlace ? 0.0 : 100.0}` — a sixth site the original bug-4 enumeration missed (it is
    neither one of the five named sites nor one of the two deliberately excluded paths). A
    clipboard image has no source element to cascade from, so FIXED by routing it through
    `makeNewElementJson`, with Paste-in-Place passing `x`/`y` as `extra` overrides (extra merges
    last, so it wins over the computed centre).
  - *(a) verified clean:* `applyFitToChildrenNow()` is called exactly once, immediately after
    suppression is cleared, never while suppressed; the group-move commit matches the required
    revert-all -> beginMacro -> push-all -> endMacro -> unsuppress -> fit-once sequence with the
    macro never left unbalanced; press-time undo before-values are captured before suppression is
    turned on; keyboard nudge correctly needs no suppression; no Escape/cancel-drag path exists to
    leak the flag. For subtask 4: no double zoom application, the empty-clamp-range case avoids
    `std::clamp(lo > hi)` UB, `extra` merges last, id/z_order logic is a verbatim copy of the old
    per-callsite lambdas, the tree's `extraJson` parse is inside `try/catch`, and `grep -rn '"x", 100'`
    confirms all five original literal sites are gone.
  - *(b) 3B + 3D.* Found: `ColorWheel` still declared
    `Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)` while `setColor()` had
    deliberately stopped emitting — the class promised Qt's meta-object system that every WRITE
    notifies, which had become false. Inert today (the only consumer, `ColorPicker`, uses a direct
    `connect`), but a `QPropertyAnimation` or QML binding on `"color"` would silently miss
    programmatic writes. FIXED: dropped the NOTIFY clause with a comment explaining why.
  - *(b) verified clean:* the integer HSV->RGB triangle rewrite is mathematically exact (the
    reviewer derived `RGB = w*hueRGB + u*white` as an identity for `QColor::fromHsvF`, and the hue
    corner comes from Qt's own `QColor::fromHsv`, so there is no hand-rolled 6-sector branching to
    get wrong); `scanLine` writes are bounds-clamped to the PHYSICAL size with the correct
    `Format_ARGB32`/`QRgb*` pairing — no memory-safety issue; the `(hue, size, dpr)` cache key
    covers every input; `GradientStopBar`'s every `m_stops[...]` subscript is guarded by an
    `indexOfId`/`indexOfSelected` that returns -1 rather than an out-of-range index; all four
    setters are silent; the 2-stop floor cannot be bypassed; `interactionStarted`/`Finished` stay
    balanced across press-without-drag, release-outside-widget, and delete-while-dragging.
  - *(c) 3E + 3F + 3G.* Found (moderate): the new path-keyed image cache in `getPaint()` only
    re-decoded when the path STRING changed, so re-picking the same file via Browse never reloaded
    a PNG that had been overwritten on disk — and the comment I had written in
    `RibbonFormatSection::onFillPaintChanged` ("the push is what reloads the cached surface") was
    simply wrong about the mechanism, since `paintEquals` does not compare surfaces. FIXED with
    `mutable bool m_imageCacheDirty`: set by the two USER-driven entry points (Browse click and
    `editingFinished`), cleared after a rebuild and in `setPaint()` (a programmatic load already
    carries a decoded surface). The never-skip-Image carve-out in `onFillPaintChanged` is still
    required and is now accurate — the two pieces only work together.
  - *(c) two minor findings, both fixed.* `BrandColorSwatchGrid::kCellSize = 16` had been left
    orphaned while the three call sites were changed to a hardcoded `24`, destroying the single
    source of truth the constant implied; moved to a file-local `constexpr int kCellSize = 24` in
    the `.cpp` (the header's private member was invisible to `SwatchCell`, a separate class in that
    file — the first attempt, bumping the header constant, failed to compile with
    `error: 'kCellSize' was not declared in this scope`, which is what forced the move). And
    `GradientGeometryEditor::setTargetSize`'s degenerate fallback was per-axis, so `(-5, 100)` gave
    a 1:100 letterbox rather than the 1:1 its own doc comment promised; made it joint.
  - *(c) verified clean:* `previewRect()` letterbox math checked by hand for 1920x200, 200x1920 and
    square, never zero-area; `toNorm`/`toPixel` are exact inverses; the radial radius is
    width-normalised on BOTH read and write, matching `engine/types.hpp:203-204`; the focal point
    round-trips byte-identically through a type-switch cycle, so the old destructive
    `Paint::Radial(p.x(), p.y(), 0.0, ...)` write is genuinely fixed; `hitDiamond` slack 8 gives a
    >=20px hit diameter in every direction; the live-during-drag signal path cannot loop (traced
    editor -> emitPaint -> undo push -> documentChanged -> retarget, broken by `isInteracting()`
    during drags and by `paintEquals` for discrete edits); `setPaint()` emits nothing on any path;
    `m_interactionDepth` never goes negative; and 3G's core desync is genuinely closed (traced
    Fill-dialog-open-on-A -> select B -> edit: the write lands on B).
  EVIDENCE after all five fixes: `cmake --build build -j$(nproc)` -> `[6/6] Linking CXX executable
  stream-canvas-editor`, exit 0.

- **GUI VERIFICATION PASS (qt-auto-test, live X11 session).** Unlike earlier sessions, this one's
  Bash shell shares the host PID namespace (`ps -ef` shows the real `/sbin/init`, not a container
  init) with `DISPLAY=:0` and `XDG_SESSION_TYPE=x11`, so the editor was drivable end to end.
  Launched with `qt-auto-test launch -- ./build/stream-canvas-editor`.
- **BUG 4 PROVEN (zoom-aware add).** At 100% zoom, no pan: Insert -> Rectangle produced
  X=860,0 / Y=500,0 for a 200x80 element on a 1920x1080 title — exactly the title centre
  (960-100, 540-40). Then Zoom In x6 (1.25^6 = 3.81) plus a middle-button pan drag
  (1100,480)->(1500,300); a second Insert -> Rectangle produced X=656,7 / Y=590,5 and rendered
  centred in the visible viewport: the element's on-screen centre was (1089,475) against a canvas
  viewport centre of (1090,476). The old code placed every new element at title-space (100,100),
  which at this zoom and pan is off-screen.
- **BUG 2 PROVEN (playback reverts to Visible).** Transport state across a full playback:
  before play `stopBtn.enabled=False resetBtn.enabled=False`; 0.3s in, both `True`; 3.3s in (past
  `contentDuration()`), both back to `False`. Under the old `pausePlayback()` ending they stayed
  `True` with the preview held. Screenshot after the run shows the playhead marker back at 0.00s
  and both elements fully composed rather than blank. Clicking element_1 on the canvas selected it
  (ID field, handles, tree row and Element ribbon tab all updated), so the canvas is editable again.
- **BUG 1 PROVEN, both root causes.**
  Selection half: built the exact failing condition — element_1 reparented under element_2 via the
  ribbon Parent combo, child zOrder 0 < parent zOrder 1, child shrunk to 80x40 at local (60,20) so
  it sits fully inside the 200x80 parent. Alternating canvas clicks flipped correctly every time:
  parent-only area -> `element_2`, inside the child -> `element_1`, parent -> `element_2`,
  child -> `element_1`. The old flat hit test sorted all elements descending by zOrder, so a parent
  with the higher number swallowed every click on its children.
  Drag half: dragging the child screen (1090,475)->(1190,525) moved it from local (60,20) to
  (110,6 / 45,3) — delta (+50,6 / +25,3) for a screen delta of (+100,+50) at 1.975x zoom. Exact 1:1.
  Drift half (the fitToChildren case): enabled Fit to Children on the parent, which correctly shrank
  it to wrap the child. A 2000ms drag of the child (many move events — where the old code
  accelerated) moved the parent 767,3/635,8 -> 868,6/686,4, a delta of (+101,3 / +50,6) against an
  expected (200/1.975, 100/1.975) = (+101,3 / +50,6). The return drag landed back on exactly
  767,3/635,8 with no accumulated error.
- **BUG 3 PARTLY VERIFIED (paint editor).** The rewritten `PaintEditor` opens as a modeless tool
  dialog titled `Fill — element_1` (3G's retarget sets that title). Confirmed live: the segmented
  None/Solid/Linear/Radial/Image button row, the single shared colour picker, the new
  `GradientStopBar`, the linear preset row (horizontal / vertical / both diagonals / reverse), the
  Angle and Length numeric fields, and the enlarged 24px brand swatches. Switching to Linear applied
  a black->white gradient to the canvas element, so the editor drives the document correctly.
  **3E aspect fix confirmed**: on a 1920x200 element the geometry preview letterboxes to a wide,
  short rect matching the element's aspect ratio rather than filling a square-ish widget.
- **THREE DEFECTS FOUND BY THE USER DURING THE GUI PASS, ALL FIXED.**
  1. *Large empty gap in the dialog.* `QStackedWidget::sizeHint` is the MAXIMUM over all pages, so
     the tall Linear/Radial pages reserved their height in None/Solid/Image mode. Fixed in
     `applyTypeUi` by setting every non-current page to `QSizePolicy::Ignored` and re-fitting the
     host window via a queued `adjustSize`. EVIDENCE: the Solid dialog went from 415x500 to 415x323,
     and grows back to 415x547 on switching to Linear.
  2. *Hex field and alpha slider never updated.* Two separate faults in `ColorPicker`, both
     mode-independent, which is what the user observed. (a) `setColor()` delegated to
     `onColorEditChanged()` — the hex edit's OWN slot, which deliberately never writes back to the
     hex field — so the programmatic path left the hex stale; `onColorWheelChanged` did not write it
     either, so only an alpha-slider move ever refreshed it. (b) The alpha slider's gradient STOPS
     were refreshed only inside `onColorWheelChanged`; subtask 3B had made `ColorWheel::setColor()`
     silent, so the programmatic path stopped reaching that slot and the slider kept painting the
     previous hue. This was a regression 3B introduced and its review missed, because the review
     checked emission COUNTS rather than sync COMPLETENESS. Fixed by extracting
     `syncWidgets(color, writeHex)` and `updateAlphaStops(rgb)`: `setColor()` does a full sync
     including the hex, `onColorEditChanged()` passes `writeHex=false` so the user's own typing is
     not reformatted, and `onColorWheelChanged()` now refreshes both stops and hex.
     EVIDENCE: in Solid mode the hex now reads `#8080E6` (the element's real fill) with a matching
     purple alpha track, where it previously read a stale `#FF0000` with a red track; in Linear mode
     with stop 0 selected it reads `#000000` with a black alpha track.
  3. *Angle rotated about the wrong pivot.* `setAngleDegrees` pinned `m_p1` and swung `m_p2` around
     it, so typing an angle slid the whole gradient across the element instead of rotating it in
     place; `setLengthFraction` grew in one direction only for the same reason. Both now pivot about
     the MIDPOINT of the gradient line, matching Figma, Illustrator and CSS `linear-gradient`.
     Endpoints are deliberately left unclamped, since clamping to 0..1 would silently change the
     requested angle and the engine's Cairo pattern extends past them.
     EVIDENCE: at 0 degrees the line runs horizontally with p1 at x=115 and p2 at x=315 in the
     captured preview (midpoint 215, preview-rect centre 214); at 90 degrees the line is vertical at
     that same x=215. Length held at 74,3% across 0 / 90 / 180 degrees.
  EVIDENCE for all three: `cmake --build build -j8` exit 0 after each, and the live captures named
  above (`g08`, `g16`, `g18`, `g20-angle0`, `g20-angle90` in the session scratchpad).

### Unverified / Pending
- **Not yet exercised in the GUI**: Radial mode end to end, Image mode (including the new
  `ScaleMode::Tile` entry and `tileScale` box), stop add / drag / delete / duplicate / reverse /
  distribute on the new stop bar, undo granularity (one wheel drag must collapse to one Ctrl+Z),
  3G's cross-element retarget (open Fill on A, select B, edit — only B may change), and the
  data-preservation round trip (stops at 0.2/0.6/0.9 and a non-centred radial focal point must
  survive an open/save cycle byte-identical).
- **Subtask 3C not started** (numeric R/G/B and H/S/V fields, alpha as a percent field, and the XDG
  portal eyedropper). The plan marks it the one subtask with real platform risk and explicitly
  droppable.
- **Subtask 1B remains a deliberate deviation from the approved plan** (suppress `applyFitToChildren`
  during drags rather than world-space anchoring). Cost: a `fitToChildren` group's box no longer
  grows live during a child drag — it resizes on release. The zero-drift measurement above is with
  that behaviour.
- Reviewer (b) flagged one residual it could not settle by reading: whether a `leaveEvent` can
  arrive mid-drag on this Qt/platform combination, which would leave `GradientStopBar`'s
  `interactionStarted` unbalanced. The consumer side is defensive (`endInteraction()` guards against
  underflow) and the pre-existing gradient editors share the identical pattern, so it is not a
  regression.
- `GradientGeometryEditor::cancelPress()` is declared and documented but never called. Unused API.
- Injecting window-manager decorations does not work (dialog title-bar drag and the decoration close
  button are not Qt widgets), so the dialog could not be moved or closed by clicking. Escape or a
  ribbon action is the workable route.

### Current State
All four reported bugs are fixed, and three of the four are proven live with numeric evidence
recorded above: child selection and drag including the zero-drift fitToChildren case, playback
reverting to Visible with the playhead rewound, and zoom/pan-aware element insertion. The paint
editor rewrite is partly proven — the dialog, type switching, the shared colour picker, the stop
bar, the aspect-correct gradient preview and the canvas round trip all work live; radial, image,
stop editing and undo granularity have not been exercised yet.

Eleven of twelve subtasks are implemented, compiled and reviewed; only 3C is unstarted and the plan
marks it droppable. Three defects the user spotted while watching the GUI pass — the dialog layout
gap, the dead hex/alpha sync, and the wrong gradient rotation pivot — were fixed and re-verified in
this same session. The last of those, and the `ColorPicker` sync bug, were real regressions that the
static review rounds did not catch, which is worth noting as evidence that the GUI pass was load
bearing rather than a formality.

Text markup support was checked at the user's request before shipping: it does not exist. Styling is
per element, not per character range — `TextElement::Font` holds one weight/italic/underline/strike
set (`engine/element_text.h:47-55`), the renderer calls `pango_layout_set_text` with no markup
parsing (`engine/element_text.cpp:40`), `grep -rn "set_markup\|pango_parse_markup" engine/` returns 0
hits, and the JSON keys are scalars (`engine/title.cpp:511-523`). Recorded as **PLAN.md D-5** for a
later cross-repo pass; not in this release.

Shipped as **1.3.0**. Evidence: `cmake --build build -j8` exit 0 (`ninja: no work to do`);
three commits on master (`0e601c4` code, `edfa317` docs, `9a8b9c9` packaging);
`git push origin master` -> `7d32e3e..9a8b9c9`; `git push origin 1.3.0` -> `* [new tag] 1.3.0`.
The CI release job (AppImage + Windows ZIP) is triggered by the tag and was NOT observed from this
session — `gh` is not installed here, so the artifacts are unverified.

---

# TASK: Editor MCP server
> Created: 2026-12-10 | Updated: 2026-12-10

## Goal
HTTP MCP server inside the editor, enabled from the File menu, that lets an AI agent build any title. Plan: ~/.claude/plans/add-an-mcp-server-fuzzy-fox-of-a50cbe95-48ce-4ff4-8975-b5f0512ae122.md. User decisions: no file tools, no token.

## Plan
- [x] `TitleDocument::nextElementId`/`idPrefixForType`, `ReplaceElementCmd`
- [x] `McpTools` (9 tools) + `tests/test_mcp_tools.cpp`
- [x] `McpHttpServer` + File-menu toggle + QSettings + status label
- [x] Verify over curl
- [ ] Connect a real agent and build a title in the GUI (not done in this session)

## Log
### 2026-12-10
- Build with Qt 6.11.1 (`-DCMAKE_PREFIX_PATH=~/Qt/6.11.1/gcc_64 -DEDITOR_BUILD_TESTS=ON`) → `[100%] Built target stream-canvas-editor`, exit 0
- `ctest` → `100% tests passed, 0 tests failed out of 2` (test_mcp_tools: 59+ checks)
- Editor run offscreen with `mcp/enabled=true`, curl: tools/list 200 (9 tools), `Origin: https://evil.com` 403, add_elements 200 (`ids: bg, text_1`), render_preview 200 → 960x540 PNG showing the rectangle with the child text at its local position
- Review rounds: steps 2 and 3 each hit the 2-round limit; the last fixes (update_element reparent+x/y no-op, invalid-request id echo, busy check needing the left button held) were applied by the orchestrator

- Fixed pre-existing bugs: `RemoveElementCmd` now removes a whole subtree and restores vector order on undo (all callers: Delete, Cut, tree menu, MCP); `CanvasWidget::finishDrag` ends a drag or marquee on a lost release, focus-out, window deactivate or Escape. Reviewer APPROVE. `ctest` → `100% tests passed, 0 tests failed out of 2` (new: testRemoveSubtree, testRemoveChildBeforeParent)

## Unverified / Pending
- Not tested from a real MCP client (Claude Code etc.) or in the visible GUI
- Canvas lost-release handling is compile-checked and reviewed only; not exercised with a real mouse
- Copy/Cut/Paste/Duplicate now carry the element's whole subtree (clipboard payload `element_tree`, root x/y in world coords, fresh ids, parents remapped); Escape cancels a canvas drag (restores press-time bounds/rotation, no undo entry). Reviewer APPROVE; build exit 0, `ctest` 2/2 passed. Lives in MainWindow/CanvasWidget, so not covered by the console tests and not exercised in the GUI
- Known limits: Copy/Cut use only the active element of a multi-selection (Duplicate uses all); a pasted nested element loses its ancestors' rotation/shear (same model as reparenting)
- Not committed

## Current State
MCP server implemented, built, unit-tested and curl-tested. The two pre-existing bugs found during review (dangling children on delete, stuck drag on lost release) are fixed and unit-tested where testable.

### 2026-12-10 — MCP moved from HTTP to stdio (user request)
- `stream-canvas-editor --mcp` runs a headless stdio MCP server (QCoreApplication, no window, no Qt platform plugin). HTTP server, File-menu toggle, QSettings, busy check and Qt Network removed.
- New tools: `new_title`, `open_title`, `save_title` (`overwrite` flag, `.ogt` appended unless already the suffix). One title open at a time; `new_title`/`open_title` refuse when modified unless `discard_changes`.
- Reviewer APPROVE (round 2). Build exit 0; `ctest` → `100% tests passed, 0 tests failed out of 2`.
- Stdio run with DISPLAY/WAYLAND_DISPLAY unset: 8 requests → 7 JSON lines (ids 1-7), exit 0, stderr 0 bytes; created `first.ogt` (433 B) and `second.ogt` (365 B) in one session.
- Not verified: Windows `_setmode` and GUI-subsystem stdio, macOS bundle path; a real MCP client.
