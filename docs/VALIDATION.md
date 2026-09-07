# Validation — 2026-09-08

Target: Creo Parametric 8.0.12.0, Windows x64, Visual Studio 2019 v142.

## Work-computer snapshot — 2026-09-06

The current selector DLL is now included in Git at `bin/creo8/panel_drawings.dll`
so a normal clone contains the executable plugin, not just its source. Its checksum
and normalized source hash are in `bin/creo8/build-info.json`.
`setup.bat` / `tools/setup_local.ps1` generates checkout-specific registration
and a Creo 8 launcher. Setup was checked in fresh directories, including a path
with spaces; existing ANSI configuration bytes were preserved and repeated setup
did not duplicate the registration line. No Creo session is started by setup.
The C++ plugin binary was preserved exactly from the prior successful build.

## Instance selection update

The first resource-backed selector failed in the user's native session at
`ProUIDialogCreate`, returning `-1` before the dialog could open. It has been
replaced with `programmatic_checklist_v2`: `ProUIDialogCreate(name, NULL)` followed
by `ProUIDialogLabelAdd`, `ProUIDialogListAdd`, `ProUIDialogLayoutAdd` and
`ProUILayoutPushbuttonAdd` with SDK-initialized `ProUIGridopts`. No `.res` lookup
is required. UI failures now display a built-in Creo error message and log the
specific failed operation.

The native `selector_smoke` check ran in its own Creo 8 session without loading
models or generating drawings. Empty-dialog creation, all widget additions,
labels, sizing policies, modality, checkbox-list setup, names/labels, set/unset
and readback of check states, destruction and session shutdown all returned 0.
Final output: `NATIVE_UI_CHECK PASS`. The check does not simulate human clicks
through an activated modal dialog; that interaction remains for the user to test.

The command now opens a native application-modal check-list before creating the
batch. It shows only normal instance names, provides select-all/clear/create/cancel
actions, starts with no checks and displays a selected/available counter.
The queue contains only checked instances in family-table order. Matching flat
models remain automatic. Cancellation, an empty list or a UI/API error never falls
back to processing the entire family. A command guard prevents modal re-entry.

Checked states are read with `ProUIListStateGet` and updated with
`ProUIListStateSet`, as required for `PROUILISTTYPE_CHECk` by the installed
Creo 8 `ProUIList.h` and the local Toolkit guide's ListType section. Row
highlighting is not treated as checkbox state. `ProUIDialogExit`/`Destroy`
lifetime and close callbacks follow the local `ProUIDialog.h` contracts.

Tests simulate choosing two non-adjacent rows in reverse click order, selecting
all then clearing and choosing one, cancellation, window close, empty selection,
empty families, nested commands and UI setup/state failures. They verify that no
model retrieval or drawing creation happens while choosing or after cancellation.
The existing layout, 25-aspect-ratio and 100-instance batch fixtures remain covered.
These tests use the real SDK declarations with simulated UI callbacks. A regression
case rejects all resource-backed dialog creation yet still creates the selector;
component setup failures display an error and perform no model retrieval. The
native construction check above supplements these tests. The five-drawing native
confirmation below applies to the earlier release without the selection dialog.

## PDF export update — 2026-09-08

After instance selection, the command now calls the Creo 8
`ProDirectoryChoose` browser once and stores the chosen output folder for the
batch. Cancelling the folder browser stops before model retrieval. After each
successful `ProMdlSave`, the active and displayed drawing is exported with
`ProPDFExport` as `<instance>.pdf`. The options explicitly select 2D drawing
export and disable automatic viewer launch.

Contract tests verify exact output paths, one reusable PDF options object per
batch, cleanup of that object, folder cancellation, options allocation failure,
and PDF write failure. A failed PDF export leaves the successful `.drw` save in
place, records `PDF_EXPORT_ERROR`, and continues with later selected instances.
This new export path has compiled and passed simulated API contract tests against
the installed Creo 8.0.12.0 headers. The earlier native probe exported
`template_preview.pdf` with `ProPDFExport` status 0, confirming the underlying
Creo 8 PDF API and license on this computer. The new integrated folder selection
and per-created-drawing batch still need a user run in Creo.

The first user run exposed Creo 8 list callback timing: a manually clicked check
mark was visible on screen while `ProUIListStateGet` still returned its previous
state inside `ProUIListSelectActionSet`. The counter stayed at zero and only the
programmatic **Select all** path enabled creation. Manual checkbox refresh is now
deferred once with dialog-associated `ProUIDialogAppActionSet`; after Creo returns
to its event loop, all check states are read together. The contract simulation
reproduces this pre-commit callback order and verifies subset creation afterward.

## Flat-pattern DXF export update — 2026-09-08

