# panel_drawings

Creo 8 Pro/TOOLKIT DLL that creates one drawing for each selected main
instance of the active generic panel model, exports it to PDF, and exports its
flat pattern to DXF for laser cutting.

[Инструкция по использованию на русском](docs/USAGE_RU.md).

## Clone and run on another computer

The repository includes the current DLL in **`bin/creo8/panel_drawings.dll`**,
including instance selection, readable view scales, annotation placement, PDF export
and clean flat-pattern DXF export. A normal `git clone` downloads it along with the
code, messages, test model, template and example drawings. Compilation is optional.

```text
git clone https://github.com/rinatshakirov1990/hook_on_plagin.git
cd hook_on_plagin
setup.bat
```

Setup prepares the paths for this checkout and detects Creo 8. Then use
`start_creo_with_plugin.bat` or register the generated `protk.dat` in Creo 8.
See [working-computer setup](docs/WORK_COMPUTER_RU.md) for custom installation
paths and [HANDOFF.md](HANDOFF.md) for the current development state.

Verified in Creo 8.0.12.0: five supplied instances processed successfully in
26.544 seconds, with the user confirming the resulting drawings. The checked
model, template and outputs are preserved in [examples/hook_on](examples/hook_on/README.md).
That earlier verified DLL remains in the GitHub release `creo8-bounded-zones-v2`.
The current bundled DLL includes the September 21 fixes: suffix-based instance
pairing even when Creo marks folded rows as flat-state, visible startup errors,
readable view scales, detail-callout placement and DXF annotation cleanup.
Its checksum and precise validation
status are in [bin/creo8/build-info.json](bin/creo8/build-info.json).

## Required model and template setup

1. The current Creo model must be the generic part or assembly with a Family
   Table.
2. Each main instance must have a matching row in the same Family Table named
   `<main instance><FLAT_SUFFIX>`. The default suffix is `_FLAT`. This row must
   contain the corresponding flat geometry. Pairing uses names: Creo's flat-state
   metadata can also be set on folded rows and is not used to exclude them.
3. The prepared drawing template must contain both drawing models:
   - the active generic model, for all bent-panel views, sections, and details;
   - the generic flat state named `<generic><FLAT_SUFFIX>`, for the flat view.
4. Arrange all required views, sections/details A, B, and C, dimensions, notes,
   and model parameters in the template. The plugin preserves those view zones
   and only replaces the two drawing models.
5. Provide a second drawing template for laser cutting. Its default name is
   `flat_to_dxf`; it should contain only the flat-pattern view, without a frame,
   format or other drawing geometry. The plugin supplies each matching `_FLAT`
   instance as this template's drawing model.

Set the real template name in `config\panel_drawings.cfg`, without `.drw`:

```text
TEMPLATE MY_PANEL_TEMPLATE
DXF_TEMPLATE flat_to_dxf
FLAT_SUFFIX _FLAT
```

The command opens a check-list of normal instances, initially unchecked. Choose
individual instances or use **Select all**, then click **Create drawings, PDF and DXF**.
**Clear selection** unchecks every row; **Cancel** or the window close button
returns without retrieving models or creating drawings. Flat rows are hidden;
the matching flat model is retrieved automatically for each chosen instance.
The selected count is shown, and creation is disabled while it is zero.

After confirming the instances, choose the PDF and DXF output folder in Creo's standard
directory browser. Cancelling that browser stops the command before any models
are retrieved. The folder is selected once per batch. Each successful drawing
save is followed by a 2D PDF export named `<instance>.pdf`. The plugin then
creates a temporary drawing from `DXF_TEMPLATE` and the matching flat instance,
exports its current sheet to model space as `<instance>.dxf`, and erases the
temporary drawing without saving it. Notes (including bend labels and leaders),
symbols and shown drawing/model dimensions are hidden before regeneration/export.
If cleanup fails, that DXF is not exported and the batch continues. The normal
DRW and PDF keep their annotations. The PDF viewer is not opened automatically.

The selector creates its controls directly through the Creo 8 API; it does not
load a `.res` file. Translated strings are in `text/russian/panel_drawings.txt`
and `text/usascii/panel_drawings.txt`. Keep these message files with the DLL's
registered `TEXT_DIR`. UI failures display an error and are logged with the failed
operation. The published
`creo8-bounded-zones-v2` release predates this selector.

