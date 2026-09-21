// Native check of the production layout on copies of HOOK_ON in an isolated folder.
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

static ProMdl RetrieveInstance(ProFamtable& table, const std::wstring& name)
{
    ProName instance_name = {};
    CopyWide(instance_name, name);
    ProFaminstance instance = {};
    Require(ProFaminstanceInit(instance_name, &table, &instance), "INSTANCE_INIT");
    ProMdl model = nullptr;
    Require(ProFaminstanceRetrieve(&instance, &model), "INSTANCE_RETRIEVE");
    return model;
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
            const std::wstring instance = std::wstring(L"HOOK_ON_") + size;
            printf("NATIVE_ITEM %ls\n", instance.c_str()); fflush(stdout);
            ProMdl normal = RetrieveInstance(table, instance);
            ProMdl flat = RetrieveInstance(table, instance + L"_FLAT");
            ProMdlName name = {}, template_name = L"hook_on";
            CopyWide(name, std::wstring(L"scale_") + size);
            ProMdlnameShortdata model_data = {};
            FillModelShortData(source, L"HOOK_ON", &model_data);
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
                ProMdl current = nullptr;
                if (ProMdlCurrentGet(&current) == PRO_TK_NO_ERROR && current == model)
                { active = true; break; }
            }
            if (!active) throw std::runtime_error("ACTIVATION_TIMEOUT");
            std::vector<DrawingViewLayout> layouts;
            if (!ReplaceDrawingSolidsWithInstances(drawing, L"HOOK_ON", L"HOOK_ON_FLAT",
                    instance + L"_FLAT", normal, flat, &layouts, stdout) ||
                !RefreshViewHandles(drawing, &layouts) ||
                !RestoreDrawingViewLayout(drawing, layouts, stdout))
                throw std::runtime_error("LAYOUT_FAILED");
            for (const auto& layout : layouts)
            {
                double scale = 0;
                Require(ProDrawingViewScaleGet(drawing, layout.view, &scale), "SCALE_GET");
                printf("NATIVE_SCALE view=%d ratio=%s\n", layout.view_id, ScaleRatio(scale).c_str());
                if (layout.view_type == PRO_VIEW_DETAIL && std::abs(scale - 1.0) > 1e-9)
                    throw std::runtime_error("DETAIL_SCALE_CHANGED");
            }
            Require(ProMdlSave(model), "SAVE");
            ProPath directory = {}, output = {};
            Require(ProDirectoryCurrentGet(directory), "DIRECTORY");
            swprintf_s(output, L"%ls\\%ls.pdf", directory, name);
            ProPDFOptions options = nullptr;
            Require(ProPDFoptionsAlloc(&options), "PDF_OPTIONS");
            const ProError exported = ProPDFExport(model, output, options);
            ProPDFoptionsFree(options);
            Require(exported, "PDF");
            printf("NATIVE_ITEM_PASS %ls\n", instance.c_str()); fflush(stdout);
        }
        puts("NATIVE_SCALING_CHECK PASS");
    }
    catch (const std::exception& error)
    {
        printf("NATIVE_SCALING_CHECK FAIL %s\n", error.what());
        result = 3;
    }
    printf("END status=%d\n", ProEngineerEnd());
    return result;
}
