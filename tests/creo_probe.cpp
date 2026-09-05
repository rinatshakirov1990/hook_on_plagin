// Run only in an isolated directory containing copies of the Creo test data.
#include <ProToolkit.h>
#include <ProCore.h>
#include <ProMdl.h>
#include <ProArray.h>
#include <ProDrawing.h>
#include <ProDrawingView.h>
#include <ProFamtable.h>
#include <ProFaminstance.h>
#include <ProSheetmetal.h>
#include <ProUtil.h>
#include <ProToolkitDll.h>
#include <ProMenu.h>
#include <ProWindows.h>
#include <ProPDF.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include <thread>
#include <chrono>

static std::vector<std::wstring> normal_names;

static ProError Report(const char* operation, ProError status)
{
    printf("%s status=%d\n", operation, status);
    fflush(stdout);
    return status;
}

static ProError Instance(ProFaminstance* instance, ProError status, ProAppData)
{
    if (status != PRO_TK_NO_ERROR) return status;
    ProBoolean flat = PRO_B_FALSE;
    const ProError err = ProFaminstanceIsFlatState(instance, &flat);
    printf("INSTANCE name=%ls flat=%d status=%d\n", instance->name, flat, err);
    if (err == PRO_TK_NO_ERROR && !flat) normal_names.emplace_back(instance->name);
    fflush(stdout);
    return PRO_TK_NO_ERROR;
}

static bool ActivateModel(ProMdl model)
{
    ProMdlName name = {};
    ProName short_name = {};
    ProMdlType type = PRO_MDL_UNUSED;
    ProMdlNameGet(model, short_name);
    wcscpy_s(name, short_name);
    ProMdlTypeGet(model, &type);
    int window = -1;
    if (Report("CREATE_WINDOW", ProObjectwindowMdlnameCreate(name, static_cast<ProType>(type), &window)) != PRO_TK_NO_ERROR ||
        Report("DISPLAY", ProMdlDisplay(model)) != PRO_TK_NO_ERROR ||
        Report("ACTIVATE", ProWindowActivate(window)) != PRO_TK_NO_ERROR) return false;
    for (int attempt = 0; attempt < 30; ++attempt)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        ProMdl current = nullptr;
        if (ProMdlCurrentGet(&current) == PRO_TK_NO_ERROR && current == model) return true;
    }
    return false;
}

static void ExportDrawing(ProMdl drawing, const std::wstring& filename)
{
    if (!ActivateModel(drawing)) return;
    ProPath directory = {}, output = {};
    ProDirectoryCurrentGet(directory);
    swprintf_s(output, L"%ls\\%ls.pdf", directory, filename.c_str());
    ProPDFOptions options = nullptr;
    if (ProPDFoptionsAlloc(&options) != PRO_TK_NO_ERROR) return;
    Report("EXPORT_PDF", ProPDFExport(drawing, output, options));
    ProPDFoptionsFree(options);
}

static int RunPlugin(ProMdl source, ProMdl drawing_template)
{
    ExportDrawing(drawing_template, L"template_preview");
    if (!ActivateModel(source)) return 4;
    ProName app_name = L"panel_drawings_validation";
    ProCharPath dll = "C:\\project_C++\\plagin\\hook_on_plagin\\x64\\Release\\panel_drawings.dll";
    ProCharPath text_dir = "C:\\project_C++\\plagin\\hook_on_plagin\\x64\\CreoValidation\\plugin";
    ProToolkitDllHandle handle = nullptr;
    ProError user_status = PRO_TK_NO_ERROR;
    ProPath message = {};
    const ProError load = ProToolkitDllLoad(app_name, dll, text_dir, PRO_B_FALSE, &handle, &user_status, message);
    Report("LOAD_PLUGIN", load);
    printf("INITIALIZE status=%d message=%ls\n", user_status, message);
    fflush(stdout);
    if (load != PRO_TK_NO_ERROR) return 5;
    wchar_t macro[] = L"~ Command `PanelDrawingsCreate`;";
    if (Report("COMMAND", ProMacroLoad(macro)) != PRO_TK_NO_ERROR) return 6;
    // Return to Creo's interactive loop; the real DLL owns its callback queue.
    bool finished = false;
    for (int second = 0; second < 900; ++second)
    {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        FILE* log = nullptr;
        fopen_s(&log, "plugin\\panel_drawings.log", "r");
        if (log != nullptr)
        {
            char line[2048] = {};
            while (fgets(line, sizeof(line), log) != nullptr)
                if (strstr(line, "BATCH_END") != nullptr)
                {
                    printf("%s", line);
                    finished = true;
                }
            fclose(log);
        }
        if (finished) break;
    }
    if (!finished) { printf("BATCH_TIMEOUT\n"); return 7; }
    for (const auto& instance : normal_names)
    {
        ProFamilyMdlName name = {};
        wcscpy_s(name, instance.c_str());
        ProMdl drawing = nullptr;
        const ProError err = ProMdlnameRetrieve(name, PRO_MDLFILE_DRAWING, &drawing);
        printf("RESULT_DRAWING name=%ls status=%d\n", name, err);
        fflush(stdout);
        if (err == PRO_TK_NO_ERROR) ExportDrawing(drawing, instance);
    }
    return 0;
}

