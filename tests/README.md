# Tests and local Creo diagnostics

`session_probe.vcxproj` reads the active model, window, family rows and flat-state
metadata from one running Creo session, then disconnects without closing Creo.
It links `pt_asynchronous.lib` as required by the Creo 8 asynchronous API.
With two arguments (launcher and model name) it instead starts its own session,
retrieves a copied model from the working directory, inspects it, and ends only
that session. It never saves models. Set the Creo runtime PATH, PRO_COMM_MSG_EXE
and RPC_TIMEOUT as in the existing launchers.

`family_probe.vcxproj` reproduces the 2827/type A startup regression. All family
rows in `hookon_880x550_a.prt.15` return flat-state metadata, including folded
rows. The production collector must still find 12 main instances by suffix.
Copy that model, `hookon_880x550_a.drw.4` and `flat_to_dxf.drw.3` into a fresh
directory under `x64`, with the same local config/empty registry described below.
Build Release/x64 and run `tools/start_family_probe.ps1 -FixturePath <fixture>
-InstanceName HOOKON_1800X550_A` (or `HOOKON_1050X1200_A`). Use a fresh fixture and
session per size. The probe checks production model replacement, all eight views,
layout and clean DXF export and saves a DRW/PDF/DXF set only in the fixture.
The verified sets are in `x64/FamilyValidation2827` and `x64/FamilyValidation2827Tall`.
An early test that retained both output drawings triggered the template's
`mdl.generic` table retrieval prompt on its second item; production disposes of
each output drawing before the next item. Full plugin UI/batch clicks were not
tested by this native probe.

Contract tests cover folded rows marked as flat, ordinary family pairs whose
flat-state API reports BAD_CONTEXT, seven startup API failures, an active drawing,
and empty candidate lists. Startup errors show an actionable message before any
model retrieval, and all annotation/UI/batching/export tests still run.

`flat_export_probe.vcxproj` checks the production flat-export annotation cleanup
in a separate Creo 8 session. Copy `C:\Zilant\плагин\hook_on.prt.5` and
`C:\creo\proe_library\TEMPLATE\flat_to_dxf.drw.3` into a fresh directory under
`x64`. Add an empty `empty_protk.dat` and a local `config.pro` containing:

```text
toolkit_registry_file <absolute fixture path>\empty_protk.dat
display_planes no
display_coord_sys no
display_axes no
display_points no
dxf_export_format 12
```

These display options reproduce the user's DXF environment. Annotation cleanup
does not change the session's datum display options; with default Creo settings,
planes/CS0 can still be exported. Build Release/x64, then run
`tools/start_flat_export_probe.ps1 -FixturePath x64/FlatExportValidationFinal`.
The probe creates before/after/repeat DXFs for four sizes without saving models
or drawings, and logs `NATIVE_FLAT_EXPORT_CHECK PASS` on success. It does not
exercise the plugin UI. Run `tools/verify_flat_exports.ps1` with the same
`-FixturePath` to verify that all 20 contour lines are unchanged and that no
annotation entities remain, including after a repeated cleanup/regeneration.
The verified outputs are in `x64/FlatExportValidationFinal`.

Contract tests additionally cover shown/hidden notes and symbols, drawing/model
dimensions (regular and reference), empty collections and 11 failure points.
Cleanup/regeneration failures prevent DXF export while retaining DRW/PDF results
and cleaning up temporary drawings before continuing the batch.

`scaling_probe.vcxproj` exercises the production model replacement, view scaling,
positioning and annotation correction in a separate Creo 8 session. Copy the
current `hook_on.drw.1` and `hook_on.prt.5` into a fresh `x64/ScalingValidation`
directory, with a local `config.pro` pointing `toolkit_registry_file` at an empty
`empty_protk.dat`. Build Release/x64 and run `tools/start_scaling_probe.ps1`.
The probe creates `scale_<size>.drw` and PDF files for 300x600, 900x1600,
2000x3000 and 1000x1000, checks the fixed 1:1 detail scales, and writes
`NATIVE_SCALING_CHECK PASS` on success. It does not exercise plugin UI or DXF.
The launcher also accepts `-FixturePath` beneath this repository's `x64`.

