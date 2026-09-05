// Native UI construction check. Starts its own Creo 8 session, loads no models,
// creates/destroys the selector controls, and closes only that test session.
#include <ProToolkit.h>
#include <ProCore.h>
#include <ProUIDialog.h>
#include <ProUIList.h>
#include <ProUILabel.h>
#include <ProUILayout.h>
#include <ProUIPushbutton.h>
#include <cstdio>

static bool Check(const char* step, ProError result)
{
    printf("%s status=%d\n", step, result);
    fflush(stdout);
    return result == PRO_TK_NO_ERROR;
}

static ProUIGridopts Grid(int row, int column, bool resize)
{
    ProUIGridopts grid;
    PRO_UI_GRIDOPTS_DEFAULT(grid);
    grid.row = row;
    grid.column = column;
    grid.vert_resize = resize ? PRO_B_TRUE : PRO_B_FALSE;
    grid.top_offset = grid.bottom_offset = 6;
    grid.left_offset = grid.right_offset = 8;
    return grid;
}

static bool Populate(char* dialog)
{
    ProUIGridopts grid = Grid(0, 0, false);
    if (!Check("ADD_INSTRUCTION", ProUIDialogLabelAdd(dialog, "instruction", &grid))) return false;
    grid = Grid(1, 0, true);
    if (!Check("ADD_LIST", ProUIDialogListAdd(dialog, "instances", &grid))) return false;
    grid = Grid(2, 0, false);
    if (!Check("ADD_COUNT", ProUIDialogLabelAdd(dialog, "selection_count", &grid))) return false;
    grid = Grid(3, 0, false);
    if (!Check("ADD_BUTTON_LAYOUT", ProUIDialogLayoutAdd(dialog, "selection_buttons", &grid))) return false;
    const char* names[] = {"select_all", "select_none", "create", "cancel"};
    const wchar_t* labels[] = {L"Select all", L"Clear selection", L"Create drawings", L"Cancel"};
    for (int column = 0; column < 4; ++column)
    {
        grid = Grid(0, column, false);
        if (!Check(names[column], ProUILayoutPushbuttonAdd(dialog, "selection_buttons", const_cast<char*>(names[column]), &grid)) ||
            !Check("BUTTON_LABEL", ProUIPushbuttonTextSet(dialog, const_cast<char*>(names[column]), const_cast<wchar_t*>(labels[column])))) return false;
    }
    if (!Check("TITLE", ProUIDialogTitleSet(dialog, L"Panel selection UI check")) ||
        !Check("HINT", ProUILabelTextSet(dialog, "instruction", L"Check instances to draw.")) ||
        !Check("COUNT", ProUILabelTextSet(dialog, "selection_count", L"Selected: 1 / 2")) ||
        !Check("WIDTH", ProUIListMincolumnsSet(dialog, "instances", 42)) ||
        !Check("MIN_ROWS", ProUIListMinrowsSet(dialog, "instances", 6)) ||
        !Check("ROWS", ProUIListVisiblerowsSet(dialog, "instances", 12)) ||
        !Check("STYLE", ProUIDialogDialogstyleSet(dialog, PROUIDIALOGSTYLE_APPLICATION_MODAL)) ||
        !Check("CHECK_LIST", ProUIListListtypeSet(dialog, "instances", PROUILISTTYPE_CHECk)) ||
        !Check("MULTIPLE", ProUIListSelectionpolicySet(dialog, "instances", PROUISELPOLICY_MULTIPLE))) return false;
    char id0[] = "instance_0", id1[] = "instance_1";
    char* ids[] = {id0, id1};
    wchar_t label0[] = L"HOOK_ON_600_300", label1[] = L"HOOK_ON_600_600";
    wchar_t* rows[] = {label0, label1};
    if (!Check("NAMES", ProUIListNamesSet(dialog, "instances", 2, ids)) ||
        !Check("LABELS", ProUIListLabelsSet(dialog, "instances", 2, rows)) ||
        !Check("UNCHECK", ProUIListStateSet(dialog, "instances", id0, PROUI_UNSET)) ||
        !Check("CHECK", ProUIListStateSet(dialog, "instances", id1, PROUI_SET))) return false;
    ProUIMixedState state0 = PROUI_MIXED, state1 = PROUI_MIXED;
    if (!Check("READ_UNCHECKED", ProUIListStateGet(dialog, "instances", id0, &state0)) ||
        !Check("READ_CHECKED", ProUIListStateGet(dialog, "instances", id1, &state1))) return false;
    printf("CHECK_STATES unchecked=%d checked=%d\n", state0, state1);
    return state0 == PROUI_UNSET && state1 == PROUI_SET;
}

int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    printf("STARTING_NATIVE_UI_CHECK\n"); fflush(stdout);
    char text_path[] = "";
    if (!Check("START", ProEngineerStart(argv[1], text_path))) return 2;
    char dialog[] = "panel_selector_smoke";
    bool success = Check("CREATE_WITHOUT_RESOURCE", ProUIDialogCreate(dialog, nullptr));
    if (success)
    {
        success = Populate(dialog);
        success = Check("DESTROY", ProUIDialogDestroy(dialog)) && success;
    }
    printf("NATIVE_UI_CHECK %s\n", success ? "PASS" : "FAIL"); fflush(stdout);
    Check("END", ProEngineerEnd());
    return success ? 0 : 3;
}