The configuration now includes `DXF_TEMPLATE flat_to_dxf`. After the main
drawing is saved and exported to PDF, the queue erases it, then creates one
temporary drawing from this second template with the matching `<instance>_FLAT`
model supplied as its default model. The temporary drawing is displayed and
activated, its current sheet is regenerated, and `Pro2dExport(PRO_DXF_FILE, ...,
nullptr)` writes `<instance>.dxf` to the same selected export directory. With
null export data, the Creo 8 contract exports the current sheet to model space.
The temporary drawing is never saved and is erased before either family-table
instance is released.

The deterministic tests verify the configured template name, the exact `_FLAT`
model passed into every temporary drawing, exact DXF output names, active-window
requirements, regeneration before export, bounded cleanup, and continued
processing after template or DXF export failures. The saved `.drw` and PDF remain
successful when DXF fails. The integrated DXF path still requires confirmation
with the user's real `flat_to_dxf` template and laser workflow in Creo 8.

## Verified working release

The user confirmed that the updated plugin works correctly in Creo 8. The native
`bounded_zones_v2` run completed with `created=5 skipped=0 failed=0` in **26.544 s**.
All five drawing files were saved and all five jobs completed their cleanup.
The input model/template and resulting drawings are archived in
[examples/hook_on](../examples/hook_on/README.md).

Verified DLL SHA-256:
`A124695A0EE9A1A25B82FD860E16D633737564D9891B4435D87C55EABC03B2E9`.
The release includes this exact binary, without rebuilding it after the user's test.
Native operation with more than 10 models remains outside this five-instance check;
100-instance and 25-aspect-ratio coverage is provided by the automated test fixtures.

## Current update: bounded_zones_v2

The user supplied `C:\zilant\test\hook_on_1200_600.prt.3` and the matching
`.drw.1`. A read-only Creo 8 inspection confirmed five normal instances, valid
flat-state pairs, one drawing sheet and five views. The template uses the correct
two models: `HOOK_ON_1200_600` and `HOOK_ON_1200_600_FLAT`.

The user's subsequent native run exposed a layout regression. The first drawing
`HOOK_ON_600_300` was saved and cleaned up; `HOOK_ON_600_600` stopped the queue
because views 3 and 4 overlapped. The old layout enlarged the common root scale
from 0.1 to 0.284125 using only the dominant extent. The projection's height grew
to about 406 logical units while its width-only check still reported a fit. The
final overlap check correctly rejected it, leaving one saved drawing.

The current implementation replaces that layout policy:

- It assigns non-overlapping rectangular zones near each original view. Each
  neighbourhood expands by at most 25% of the view's longer dimension and stays
  within the original overall drawing footprint. Pairwise separators reserve
  20 logical units of space, reduced only when the template's gap is smaller.
- Both horizontal and vertical extents constrain the root/projection scale.
  Scales are rounded down using the sequence 1, 2, 2.5, 4, 5 across powers of ten.
- The root is positioned before children. Projected views retain their native
  aligned coordinate; fixed-scale details do not force parent rescaling.
- Bounded scale correction and final outline checks run before saving. Individual
  dimension/note collision detection is not implemented. The user checked the
  resulting five-instance set and reported that it works correctly.

A new regression fixture uses the measured template outlines, actual parent
relationships, independent detail scales and the dimensions of all five supplied
instances. It failed against the previous code and passes with this change.
It checks that all five outputs are saved, all view outlines remain in the original
drawing footprint, projection alignment is preserved and every pair has at least
15 logical units of clearance. It also checks root scales 1:5 for 600×300, 1:10
for 600×600 and 1:40 for 4500×3000 in the simulation. Another fixture covers 25
wide/tall/square combinations from 300 to 4500 with at most five loaded models.
The prior 100-instance queue and injected-failure tests also pass.

These automated checks are contract/geometry simulations. They are supplemented
by the user's successful native five-instance run described above. The user chose
to perform Creo tests manually; no additional Creo session was started by the
assistant for this layout update. A clean manual fixture was prepared at
`C:\project_C++\plagin\test_layout_v2`, containing copies of the source model,
template and family index, plus the launcher and local registration configuration.
Source files in `C:\zilant\test` were not modified.

## Earlier validation history

## Findings and changes

The old family-table visitor retrieved every normal/flat pair and created every
drawing before deferred layout started. Drawings and instance models stayed in
session after saving, including failed items. This made the number of loaded
drawings grow with the family table. This is a plausible contributor to the
reported crashes above 10 instances, not a confirmed crash diagnosis: no failing
model, trail, or crash dump was available.

The new queue holds names, creates one drawing, saves it, returns to the source
window, closes the drawing window, and completes each erase before advancing.
Only instances absent before the job's retrieval are erased. Previously loaded
instances, the source generic, and unrelated session models are preserved.
Generated drawings are erased with `ProMdlErase`; instances with
`ProFaminstanceErase`. No global erase or recursive dependency purge is used.
Components loaded as dependencies of an assembly may remain in Creo's session;
the simulation's constant model count does not establish a constant memory bound
for arbitrary real assemblies. Cleanup errors stop the batch.