Scale selection tests check known reductions/enlargements, floating-point
boundaries, invalid inputs, readable ratio formatting and 12,001 limits for
monotonicity, fitting bounds and the maximum 10% preference for familiar ratios.
The measured-template regression checks that 600x600 uses 1:7 and 4500x3000
uses 1:35 while maintaining the original clearances and projection alignment.

`annotation_probe.vcxproj` checks the shared annotation/frame correction against
Creo 8 itself. Build Release/x64, copy `hook_on_2000_3000.drw.1` and its latest
`hook_on.prt.*` into `x64/AnnotationValidation`, then run
`tools/start_annotation_probe.ps1`. It starts and ends its own Creo session,
reads view-note envelopes, runs the production `drawing_annotations::Fit`, and
saves a new drawing revision and `annotations_fixed.pdf` inside that directory.
Use a fresh copy when comparing changes: Creo retrieves the newest DRW revision.
The optional `-FixturePath` selects another directory beneath this repo's `x64`.
The native session's fonts/colors can differ from the user's running Creo.

Frame contract tests cover all four edges, multiline envelopes, parent movement,
unchanged unaffected views, preserved symbolic text, idempotence, API failures,
post-move collisions, and rejection before saving/exporting an unplaceable drawing.

`../tools/build_and_test.ps1` builds the plugin and runs `panel_drawings_tests`.
These are deterministic contract tests compiled with the real Creo 8 headers.
They do not start Creo. Coverage includes the measured five-view template,
25 width/height combinations, 100 sequential instances and injected API failures.
The UI simulation also checks selected subsets, checkbox state independent of
row highlighting, all/clear actions, cancellation, empty choices, dialog setup
failures and re-entry while the native modal dialog would be open.
PDF coverage checks folder cancellation before model retrieval, exact output
paths, option lifetime, successful export ordering and continued batching after
an injected PDF write error.
DXF coverage verifies that `flat_to_dxf` receives the matching `_FLAT` model,
exports the regenerated current sheet to the exact `.dxf` path, never saves the
temporary drawing, keeps session bounds, and cleans up after template/export errors.

`selector_smoke.vcxproj` builds a separate native construction check. Run its
executable with the full path to `native_launchers/start_graphics.cmd`, using the
Creo 8 runtime environment (`PRO_COMM_MSG_EXE` and the runtime library PATH).
It starts its own Creo session, creates a resource-free dialog, adds the selector's
widgets and checks the checkbox state API, then destroys the dialog and ends its
session. It loads no model and creates no drawing. Results are written to stdout.
This native check has passed in Creo 8.0.12.0.

`creo_probe.cpp` is a separate native diagnostic client preserved from development.
It targets the original workstation paths under
`C:\project_C++\plagin\hook_on_plagin` and Creo 8.0.12.0. It is not part of the
normal build/test script. To reproduce that diagnostic environment:

1. Build `creo_probe.vcxproj` with Visual Studio 2019 for Release/x64.
2. Copy `examples/hook_on/input` contents to `x64/CreoValidation`.
3. Create `x64/CreoValidation/plugin`, copy `text` and `config` directories into
   it, and ensure the setting `TEMPLATE HOOK_ON_1200_600` is present.
4. Run `tools/start_creo_probe.ps1` explicitly for model/template inspection.
   Its `-RunPlugin` switch starts a graphical session and requests loading the
   production DLL; Creo may ask the user to approve that DLL.

The client starts and closes its own Creo session and writes diagnostics in the
copied fixture directory. It uses absolute paths in `RunPlugin`; adjust those
paths if the repository is installed elsewhere. The launcher scripts are saved
in `native_launchers`. No SDK libraries or PTC documentation are bundled here.