int main(int argc, char** argv)
{
    if (argc < 2) { fprintf(stderr, "Usage: creo_probe <launcher.cmd>\n"); return 1; }
    char* command = argv[1];
    printf("STARTING %s\n", command);
    fflush(stdout);
    char text_path[] = "";
    if (Report("START", ProEngineerStart(command, text_path)) != PRO_TK_NO_ERROR) return 1;

    int result = 0;
    ProFamilyMdlName name = L"hook_on_1200_600";
    ProMdl model = nullptr;
    if (Report("RETRIEVE_PART", ProMdlnameRetrieve(name, PRO_MDLFILE_PART, &model)) != PRO_TK_NO_ERROR)
        result = 2;
    else
    {
        ProFamtable table = {};
        if (Report("FAMILY_INIT", ProFamtableInit(model, &table)) == PRO_TK_NO_ERROR)
            Report("FAMILY_VISIT", ProFamtableInstanceVisit(&table, Instance, nullptr, nullptr));
    }

    ProMdl drawing_model = nullptr;
    if (Report("RETRIEVE_DRAWING", ProMdlnameRetrieve(name, PRO_MDLFILE_DRAWING, &drawing_model)) != PRO_TK_NO_ERROR)
        result = 3;
    else
    {
        ProDrawing drawing = reinterpret_cast<ProDrawing>(drawing_model);
        int sheets = 0;
        Report("SHEETS", ProDrawingSheetsCount(drawing, &sheets));
        printf("DRAWING sheets=%d\n", sheets);
        ProSolid* solids = nullptr;
        if (Report("SOLIDS", ProDrawingSolidsCollect(drawing, &solids)) == PRO_TK_NO_ERROR)
        {
            int count = 0;
            ProArraySizeGet(reinterpret_cast<ProArray>(solids), &count);
            for (int i = 0; i < count; ++i)
            {
                ProName solid_name = {};
                ProMdlNameGet(reinterpret_cast<ProMdl>(solids[i]), solid_name);
                printf("DRAWING_MODEL name=%ls\n", solid_name);
            }
            ProArray array = reinterpret_cast<ProArray>(solids);
            ProArrayFree(&array);
        }
        ProView* views = nullptr;
        if (Report("VIEWS", ProDrawingViewsCollect(drawing, &views)) == PRO_TK_NO_ERROR)
        {
            int count = 0;
            ProArraySizeGet(reinterpret_cast<ProArray>(views), &count);
            for (int i = 0; i < count; ++i)
            {
                int id = 0, sheet = 0;
                ProViewType type = PRO_VIEW_GENERAL;
                ProPoint3d outline[2] = {};
                double scale = 0;
                ProDrawingViewIdGet(drawing, views[i], &id);
                ProDrawingViewSheetGet(drawing, views[i], &sheet);
                ProDrawingViewTypeGet(drawing, views[i], &type);
                ProDrawingViewScaleGet(drawing, views[i], &scale);
                const ProError err = ProDrawingViewOutlineGet(drawing, views[i], outline);
                printf("VIEW id=%d sheet=%d type=%d scale=%.8f outline_status=%d box=%.3f,%.3f,%.3f,%.3f\n",
                    id, sheet, type, scale, err, outline[0][0], outline[0][1], outline[1][0], outline[1][1]);
            }
            ProArray array = reinterpret_cast<ProArray>(views);
            ProArrayFree(&array);
        }
    }
    fflush(stdout);
    if (argc > 2 && strcmp(argv[2], "run") == 0 && result == 0)
        result = RunPlugin(model, drawing_model);
    Report("END", ProEngineerEnd()); // This program ends only the session it started.
    return result;
}
