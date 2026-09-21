// Regression for the user's 2827/type A family on isolated copies.
#define PANEL_DRAWINGS_NATIVE_PROBE
#include "../src/panel_drawings.cpp"
#include <ProCore.h>
#include <ProSheetmetal.h>
#include <thread>
#include <stdexcept>

static void Require(ProError status, const char* operation)
{
    printf("%s status=%d\n", operation, status); fflush(stdout);
    if (status != PRO_TK_NO_ERROR) throw std::runtime_error(operation);
}

static ProMdl Retrieve(ProFamtable& table, const std::wstring& name)
{
    ProName key = {}; CopyWide(key, name); ProFaminstance instance = {};
    Require(ProFaminstanceInit(key, &table, &instance), "INSTANCE_INIT");
    ProBoolean flat = PRO_B_FALSE;
    Require(ProFaminstanceIsFlatState(&instance, &flat), "FLAT_METADATA");
    printf("INSTANCE name=%ls flat_metadata=%d\n", key, flat); fflush(stdout);
    ProMdl model = nullptr;
    Require(ProFaminstanceRetrieve(&instance, &model), "INSTANCE_RETRIEVE");
    return model;
}

static void Activate(ProMdl model)
{
    ProMdlName name = {}; CopyWide(name, ModelName(model)); int window = -1;
    Require(ProObjectwindowMdlnameCreate(name, PRO_DRAWING, &window), "WINDOW");
    Require(ProMdlDisplay(model), "DISPLAY");
    Require(ProWindowActivate(window), "ACTIVATE");
    for (int attempt = 0; attempt < 50; ++attempt)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (IsActiveModel(model, window)) return;
    }
    throw std::runtime_error("ACTIVATION_TIMEOUT");
}

int main(int argc, char** argv)
{
    if (argc != 3) return 1;
    ProName selected = {}; ProStringToWstring(selected, argv[2]);
    char text[] = "";
    if (ProEngineerStart(argv[1], text) != PRO_TK_NO_ERROR) return 2;
    int result = 0;
    try
    {
        ProFamilyMdlName source_name = L"hookon_880x550_a"; ProMdl source = nullptr;
        Require(ProMdlnameRetrieve(source_name, PRO_MDLFILE_PART, &source), "SOURCE");
        ProFamtable table = {}; Require(ProFamtableInit(source, &table), "FAMILY");
        DrawingBatch candidates;
        Require(ProFamtableInstanceVisit(&table, CollectInstanceName, nullptr, &candidates), "COLLECT");
        if (candidates.names.size() != 12) throw std::runtime_error("EXPECTED_12_CANDIDATES");
        printf("CANDIDATES_PASS count=%zu\n", candidates.names.size()); fflush(stdout);
        for (const auto& name : candidates.names)
        {
            if (EndsWithName(name, L"_FLAT")) throw std::runtime_error("FLAT_IN_SELECTOR");
            printf("CANDIDATE %ls\n", name.c_str());
        }
        if (std::find(candidates.names.begin(), candidates.names.end(), selected) == candidates.names.end())
            throw std::runtime_error("UNKNOWN_INSTANCE");
        // Use a fresh session for each size, as production erases each output
        // drawing before moving to the next instance. All outputs stay here.
        for (const wchar_t* name : {selected})
        {
            const std::wstring flat_name = std::wstring(name) + L"_FLAT";
            ProMdl normal = Retrieve(table, name), flat = Retrieve(table, flat_name);
            ProMdlName drawing_name = {}, template_name = L"hookon_880x550_a";
            CopyWide(drawing_name, name);
            ProMdlnameShortdata model_data = {}; FillModelShortData(source, source_name, &model_data);
            ProDrawing drawing = nullptr; ProDwgcreateErrs errors = nullptr;
            ProError created = ProDrawingFromTemplateCreate(drawing_name, template_name, &model_data,
                PRODWGCREATE_WRITE_ERRORS_TO_FILE, &drawing, &errors);
            LogDrawingCreateErrors(stdout, drawing, errors);
            if (errors) ProDwgcreateErrsFree(&errors);
            Require(created, "CREATE");
            ProMdl model = reinterpret_cast<ProMdl>(drawing); Activate(model);
            std::vector<DrawingViewLayout> layouts;
            if (!ReplaceDrawingSolidsWithInstances(drawing, source_name, std::wstring(source_name) + L"_FLAT",
                    flat_name, normal, flat, &layouts, stdout) ||
                !RefreshViewHandles(drawing, &layouts) || !RestoreDrawingViewLayout(drawing, layouts, stdout))
                throw std::runtime_error("LAYOUT_FAILED");
            Require(ProMdlSave(model), "SAVE");
            ProPath directory = {}, output = {}; Require(ProDirectoryCurrentGet(directory), "DIRECTORY");
            swprintf_s(output, L"%ls\\%ls.pdf", directory, name);
            ProPDFOptions options = nullptr; Require(ProPDFoptionsAlloc(&options), "PDF_OPTIONS");
            ProError exported = ProPDFExport(model, output, options); ProPDFoptionsFree(options);
            Require(exported, "PDF");

            CopyWide(drawing_name, std::wstring(L"dxf_") + name);
            CopyWide(template_name, L"flat_to_dxf"); FillModelShortData(flat, flat_name, &model_data);
            drawing = nullptr; errors = nullptr;
            created = ProDrawingFromTemplateCreate(drawing_name, template_name, &model_data,
                PRODWGCREATE_WRITE_ERRORS_TO_FILE, &drawing, &errors);
            if (errors) ProDwgcreateErrsFree(&errors);
            Require(created, "DXF_CREATE");
            model = reinterpret_cast<ProMdl>(drawing); Activate(model);
            int sheet = 0; Require(ProDrawingCurrentSheetGet(drawing, &sheet), "SHEET");
            Require(ProDwgSheetRegenerate(drawing, sheet), "DXF_REGEN_BEFORE");
            Require(flat_export_cleanup::Clean(drawing, sheet, stdout), "DXF_CLEAN");
            Require(ProDwgSheetRegenerate(drawing, sheet), "DXF_REGEN_AFTER");
            swprintf_s(output, L"%ls\\%ls.dxf", directory, name);
            Require(Pro2dExport(PRO_DXF_FILE, output, model, nullptr), "DXF");
            printf("NATIVE_ITEM_PASS %ls\n", name); fflush(stdout);
        }
        puts("NATIVE_FAMILY_CHECK PASS");
    }
    catch (const std::exception& error)
    {
        printf("NATIVE_FAMILY_CHECK FAIL %s\n", error.what());
        result = 3;
    }
    printf("END status=%d\n", ProEngineerEnd());
    return result;
}
