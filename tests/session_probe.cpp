// Read-only diagnosis of an existing Creo session, or an isolated copied model.
// Never saves models or changes the user's session. Only ends a session it starts.
#include <ProToolkit.h>
#include <ProCore.h>
#include <ProMdl.h>
#include <ProDrawing.h>
#include <ProFamtable.h>
#include <ProFaminstance.h>
#include <ProSheetmetal.h>
#include <ProArray.h>
#include <ProUtil.h>
#include <ProWindows.h>
#include <cstdio>
#include <clocale>

static ProError Row(ProFaminstance* instance, ProError status, ProAppData)
{
    if (status != PRO_TK_NO_ERROR) return status;
    ProBoolean flat = PRO_B_FALSE;
    const ProError flat_err = ProFaminstanceIsFlatState(instance, &flat);
    printf("INSTANCE %ls flat_status=%d is_flat=%d\n", instance->name, flat_err, flat);
    return PRO_TK_NO_ERROR;
}

static void Inspect(ProMdl model)
{
    ProName name = {}; ProMdlType type = PRO_MDL_UNUSED; int window = -1;
    printf("NAME status=%d\n", ProMdlNameGet(model, name));
    printf("TYPE status=%d\n", ProMdlTypeGet(model, &type));
    printf("MODEL name=%ls type=%d\n", name, type);
    const ProError window_err = ProMdlWindowGet(model, &window);
    printf("MODEL_WINDOW status=%d id=%d\n", window_err, window);
    if (type != PRO_MDL_PART && type != PRO_MDL_ASSEMBLY) return;
    ProFamtable table = {};
    const ProError init = ProFamtableInit(model, &table);
    printf("FAMILY_INIT status=%d\n", init);
    if (init == PRO_TK_NO_ERROR)
    {
        printf("FAMILY_CHECK status=%d\n", ProFamtableCheck(&table));
        printf("FAMILY_VISIT status=%d\n", ProFamtableInstanceVisit(&table, Row, nullptr, nullptr));
    }
    ProMdl generic = nullptr;
    const ProError generic_err = ProFaminstanceGenericGet(model, PRO_B_TRUE, &generic);
    if (generic_err == PRO_TK_NO_ERROR && generic) ProMdlNameGet(generic, name);
    printf("IMMEDIATE_GENERIC status=%d name=%ls\n", generic_err,
        generic_err == PRO_TK_NO_ERROR && generic ? name : L"");
}

int main(int argc, char** argv)
{
    setlocale(LC_ALL, "");
    char empty[] = ""; ProBoolean random = PRO_B_FALSE; ProProcessHandle handle = {};
    const bool own_session = argc == 3;
    ProError err = own_session ? ProEngineerStart(argv[1], empty) :
        ProEngineerConnect(empty, empty, empty, empty, PRO_B_FALSE, 10, &random, &handle);
    printf("CONNECT status=%d random=%d\n", err, random); fflush(stdout);
    if (err != PRO_TK_NO_ERROR) return 2;
    ProPath directory = {};
    err = ProDirectoryCurrentGet(directory);
    printf("DIRECTORY status=%d path=%ls\n", err, directory);
    int window = -1;
    err = ProWindowCurrentGet(&window);
    printf("CURRENT_WINDOW status=%d id=%d\n", err, window);
    ProMdl current = nullptr;
    if (own_session)
    {
        ProFamilyMdlName name = {};
        ProStringToWstring(name, argv[2]);
        err = ProMdlnameRetrieve(name, PRO_MDLFILE_PART, &current);
    }
    else err = ProMdlCurrentGet(&current);
    printf("CURRENT_MODEL status=%d\n", err);
    if (err == PRO_TK_NO_ERROR && current)
    {
        Inspect(current);
        ProMdlType type = PRO_MDL_UNUSED;
        if (ProMdlTypeGet(current, &type) == PRO_TK_NO_ERROR && type == PRO_MDL_DRAWING)
        {
            ProSolid* solids = nullptr;
            err = ProDrawingSolidsCollect(reinterpret_cast<ProDrawing>(current), &solids);
            printf("DRAWING_SOLIDS status=%d\n", err);
            int count = 0;
            if (solids && ProArraySizeGet(reinterpret_cast<ProArray>(solids), &count) == PRO_TK_NO_ERROR)
                for (int i = 0; i < count; ++i) Inspect(reinterpret_cast<ProMdl>(solids[i]));
            if (solids) ProArrayFree(reinterpret_cast<ProArray*>(&solids));
        }
    }
    err = own_session ? ProEngineerEnd() : ProEngineerDisconnect(&handle, 10);
    printf("%s status=%d\n", own_session ? "END" : "DISCONNECT", err);
    return err == PRO_TK_NO_ERROR ? 0 : 3;
}
