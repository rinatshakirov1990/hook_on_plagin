# Tests and local Creo diagnostics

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
