# panel_drawings

Creo 8 Pro/TOOLKIT DLL that creates drawings for manually selected non-flat
instances of the active generic panel model.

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

When the command starts, the plugin shows a multiple-selection dialog containing
the normal Family Table instances. Nothing is selected by default. Select the
required rows (or use **Select all**) and press **Create**. The plugin skips
flat-state rows and processes only the selected normal instances. For each one
it retrieves both the normal and matching flat models, creates `<instance>.drw`,
replaces the generic models in the template, regenerates every sheet, fits every
view inside its original template zone, and saves the drawing in the current
Creo working directory.

## View fitting

Before model replacement, the plugin records the outline and center of every
template view. After replacement it fits each root view and its projection
group to the available layout area. Oversized views are reduced; undersized
projection groups may use up to 150 percent of the template view's dominant
extent so they fill nearby whitespace. A small scale probe determines which
outlines actually follow the root scale. Projection children keep their
relative positions while detail views return to their template centers, and
the final layout is checked for overlaps. Creo requires these operations in
the active drawing window, so drawings are finalized one by one through an
event-loop callback after the command returns.

## Build

Use Visual Studio 2019 Build Tools (`v142`) for x64:

```bat
"C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\MSBuild\Current\Bin\MSBuild.exe" panel_drawings.sln /p:Configuration=Release /p:Platform=x64 /m
```

The output is `x64\Release\panel_drawings.dll`.

## Register in Creo

The included `protk.dat` and `config.pro` already use the short ASCII path for
this checkout. Add the line from `config.pro` to the `config.pro` file loaded by
Creo, or start Creo from this directory after configuring Creo to read it.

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

Rows that Creo identifies as flat states are logged separately as skipped.
