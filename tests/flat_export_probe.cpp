// Native before/after export on copies of the user's flat_to_dxf and HOOK_ON.
#define PANEL_DRAWINGS_NATIVE_PROBE
#include "../src/panel_drawings.cpp"
#include <ProCore.h>
#include <thread>
#include <stdexcept>

static void Require(ProError status, const char* operation)
{
    printf("%s status=%d\n", operation, status); fflush(stdout);
    if (status != PRO_TK_NO_ERROR) throw std::runtime_error(operation);
}

static void Export(ProDrawing drawing, const std::wstring& name)
{
    ProPath directory = {}, output = {};
    Require(ProDirectoryCurrentGet(directory), "DIRECTORY");
    swprintf_s(output, L"%ls\\%ls.dxf", directory, name.c_str());
    Require(Pro2dExport(PRO_DXF_FILE, output, reinterpret_cast<ProMdl>(drawing), nullptr), "DXF");
}

int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    char text[] = "";
    if (ProEngineerStart(argv[1], text) != PRO_TK_NO_ERROR) return 2;
    int result = 0;
    try
    {
        ProFamilyMdlName generic_name = L"hook_on";
        ProMdl source = nullptr;
        Require(ProMdlnameRetrieve(generic_name, PRO_MDLFILE_PART, &source), "GENERIC");
        ProFamtable table = {};
        Require(ProFamtableInit(source, &table), "FAMILY_TABLE");
        for (const wchar_t* size : {L"300_600", L"900_1600", L"2000_3000", L"1000_1000"})
        {
            printf("NATIVE_ITEM %ls\n", size); fflush(stdout);
            ProName instance_name = {};
            swprintf_s(instance_name, L"HOOK_ON_%ls_FLAT", size);
            ProFaminstance instance = {};
            Require(ProFaminstanceInit(instance_name, &table, &instance), "INSTANCE_INIT");
            ProMdl flat = nullptr;
            Require(ProFaminstanceRetrieve(&instance, &flat), "INSTANCE_RETRIEVE");
            ProMdlName name = {}, template_name = L"flat_to_dxf";
            swprintf_s(name, L"clean_%ls", size);
            ProMdlnameShortdata model_data = {};
            FillModelShortData(flat, instance_name, &model_data);
            ProDrawing drawing = nullptr;
            ProDwgcreateErrs errors = nullptr;
            const ProError created = ProDrawingFromTemplateCreate(name, template_name, &model_data,
                PRODWGCREATE_WRITE_ERRORS_TO_FILE, &drawing, &errors);
            if (errors) ProDwgcreateErrsFree(&errors);
            Require(created, "CREATE");
            ProMdl model = reinterpret_cast<ProMdl>(drawing);
            int window = -1;
            Require(ProObjectwindowMdlnameCreate(name, PRO_DRAWING, &window), "WINDOW");
            Require(ProMdlDisplay(model), "DISPLAY");
            Require(ProWindowActivate(window), "ACTIVATE");
            bool active = false;
            for (int attempt = 0; attempt < 50; ++attempt)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (IsActiveModel(model, window)) { active = true; break; }
            }
            if (!active) throw std::runtime_error("ACTIVATION_TIMEOUT");
            int sheet = 0;
            Require(ProDrawingCurrentSheetGet(drawing, &sheet), "SHEET");
            Require(ProDwgSheetRegenerate(drawing, sheet), "REGEN_BEFORE");
            Export(drawing, std::wstring(L"before_") + size);
            Require(flat_export_cleanup::Clean(drawing, sheet, stdout), "CLEAN");
            Require(ProDwgSheetRegenerate(drawing, sheet), "REGEN_AFTER");
            Export(drawing, std::wstring(L"after_") + size);
            Require(flat_export_cleanup::Clean(drawing, sheet, stdout), "CLEAN_REPEAT");
            Require(ProDwgSheetRegenerate(drawing, sheet), "REGEN_REPEAT");
            Export(drawing, std::wstring(L"repeat_") + size);
            printf("NATIVE_ITEM_PASS %ls\n", size); fflush(stdout);
        }
        puts("NATIVE_FLAT_EXPORT_CHECK PASS");
    }
    catch (const std::exception& error)
    {
        printf("NATIVE_FLAT_EXPORT_CHECK FAIL %s\n", error.what());
        result = 3;
    }
    printf("END status=%d\n", ProEngineerEnd());
    return result;
}