The plugin first collects only instance names, and starts work only after the
choice and export folder are confirmed. It processes selected instances
in family-table order, one normal/flat pair at a time: create `<instance>.drw`, activate its window, replace
the two template models, fit the views, save in the current Creo working
directory, export PDF, and export the flat-pattern DXF to the selected folder.
It then returns to the source model, closes and erases generated temporary data,
and erases the two instances only if this job loaded them. Each erase
finishes through the Creo event loop before the next operation begins.

Existing drawings in session or in the working directory are skipped before
retrieving models. Previously loaded instances are kept. Missing flat states
are reported and skipped. Template, layout, or save errors stop the batch and
retain the incomplete drawing in session for inspection; it is not saved as a
successful result. A cleanup failure stops the batch before it loads more models.
A PDF export error is logged and the batch continues because the Creo drawing is
already saved.
A DXF template or export error is also logged without removing the saved drawing
or PDF, and later selected instances continue.

## View fitting

Before model replacement, the plugin records the outline, center and parent
relationships of each view. It assigns non-overlapping rectangular zones near
the original views, limited by the template's drawing footprint and neighbouring
views. The desired gap is 20 logical screen units, or the original gap when it is
smaller. Each zone's expansion is bounded to avoid using unrelated blank areas.

Both width and height constrain the common scale of a root and its projections.
The selected scale is rounded down to a readable value (for example, 1:5, 1:10,
1:20, 1:40). Fixed-scale detail views are identified by a small scale probe.
Parent views are positioned before their children; projection alignment is
preserved. Actual regenerated outlines are checked against the zones before
saving. This does not perform individual dimension/note collision detection.

Each sheet is selected before regeneration and view editing, in the active drawing
window. View handles are resolved again after replacing models. Independent root
scales are probed together, with one regeneration per stage. The log identifies
this layout algorithm as `bounded_zones_v2`.

## Build

Use Visual Studio 2019 (`v142`) and the **Creo 8** Toolkit SDK for x64.
On this computer Visual Studio 2019 Community and Creo 8.0.12.0 are installed:

```powershell
.\tools\build_and_test.ps1
```

The script builds `x64\Release\panel_drawings.dll` and runs the contract tests
against simulated Toolkit functions with the real Creo 8 headers. `-MSBuildPath`
and `-CreoCommonFiles` can override the installation paths. These tests do not
launch Creo or verify real geometry; see [validation notes](docs/VALIDATION.md).

## Register in Creo

Run `setup.bat` after cloning to create `protk.dat` and `config.pro` for the
current checkout. These generated local files are ignored by Git. For development,
use `tools/setup_local.ps1 -UseLocalBuild` to load the newly compiled DLL from
`x64/Release`; the default loads the bundled DLL from `bin/creo8`.
`TEXT_DIR` must point to the repository root, the directory containing `text`
and `config`. The DLL obtains this path with `ProToolkitApplTextPathGet` and reads
`config\panel_drawings.cfg` and writes `panel_drawings.log` there.

Register `protk.dat` using Creo 8's auxiliary applications dialog, or add the line
from `config.pro` to the configuration read by Creo 8. `start_creo_with_plugin.bat`
uses the locally generated launcher for the detected Creo 8 installation. Before running the command,
set the real template name, open the generic model, and choose the drawing output
working directory. The template must be available to Creo's model search.

The command appears under **Applications** and is also designated for Ribbon
customization. In a Russian Creo session its label is **Создать чертежи панелей**.

## Log results

The log is `panel_drawings.log`. Each normal instance ends with one result:

```text
DRAWING_CREATED
DRAWING_EXISTS
FLAT_NOT_FOUND
CREATE_ERROR
REGEN_OR_SAVE_ERROR
```

Each export attempt adds `PDF_EXPORTED`/`PDF_EXPORT_ERROR` and
`DXF_EXPORTED`/`DXF_CREATE_ERROR`/`DXF_EXPORT_ERROR`. `BATCH_BEGIN` records
both output directories, while `BATCH_END` includes PDF and DXF counters.
Both records include counters and elapsed
time. `ITEM_BEGIN`/`ITEM_END`, `TIMING`, `REGEN`, and `CLEANUP` show progress and API
statuses. `MEMORY` reports process private memory and working set between items.
Flat rows are excluded from the job count. All Toolkit calls run on Creo's thread;
the plugin does not process models on background worker threads.