The old layout code regenerated all sheets without selecting each sheet, ignored
several regeneration errors, and saved even when layout validation failed. The
new code selects the sheet, checks errors, refreshes view handles after replacing
models, rejects invalid outlines/scales, and retains a failed drawing without
saving or starting further items. Already saved output remains on disk.

Independent root scale probes were batched per sheet in the initial optimization.
That version retained the old 150% dominant-extent allowance, which has now been
removed by `bounded_zones_v2` as described above. Repeating a command skips
existing local/session drawings before retrieving their models.

Paths now come from the registered `TEXT_DIR`, instead of a hardcoded checkout
on a different computer. The command callback uses the SDK's declared signature.

## Documentation checked

- [Local Creo 8.0.12.0 Toolkit guide](../../dox/tkuse.pdf), sections on model
  operations, family-table instances, dialog application actions, drawing views,
  and window activation.
- Installed Creo 8 SDK `includes/ProMdl.h`: `ProMdlErase` requires returning to
  Creo before further Toolkit calls, even when cleaning up a non-active model.
- `includes/ProFaminstance.h`: `ProFaminstanceMdlGet`, `ProFaminstanceRetrieve`,
  `ProFaminstanceErase` and instance visitation.
- `includes/ProWindows.h` and `includes/ProUIDialog.h`: deferred activation,
  one-shot application actions, non-active window deletion.
- `includes/ProDrawing.h`: regeneration requires the sheet/view to be displayed;
  `ProDrawingViewScaleSet` and `ProDrawingViewMove` require the current window.
- `includes/ProUtil.h`: `ProToolkitApplTextPathGet` returns the application's
  directory containing `text`; `ProDirectoryChoose` returns a user-selected
  directory or `PRO_TK_USER_ABORT`; `Pro2dExport` supports `PRO_DXF_FILE` and
  defaults to exporting the current sheet to model space when data is null.
- `includes/ProPDF.h`: `ProPDFExport` requires a loaded model displayed in a
  window and a full output path including the extension.

The URL in `dox/api.txt` opens the PTC **11.0** help center. The installed headers
and local **8.0.12.0** PDF were used for version-specific contracts.

## Automated checks

Run `tools/build_and_test.ps1` from PowerShell. The tests include the production
source and link substitute implementations of the real Creo 8 API declarations;
they do not link or execute the Creo native engine.

The simulated event loop delays activation and erasure until the callback returns,
and rejects any Toolkit call made before that return. The scenarios cover:

- 100 normal instances with matching flats, two sheets and four root views on
  each sheet: 100 saves, at most one generated drawing, two windows and five
  loaded models (generic, generic flat, current pair, and either the main or
  temporary DXF drawing).
- 700 sheet regenerations in that fixture: 600 main-drawing passes for baseline,
  probe and application plus 100 temporary DXF drawing regenerations. This is an API call
  count, not a real-world speed measurement. Larger geometry, positioning changes
  and corrections can require more passes.
- Repeated command invocation during retrieval/creation.
- Pre-existing drawings and instance models are preserved, without redundant
  retrieval for skipped drawings.
- Missing flats do not prevent later valid items from running.
- Exact PDF paths, folder cancellation before retrieval, PDF option lifetime,
  and continued drawing creation after individual PDF write errors.
- Exact DXF paths and flat-instance mappings; transient drawing lifecycle;
  continued cleanup and processing after DXF template/export errors.
- Template, replacement, regeneration, save, invalid handle and invalid outline
  errors stop the queue and retain the current drawing without a successful save.
- Failed cleanup, callback registration and window activation; changing the
  working directory; removal of a queued callback on unload.

Release DLL build and these contract tests passed. MSVC static analysis completed
with C26812 recommendations about C enums declared by the PTC SDK; no SDK types
were changed. DLL exports `user_initialize` and `user_terminate` were checked.

An additional AddressSanitizer build succeeded, but its executable could not start
on this machine (DLL initialization failure, `0xC0000142`; the initial attempts
terminated without diagnostics, including outside the sandbox). No successful
sanitizer run is claimed.

## Remaining verification in Creo

The user's latest native run confirmed successful layout, save and cleanup for
all five supplied instances. Broader native stress tests, including more than
10 instances, and comparative memory/performance measurements are still useful.

For another model family, use copies in a separate directory. Verify one drawing
first: both the bent and flat models, every sheet, projections, sections, details,
dimensions, notes and scales. Then run more than 10 instances and inspect each
saved drawing and the per-item log. Compare elapsed time and `MEMORY` before/after
under the same Creo configuration. Confirm that previously open user models stay
available. Repeat the command and confirm existing drawings are skipped.
