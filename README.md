# panel_drawings

Creo 8 Pro/TOOLKIT DLL that creates one drawing for every non-flat instance of
the active generic panel model.

[Инструкция по использованию на русском](docs/USAGE_RU.md).

Verified in Creo 8.0.12.0: five supplied instances processed successfully in
26.544 seconds, with the user confirming the resulting drawings. The checked
model, template and outputs are preserved in [examples/hook_on](examples/hook_on/README.md).
The prebuilt working DLL is distributed with the GitHub release
`creo8-bounded-zones-v2`; validation details and its checksum are in
[docs/VALIDATION.md](docs/VALIDATION.md).

## Required model and template setup

1. The current Creo model must be the generic part or assembly with a Family
   Table.
2. Each normal instance must have a sheet-metal flat-state instance named as
   `<normal instance><FLAT_SUFFIX>`. The default suffix is `_FLAT`.
3. The prepared drawing template must contain both drawing models:
   - the active generic model, for all bent-panel views, sections, and details;
   - the generic flat state named `<generic><FLAT_SUFFIX>`, for the flat view.
4. Arrange all required views, sections/details A, B, and C, dimensions, notes,
   and model parameters in the template. The plugin preserves those view zones
   and only replaces the two drawing models.

Set the real template name in `config\panel_drawings.cfg`, without `.drw`:

```text
TEMPLATE MY_PANEL_TEMPLATE
FLAT_SUFFIX _FLAT
```

The plugin first collects only the names of non-flat rows. It processes one
normal/flat pair at a time: create `<instance>.drw`, activate its window, replace
the two template models, fit the views, and save in the current Creo working
directory. It then returns to the source model, closes and erases the generated
drawing, and erases the two instances only if this job loaded them. Each erase
finishes through the Creo event loop before the next operation begins.

Existing drawings in session or in the working directory are skipped before
retrieving models. Previously loaded instances are kept. Missing flat states
are reported and skipped. Template, layout, or save errors stop the batch and
retain the incomplete drawing in session for inspection; it is not saved as a
successful result. A cleanup failure stops the batch before it loads more models.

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

This local checkout has `protk.dat` and `config.pro` prepared for
`C:\project_C++\plagin\hook_on_plagin`. They are ignored by Git; on another
computer copy `protk.dat.sample` and `config.pro.sample` and update the paths.
`TEXT_DIR` must point to the repository root, the directory containing `text`
and `config`. The DLL obtains this path with `ProToolkitApplTextPathGet` and reads
`config\panel_drawings.cfg` and writes `panel_drawings.log` there.

Register `protk.dat` using Creo 8's auxiliary applications dialog, or add the line
from `config.pro` to the configuration read by Creo 8. `start_creo_with_plugin.bat`
starts the installed Creo 8.0.12.0 from this directory. Before running the command,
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

`BATCH_BEGIN`/`BATCH_END` record the source, output directory, counters and elapsed
time. `ITEM_BEGIN`/`ITEM_END`, `TIMING`, `REGEN`, and `CLEANUP` show progress and API
statuses. `MEMORY` reports process private memory and working set between items.
Flat rows are excluded from the job count. All Toolkit calls run on Creo's thread;
the plugin does not process models on background worker threads.
