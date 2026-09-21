// Contract tests use the real Creo 8 headers and a deterministic Toolkit simulation.
// They verify lifecycle/order/error handling; geometric correctness still requires Creo.
#include "../src/panel_drawings.cpp"
#include <ProSheetmetal.h>
#include <map>
#include <stdexcept>
#include <functional>
#include <limits>

namespace fake
{
struct Annotation
{
    int view_id = 10;
    double x = 180, y = 790;
    double width = 15, height = 18;
    bool displayed = true;
    int lines = 1;
    std::wstring text = L"&view_name";
};
std::vector<Annotation> annotations;
bool fail_annotation_move = false, fail_annotation_measure = false, ignore_annotation_move = false;
int annotation_moves = 0, annotation_data_live = 0, annotation_attach_live = 0;
extern bool contract_failed;
void Check(bool condition, const char* message)
{
    if (!condition) { contract_failed = true; throw std::runtime_error(message); }
}
#define CHECK(condition) fake::Check((condition), #condition)

struct View
{
    int id, sheet;
    double x, y, width = 40, height = 20, scale = 1, geometry = 1;
    double geometry_y = 1;
    ProViewType type = PRO_VIEW_GENERAL;
    int parent_id = 0;
};
struct Model
{
    std::wstring name;
    ProMdlType type = PRO_MDL_PART;
    bool loaded = true;
    int sheet = 1;
    std::vector<View> views;
    std::vector<ProSolid> solids;
    bool laser_drawing = false;
    std::vector<Annotation> laser_notes;
    std::vector<bool> laser_symbols;
    std::map<std::pair<ProMdl, ProType>, bool> laser_dimensions;
    int laser_regens = 0;
};
std::vector<std::unique_ptr<Model>> models;
std::map<int, ProMdl> windows;
std::map<void*, int> arrays;
std::vector<std::wstring> names;
std::vector<std::wstring> saved;
std::vector<std::wstring> pdf_exports;
std::vector<std::wstring> dxf_exports;
std::vector<std::wstring> dxf_flat_models;
std::map<std::wstring, double> saved_root_scales;
ProMdl generic = nullptr, generic_flat = nullptr;
ProMdl last_regenerated_model = nullptr;
int active_window = 1, next_window = 2, activate_on_return = -1;
ProMdl erase_on_return = nullptr;
ProUIAction pending_action = nullptr;
ProUIAction dialog_pending_action = nullptr;
bool requires_yield = false;
bool contract_failed = false;
bool fail_save = false, fail_regen = false, fail_replace = false;
bool fail_pdf_options = false, fail_pdf_export = false, cancel_pdf_directory = false;
bool fail_dxf_template = false, fail_dxf_export = false;
std::string cleanup_failure;
bool empty_laser_annotations = false;
std::string startup_failure;
int flat_metadata_mode = 0, flat_metadata_calls = 0;
std::wstring last_error_message;
bool fail_activate = false, fail_schedule = false, fail_erase = false;
bool template_errors = false, fail_outline = false, nested_command = false;
bool invalid_view_handle = false;
bool nan_outline = false;
bool hook_fixture = false;
enum class SelectionMode { All, Subset, Cancel, Close, Empty, ClearThenSubset };
SelectionMode selection_mode = SelectionMode::All;
std::vector<size_t> picked_rows;
std::vector<std::string> ui_ids;
std::vector<std::wstring> ui_labels;
std::wstring selection_count_text;
std::map<std::string, ProUIMixedState> ui_checks;
std::map<std::string, ProUIAction> ui_actions;
std::map<std::string, std::string> ui_components;
ProUIAction ui_close = nullptr;
bool ui_created = false, ui_create_enabled = false, ui_exited = false;
bool fail_ui_create = false, fail_ui_activate = false, fail_ui_read = false;
bool fail_ui_set = false, mixed_ui_state = false, reenter_selector = false;
bool fail_ui_on_click = false;
bool fail_ui_component = false;
int ui_resource_attempts = 0, ui_error_messages = 0;
int ui_choice = 0, ui_open_count = 0, ui_destroy_count = 0;
int max_drawings = 0, max_windows = 0, max_models = 0, retrieve_count = 0, regen_count = 0;
int pdf_options_live = 0;
std::wstring absent_flat;
std::wstring working_directory = L"C:\\panel_drawings_contract_tests_unused";
std::wstring pdf_directory = L"C:\\selected_pdf_output";

void Api()
{
    if (requires_yield)
    {
        contract_failed = true;
        throw std::runtime_error("Toolkit call before returning after activate/erase");
    }
}
Model& M(ProMdl model) { CHECK(model != nullptr); return *reinterpret_cast<Model*>(model); }
View& V(ProView view) { CHECK(view != nullptr); return *reinterpret_cast<View*>(view); }
ProMdl Find(const std::wstring& name, ProMdlType type)
{
    for (const auto& model : models)
        if (model->loaded && SameName(model->name, name) && model->type == type)
            return reinterpret_cast<ProMdl>(model.get());
    return nullptr;
}
int LoadedDrawings()
{
    int count = 0;
    for (const auto& model : models) if (model->loaded && model->type == PRO_MDL_DRAWING) ++count;
    return count;
}
ProMdl Add(std::wstring name, ProMdlType type)
{
    auto model = std::make_unique<Model>();
    model->name = std::move(name);
    model->type = type;
    ProMdl result = reinterpret_cast<ProMdl>(model.get());
    models.push_back(std::move(model));
    max_drawings = std::max(max_drawings, LoadedDrawings());
    int loaded = 0;
    for (const auto& item : models) if (item->loaded) ++loaded;
    max_models = std::max(max_models, loaded);
    return result;
}
template<class T> void Array(const std::vector<T>& items, T** output)
{
    *output = static_cast<T*>(malloc(items.size() * sizeof(T)));
    std::copy(items.begin(), items.end(), *output);
    arrays[*output] = static_cast<int>(items.size());
}
void ActiveDrawing(ProDrawing drawing)
{
    CHECK(windows[active_window] == reinterpret_cast<ProMdl>(drawing));
    CHECK(M(reinterpret_cast<ProMdl>(drawing)).loaded);
}
void Reset(int count = 25)
{
    g_batch.reset();
    CHECK(annotation_data_live == 0 && annotation_attach_live == 0);
    annotations.clear();
    fail_annotation_move = fail_annotation_measure = ignore_annotation_move = false;
    annotation_moves = 0;
    CHECK(arrays.empty());
    models.clear(); windows.clear(); names.clear(); saved.clear(); pdf_exports.clear();
    dxf_exports.clear(); dxf_flat_models.clear(); saved_root_scales.clear();
    active_window = 1; next_window = 2; activate_on_return = -1;
    last_regenerated_model = nullptr;
    erase_on_return = nullptr; pending_action = nullptr; dialog_pending_action = nullptr;
    requires_yield = contract_failed = false;
    fail_save = fail_regen = fail_replace = fail_activate = fail_schedule = fail_erase = false;
    fail_pdf_options = fail_pdf_export = cancel_pdf_directory = false;
    fail_dxf_template = fail_dxf_export = false;
    cleanup_failure.clear(); empty_laser_annotations = false;
    startup_failure.clear(); flat_metadata_mode = flat_metadata_calls = 0;
    last_error_message.clear();
    template_errors = fail_outline = nested_command = invalid_view_handle = false;
    nan_outline = false;
    hook_fixture = false;
    selection_mode = SelectionMode::All;
    picked_rows.clear(); ui_ids.clear(); ui_labels.clear(); selection_count_text.clear(); ui_checks.clear(); ui_actions.clear(); ui_components.clear();
    ui_close = nullptr;
    ui_created = ui_create_enabled = ui_exited = false;
    fail_ui_create = fail_ui_activate = fail_ui_read = fail_ui_set = mixed_ui_state = reenter_selector = false;
    fail_ui_on_click = false;
    fail_ui_component = false;
    ui_resource_attempts = ui_error_messages = 0;
    ui_choice = ui_open_count = ui_destroy_count = 0;
    max_drawings = max_windows = max_models = retrieve_count = regen_count = 0;
    CHECK(pdf_options_live == 0);
    absent_flat.clear();
    working_directory = L"C:\\panel_drawings_contract_tests_unused";
    pdf_directory = L"C:\\selected_pdf_output";
    generic = Add(L"PANEL", PRO_MDL_PART);
    generic_flat = Add(L"PANEL_FLAT", PRO_MDL_PART);
    windows[1] = generic;
    for (int i = 1; i <= count; ++i) names.push_back(L"PANEL_" + std::to_wstring(i));
    // Exercise the public command and real config parsing, not a duplicate queue implementation.
    g_application_path = L".\\x64\\Tests\\runtime";
}
void ReturnToCreo()
{
    requires_yield = false;
    if (erase_on_return != nullptr)
    {
        M(erase_on_return).loaded = false;
        erase_on_return = nullptr;
    }
    if (activate_on_return != -1)
    {
        active_window = activate_on_return;
        activate_on_return = -1;
    }
}
void Pump()
{
    for (int steps = 0; pending_action != nullptr; ++steps)
    {
        CHECK(steps < 20000);
        ReturnToCreo();
        ProUIAction action = pending_action;
        pending_action = nullptr;
        action(nullptr, nullptr, nullptr);
    }
    ReturnToCreo();
    CHECK(!contract_failed);
    CHECK(!g_batch);
    CHECK(!g_command_running);
    CHECK(g_active_selection == nullptr);
    CHECK(!ui_created);
    CHECK(dialog_pending_action == nullptr);
    CHECK(pdf_options_live == 0);
    CHECK(arrays.empty());
}
void Run()
{
    RunPanelDrawings(nullptr, nullptr, nullptr);
    Pump();
}
}

ProError ProArrayFree(ProArray* array)
{ fake::Api(); CHECK(fake::arrays.erase(*array) == 1); free(*array); *array = nullptr; return PRO_TK_NO_ERROR; }
ProError ProArraySizeGet(ProArray array, int* size)
{ fake::Api(); *size = fake::arrays.at(array); return PRO_TK_NO_ERROR; }
ProError ProArrayAlloc(int count, int size, int, ProArray* array)
{
    fake::Api(); *array = calloc(count, size); fake::arrays[*array] = count;
    return PRO_TK_NO_ERROR;
}
ProError ProToolkitApplTextPathGet(ProPath path)
{ fake::Api(); wcscpy_s(path, PRO_PATH_SIZE, L"."); return PRO_TK_NO_ERROR; }
ProError ProDirectoryCurrentGet(ProPath path)
{ fake::Api(); if (fake::startup_failure == "directory") return PRO_TK_GENERAL_ERROR;
  wcscpy_s(path, PRO_PATH_SIZE, fake::working_directory.c_str()); return PRO_TK_NO_ERROR; }
ProError ProDirectoryChoose(ProName, ProPath*, ProName*, ProPath default_path, ProPath selected_path)
{
    fake::Api();
    CHECK(!fake::ui_created);
    CHECK(fake::retrieve_count == 0 && fake::saved.empty());
    CHECK(SameName(default_path, fake::working_directory));
    if (fake::cancel_pdf_directory) return PRO_TK_USER_ABORT;
    wcscpy_s(selected_path, PRO_PATH_SIZE, fake::pdf_directory.c_str());
    return PRO_TK_NO_ERROR;
}
ProError ProMdlCurrentGet(ProMdl* model)
{ fake::Api(); if (fake::startup_failure == "current_model") return PRO_TK_E_NOT_FOUND;
  *model = fake::windows[fake::active_window]; return PRO_TK_NO_ERROR; }
ProError ProMdlnameInit(ProMdlName name, ProMdlfileType type, ProMdl* model)
{ fake::Api(); *model = fake::Find(name, static_cast<ProMdlType>(type)); return *model ? PRO_TK_NO_ERROR : PRO_TK_E_NOT_FOUND; }
ProError ProMdlTypeGet(ProMdl model, ProMdlType* type)
{ fake::Api(); if (fake::startup_failure == "model_type") return PRO_TK_GENERAL_ERROR;
  *type = fake::M(model).type; return PRO_TK_NO_ERROR; }
ProError ProMdlNameGet(ProMdl model, ProName name)
{ fake::Api(); wcscpy_s(name, PRO_NAME_SIZE, fake::M(model).name.c_str()); return PRO_TK_NO_ERROR; }
ProError ProMdlExtensionGet(ProMdl, ProMdlExtension ext)
{ fake::Api(); wcscpy_s(ext, 4, L"prt"); return PRO_TK_NO_ERROR; }
ProError ProMdlWindowGet(ProMdl model, int* id)
{
    fake::Api();
    if (fake::startup_failure == "model_window") return PRO_TK_E_NOT_FOUND;
    for (const auto& window : fake::windows) if (window.second == model) { *id = window.first; return PRO_TK_NO_ERROR; }
    return PRO_TK_E_NOT_FOUND;
}
ProError ProWindowMdlGet(int id, ProMdl* model)
{ fake::Api(); *model = fake::windows[id]; return *model ? PRO_TK_NO_ERROR : PRO_TK_E_NOT_FOUND; }
ProError ProWindowCurrentGet(int* id)
{ fake::Api(); *id = fake::active_window; return PRO_TK_NO_ERROR; }
ProError ProWindowActivate(int id)
{
    fake::Api();
    if (fake::fail_activate) return PRO_TK_GENERAL_ERROR;
    CHECK(fake::windows.count(id) != 0);
    fake::activate_on_return = id;
    fake::requires_yield = true;
    return PRO_TK_NO_ERROR;
}
ProError ProWindowDelete(int id)
{ fake::Api(); CHECK(id != fake::active_window); CHECK(id != 1); fake::windows.erase(id); return PRO_TK_NO_ERROR; }
ProError ProObjectwindowMdlnameCreate(ProMdlName name, ProType, int* id)
{
    fake::Api(); *id = fake::next_window++;
    fake::windows[*id] = fake::Find(name, PRO_MDL_DRAWING);
    fake::max_windows = std::max(fake::max_windows, static_cast<int>(fake::windows.size()));
    return PRO_TK_NO_ERROR;
}
ProError ProMdlDisplay(ProMdl model)
{ fake::Api(); CHECK(fake::M(model).loaded); return PRO_TK_NO_ERROR; }
ProError ProMdlSave(ProMdl model)
{
    fake::Api(); fake::ActiveDrawing(reinterpret_cast<ProDrawing>(model));
    if (fake::fail_save) return PRO_TK_GENERAL_ERROR;
    if (fake::hook_fixture)
    {
        const auto& views = fake::M(model).views;
        for (const auto& view : views) if (view.id == 3) fake::saved_root_scales[fake::M(model).name] = view.scale;
        for (size_t i = 0; i < views.size(); ++i)
        {
            ProPoint3d a[2] = {};
            ProDrawingViewOutlineGet(reinterpret_cast<ProDrawing>(model),
                reinterpret_cast<ProView>(const_cast<fake::View*>(&views[i])), a);
            CHECK(a[0][0] >= 87.719 - 0.1 && a[1][0] <= 830.668 + 0.1);
            CHECK(a[0][1] >= 191.265 - 0.1 && a[1][1] <= 642.255 + 0.1);
            for (size_t j = i + 1; j < views.size(); ++j)
            {
                ProPoint3d b[2] = {};
                ProDrawingViewOutlineGet(reinterpret_cast<ProDrawing>(model),
                    reinterpret_cast<ProView>(const_cast<fake::View*>(&views[j])), b);
                const bool separated = a[1][0] + 15 <= b[0][0] || b[1][0] + 15 <= a[0][0] ||
                    a[1][1] + 15 <= b[0][1] || b[1][1] + 15 <= a[0][1];
                CHECK(separated);
            }
        }
    }
    fake::saved.push_back(fake::M(model).name);
    return PRO_TK_NO_ERROR;
}
ProError ProPDFoptionsAlloc(ProPDFOptions* options)
{
    fake::Api();
    if (fake::fail_pdf_options) return PRO_TK_GENERAL_ERROR;
    *options = reinterpret_cast<ProPDFOptions>(new int(1));
    ++fake::pdf_options_live;
    return PRO_TK_NO_ERROR;
}
ProError ProPDFoptionsBoolpropertySet(ProPDFOptions options, ProPDFOptionType type, ProBoolean value)
{
    fake::Api(); CHECK(options != nullptr); CHECK(type == PRO_PDFOPT_LAUNCH_VIEWER);
    CHECK(value == PRO_B_FALSE); return PRO_TK_NO_ERROR;
}
ProError ProPDFoptionsIntpropertySet(ProPDFOptions options, ProPDFOptionType type, int value)
{
    fake::Api(); CHECK(options != nullptr); CHECK(type == PRO_PDFOPT_EXPORT_MODE);
    CHECK(value == PRO_PDF_2D_DRAWING); return PRO_TK_NO_ERROR;
}
ProError ProPDFoptionsFree(ProPDFOptions options)
{
    fake::Api(); CHECK(options != nullptr); CHECK(fake::pdf_options_live == 1);
    delete reinterpret_cast<int*>(options); --fake::pdf_options_live; return PRO_TK_NO_ERROR;
}
ProError ProPDFExport(ProMdl model, ProPath output_file, ProPDFOptions options)
{
    fake::Api();
    fake::ActiveDrawing(reinterpret_cast<ProDrawing>(model));
    CHECK(options != nullptr && fake::pdf_options_live == 1);
    CHECK(!fake::saved.empty() && SameName(fake::saved.back(), fake::M(model).name));
    const std::wstring expected = fake::pdf_directory + L"\\" + fake::M(model).name + L".pdf";
    CHECK(SameName(output_file, expected));
    if (fake::fail_pdf_export) return PRO_TK_CANT_WRITE;
    fake::pdf_exports.emplace_back(output_file);
    return PRO_TK_NO_ERROR;
}
ProError Pro2dExport(ProImportExportFile format, ProPath output_file,
    ProMdl model, Pro2dExportdata data)
{
    fake::Api();
    CHECK(format == PRO_DXF_FILE && data == nullptr);
    fake::ActiveDrawing(reinterpret_cast<ProDrawing>(model));
    auto& drawing = fake::M(model);
    CHECK(drawing.laser_drawing && drawing.solids.size() == 1);
    CHECK(fake::last_regenerated_model == model);
    CHECK(drawing.laser_regens >= 2);
    for (const auto& note : drawing.laser_notes) CHECK(!note.displayed);
    for (bool shown : drawing.laser_symbols) CHECK(!shown);
    for (const auto& dimension : drawing.laser_dimensions) CHECK(!dimension.second);
    const std::wstring flat_name = fake::M(reinterpret_cast<ProMdl>(drawing.solids[0])).name;
    CHECK(EndsWithName(flat_name, L"_FLAT"));
    const std::wstring normal_name = flat_name.substr(0, flat_name.size() - 5);
    const std::wstring expected = fake::pdf_directory + L"\\" + normal_name + L".dxf";
    CHECK(SameName(output_file, expected));
    if (fake::fail_dxf_export) return PRO_TK_GENERAL_ERROR;
    fake::dxf_exports.emplace_back(output_file);
    return PRO_TK_NO_ERROR;
}
ProError ProMdlErase(ProMdl model)
{
    fake::Api(); CHECK(model != fake::generic); CHECK(fake::M(model).type == PRO_MDL_DRAWING);
    CHECK(fake::windows[fake::active_window] != model);
    for (const auto& window : fake::windows) CHECK(window.second != model);
    if (fake::fail_erase) return PRO_TK_GENERAL_ERROR;
    fake::erase_on_return = model; fake::requires_yield = true;
    return PRO_TK_NO_ERROR;
}
ProError ProUIDialogAppActionSet(char* dialog, ProUIAction action, ProAppData)
{
    fake::Api(); if (fake::fail_schedule) return PRO_TK_GENERAL_ERROR;
    ProUIAction& pending = dialog == nullptr ? fake::pending_action : fake::dialog_pending_action;
    CHECK(pending == nullptr); pending = action; return PRO_TK_NO_ERROR;
}
ProError ProUIDialogAppActionRemove(char* dialog, ProUIAction, ProAppData)
{
    fake::Api();
    (dialog == nullptr ? fake::pending_action : fake::dialog_pending_action) = nullptr;
    return PRO_TK_NO_ERROR;
}
ProError ProMessageToBuffer(ProLine, ProFileName, ProCharLine, ...) { return PRO_TK_E_NOT_FOUND; }
ProError ProUIDialogCreate(char* dialog, char* resource)
{
    fake::Api();
    CHECK(std::strcmp(dialog, "panel_drawings_select") == 0);
    // Reproduce the user's actual failure: resource-based creation is unavailable.
    if (resource != nullptr) { ++fake::ui_resource_attempts; return PRO_TK_GENERAL_ERROR; }
    if (fake::fail_ui_create) return PRO_TK_GENERAL_ERROR;
    CHECK(!fake::ui_created);
    fake::ui_created = true; ++fake::ui_open_count;
    return PRO_TK_NO_ERROR;
}
static ProError AddUiComponent(char* name, const char* type, ProUIGridopts* grid)
{
    fake::Api();
    if (fake::fail_ui_component) return PRO_TK_GENERAL_ERROR;
    CHECK(fake::ui_created && grid != nullptr);
    CHECK(grid->row >= 0 && grid->column >= 0);
    CHECK(grid->horz_cells == 1 && grid->vert_cells == 1);
    CHECK(fake::ui_components.emplace(name, type).second);
    return PRO_TK_NO_ERROR;
}
ProError ProUIDialogLabelAdd(char*, char* name, ProUIGridopts* grid)
{ return AddUiComponent(name, PRO_UI_LABEL, grid); }
ProError ProUIDialogListAdd(char*, char* name, ProUIGridopts* grid)
{ return AddUiComponent(name, PRO_UI_LIST, grid); }
ProError ProUIDialogLayoutAdd(char*, char* name, ProUIGridopts* grid)
{ return AddUiComponent(name, PRO_UI_LAYOUT, grid); }
ProError ProUILayoutPushbuttonAdd(char*, char* layout, char* name, ProUIGridopts* grid)
{
    CHECK(fake::ui_components.at(layout) == PRO_UI_LAYOUT);
    return AddUiComponent(name, PRO_UI_PUSH_BUTTON, grid);
}
ProError ProUIListMincolumnsSet(char*, char* list, int columns)
{ fake::Api(); CHECK(fake::ui_components.at(list) == PRO_UI_LIST && columns > 0); return PRO_TK_NO_ERROR; }
ProError ProUIListMinrowsSet(char*, char* list, int rows)
{ fake::Api(); CHECK(fake::ui_components.at(list) == PRO_UI_LIST && rows > 0); return PRO_TK_NO_ERROR; }
ProError ProUIListVisiblerowsSet(char*, char* list, int rows)
{ fake::Api(); CHECK(fake::ui_components.at(list) == PRO_UI_LIST && rows > 0); return PRO_TK_NO_ERROR; }
ProError ProUIMessageDialogDisplay(ProUIMessageType type, wchar_t*, wchar_t* message,
    ProUIMessageButton* buttons, ProUIMessageButton def, ProUIMessageButton* choice)
{
    fake::Api(); CHECK(type == PROUIMESSAGE_ERROR && message != nullptr);
    CHECK(fake::arrays.at(buttons) == 1 && buttons[0] == PRO_UI_MESSAGE_OK);
    CHECK(def == PRO_UI_MESSAGE_OK);
    *choice = PRO_UI_MESSAGE_OK; ++fake::ui_error_messages;
    fake::last_error_message = message;
    return PRO_TK_NO_ERROR;
}
ProError ProUIDialogDestroy(char*)
{
    fake::Api(); CHECK(fake::ui_created);
    CHECK(g_active_selection == nullptr);
    fake::dialog_pending_action = nullptr; // Creo cancels actions associated with a destroyed dialog.
    fake::ui_created = false; ++fake::ui_destroy_count;
    return PRO_TK_NO_ERROR;
}
ProError ProUIDialogExit(char* dialog, int choice)
{
    fake::Api(); CHECK(!fake::ui_exited);
    fake::ui_choice = choice; fake::ui_exited = true;
    // Creo may invoke the close callback while exiting: it must not cancel OK or recurse.
    if (fake::ui_close) fake::ui_close(dialog, dialog, nullptr);
    return PRO_TK_NO_ERROR;
}
ProError ProUIDialogTitleSet(char*, wchar_t*) { fake::Api(); return PRO_TK_NO_ERROR; }
ProError ProUIDialogDialogstyleSet(char*, ProUIDialogStyle style)
{ fake::Api(); CHECK(style == PROUIDIALOGSTYLE_APPLICATION_MODAL); return PRO_TK_NO_ERROR; }
ProError ProUIDialogCloseActionSet(char*, ProUIAction action, ProAppData)
{ fake::Api(); fake::ui_close = action; return PRO_TK_NO_ERROR; }
ProError ProUIDialogDefaultbuttonSet(char*, char* button)
{ fake::Api(); CHECK(std::strcmp(button, "create") == 0); return PRO_TK_NO_ERROR; }
ProError ProUIListListtypeSet(char*, char*, ProUIListtype type)
{ fake::Api(); CHECK(type == PROUILISTTYPE_CHECk); return PRO_TK_NO_ERROR; }
ProError ProUIListSelectionpolicySet(char*, char*, ProUISelectionpolicy policy)
{ fake::Api(); CHECK(policy == PROUISELPOLICY_MULTIPLE); return PRO_TK_NO_ERROR; }
ProError ProUIListNamesSet(char*, char*, int count, char** names)
{
    fake::Api(); fake::ui_ids.clear();
    for (int i = 0; i < count; ++i) fake::ui_ids.emplace_back(names[i]);
    return PRO_TK_NO_ERROR;
}
ProError ProUIListLabelsSet(char*, char*, int count, wchar_t** labels)
{
    fake::Api(); CHECK(static_cast<size_t>(count) == fake::ui_ids.size());
    for (int i = 0; i < count; ++i)
    {
        CHECK(!EndsWithName(labels[i], L"_FLAT"));
        fake::ui_labels.emplace_back(labels[i]);
    }
    return PRO_TK_NO_ERROR;
}
ProError ProUIListStateSet(char* dialog, char* component, char* item, ProUIMixedState value)
{
    fake::Api(); if (fake::fail_ui_set) return PRO_TK_GENERAL_ERROR;
    CHECK(std::find(fake::ui_ids.begin(), fake::ui_ids.end(), item) != fake::ui_ids.end());
    fake::ui_checks[item] = value;
    // Programmatic bulk changes can cause nested select notifications.
    if (fake::ui_actions.count(component)) fake::ui_actions[component](dialog, component, nullptr);
    return PRO_TK_NO_ERROR;
}
ProError ProUIListStateGet(char*, char*, char* item, ProUIMixedState* value)
{
    fake::Api(); if (fake::fail_ui_read) return PRO_TK_GENERAL_ERROR;
    *value = fake::mixed_ui_state ? PROUI_MIXED : fake::ui_checks.at(item);
    return PRO_TK_NO_ERROR;
}
ProError ProUIListSelectActionSet(char*, char* list, ProUIAction action, ProAppData)
{ fake::Api(); fake::ui_actions[list] = action; return PRO_TK_NO_ERROR; }
ProError ProUIListActivateActionSet(char*, char*, ProUIAction, ProAppData)
{ fake::Api(); return PRO_TK_NO_ERROR; }
ProError ProUIPushbuttonActivateActionSet(char*, char* button, ProUIAction action, ProAppData)
{ fake::Api(); fake::ui_actions[button] = action; return PRO_TK_NO_ERROR; }
ProError ProUIPushbuttonTextSet(char*, char*, wchar_t*) { fake::Api(); return PRO_TK_NO_ERROR; }
ProError ProUILabelTextSet(char*, char* label, wchar_t* text)
{
    fake::Api(); CHECK(fake::ui_components.at(label) == PRO_UI_LABEL);
    if (std::strcmp(label, "selection_count") == 0) fake::selection_count_text = text;
    return PRO_TK_NO_ERROR;
}
ProError ProUIPushbuttonEnable(char*, char* component)
{ fake::Api(); if (std::strcmp(component, "create") == 0) fake::ui_create_enabled = true; return PRO_TK_NO_ERROR; }
ProError ProUIPushbuttonDisable(char*, char* component)
{ fake::Api(); if (std::strcmp(component, "create") == 0) fake::ui_create_enabled = false; return PRO_TK_NO_ERROR; }
ProError ProUIDialogActivate(char* dialog, int* choice)
{
    fake::Api();
    CHECK(fake::retrieve_count == 0 && fake::saved.empty());
    CHECK(!fake::ui_create_enabled);
    CHECK(fake::ui_labels == fake::names);
    CHECK(fake::ui_components.size() == 8);
    for (const char* button : {"select_all", "select_none", "create", "cancel"})
        CHECK(fake::ui_components.at(button) == PRO_UI_PUSH_BUTTON);
    if (fake::fail_ui_activate) return PRO_TK_GENERAL_ERROR;
    if (fake::reenter_selector)
    {
        CHECK(AccessAvailable(static_cast<uiCmdAccessMode>(0)) == ACCESS_UNAVAILABLE);
        RunPanelDrawings(nullptr, nullptr, nullptr);
        CHECK(fake::ui_open_count == 1);
    }
    const auto click = [dialog](const char* component) {
        fake::ui_actions.at(component)(dialog, const_cast<char*>(component), nullptr);
    };
    const auto return_to_dialog_event_loop = [dialog]() {
        if (fake::dialog_pending_action == nullptr) return;
        ProUIAction action = fake::dialog_pending_action;
        fake::dialog_pending_action = nullptr;
        action(const_cast<char*>(dialog), nullptr, nullptr);
    };
    if (fake::fail_ui_on_click)
    {
        fake::fail_ui_read = true;
        click("select_all");
        CHECK(fake::ui_exited && fake::ui_choice == 0);
        CHECK(fake::retrieve_count == 0 && !fake::pending_action);
        *choice = fake::ui_choice;
        return PRO_TK_NO_ERROR;
    }
    switch (fake::selection_mode)
    {
    case fake::SelectionMode::All:
        click("select_all"); CHECK(fake::ui_create_enabled); click("create"); break;
    case fake::SelectionMode::ClearThenSubset:
        click("select_all"); CHECK(fake::ui_create_enabled);
        click("select_none"); CHECK(!fake::ui_create_enabled);
        [[fallthrough]];
    case fake::SelectionMode::Subset:
        for (size_t row : fake::picked_rows)
        {
            // Creo 8 reports list selection before StateGet exposes the toggled checkbox.
            click("instances");
            fake::ui_checks.at(fake::ui_ids.at(row)) = PROUI_SET;
            return_to_dialog_event_loop();
        }
        CHECK(fake::selection_count_text == L"Selected: " +
            std::to_wstring(fake::picked_rows.size()) + L" / " +
            std::to_wstring(fake::ui_ids.size()));
        CHECK(fake::ui_create_enabled); click("create"); break;
    case fake::SelectionMode::Empty:
        // Even if Enter invokes a disabled default action, zero checks never means "all".
        click("create"); CHECK(!fake::ui_exited); CHECK(!fake::pending_action);
        click("cancel"); break;
    case fake::SelectionMode::Cancel:
        click("cancel"); break;
    case fake::SelectionMode::Close:
        fake::ui_close(dialog, dialog, nullptr); break;
    }
    CHECK(fake::ui_exited);
    CHECK(fake::retrieve_count == 0 && fake::saved.empty());
    *choice = fake::ui_choice;
    return PRO_TK_NO_ERROR;
}
ProError ProFamtableInit(ProMdl model, ProFamtable* table)
{ fake::Api(); CHECK(model == fake::generic);
  if (fake::startup_failure == "family_init") return PRO_TK_UNSUPPORTED;
  *table = {}; return PRO_TK_NO_ERROR; }
ProError ProFamtableCheck(ProFamtable*)
{ fake::Api(); return fake::startup_failure == "family_check" ? PRO_TK_EMPTY : PRO_TK_NO_ERROR; }
ProError ProFamtableInstanceVisit(ProFamtable* table, ProFamtableInstanceAction visit, ProFamtableInstanceFilter, ProAppData data)
{
    fake::Api();
    if (fake::startup_failure == "family_visit") return PRO_TK_GENERAL_ERROR;
    for (const auto& name : fake::names)
        for (const auto& suffix : { L"", L"_FLAT" })
        {
            ProFaminstance instance = {}; instance.famtab = *table;
            CopyWide(instance.name, name + suffix);
            const ProError err = visit(&instance, PRO_TK_NO_ERROR, data);
            if (err != PRO_TK_NO_ERROR) return err;
        }
    return PRO_TK_NO_ERROR;
}
ProError ProFaminstanceInit(ProName name, ProFamtable* table, ProFaminstance* instance)
{ fake::Api(); if (SameName(name, fake::absent_flat)) return PRO_TK_E_NOT_FOUND; CopyWide(instance->name, name); instance->famtab = *table; return PRO_TK_NO_ERROR; }
ProError ProFaminstanceIsFlatState(ProFaminstance* instance, ProBoolean* flat)
{
    fake::Api(); ++fake::flat_metadata_calls;
    if (fake::flat_metadata_mode == 2) return PRO_TK_BAD_CONTEXT;
    *flat = (fake::flat_metadata_mode == 1 || EndsWithName(instance->name, L"_FLAT")) ? PRO_B_TRUE : PRO_B_FALSE;
    return PRO_TK_NO_ERROR;
}
ProError ProFaminstanceMdlGet(ProFaminstance* instance, ProMdl* model)
{ fake::Api(); *model = fake::Find(instance->name, PRO_MDL_PART); return *model ? PRO_TK_NO_ERROR : PRO_TK_E_NOT_FOUND; }
ProError ProFaminstanceRetrieve(ProFaminstance* instance, ProMdl* model)
{ fake::Api(); ++fake::retrieve_count; *model = fake::Add(instance->name, PRO_MDL_PART); return PRO_TK_NO_ERROR; }
ProError ProFaminstanceErase(ProFaminstance* instance)
{
    fake::Api(); CHECK(fake::LoadedDrawings() == 0 || fake::Find(L"PANEL_1", PRO_MDL_DRAWING));
    fake::erase_on_return = fake::Find(instance->name, PRO_MDL_PART);
    CHECK(fake::erase_on_return != nullptr); CHECK(fake::erase_on_return != fake::generic);
    fake::requires_yield = true;
    return PRO_TK_NO_ERROR;
}
ProError ProDrawingFromTemplateCreate(ProMdlName name, ProMdlName template_name,
    ProMdlnameShortdata* model_data, ProDwgcreateOptions options,
    ProDrawing* drawing, ProDwgcreateErrs* errors)
{
    fake::Api(); CHECK(!(options & PRODWGCREATE_DISPLAY_DRAWING));
    if (fake::nested_command) RunPanelDrawings(nullptr, nullptr, nullptr);
    const ProMdl model = fake::Add(name, PRO_MDL_DRAWING);
    *drawing = reinterpret_cast<ProDrawing>(model); *errors = nullptr;
    auto& data = fake::M(model);
    if (SameName(template_name, L"FLAT_TO_DXF"))
    {
        CHECK(model_data != nullptr && EndsWithName(model_data->name, L"_FLAT"));
        const ProMdl flat = fake::Find(model_data->name, PRO_MDL_PART);
        CHECK(flat != nullptr);
        data.laser_drawing = true;
        if (!fake::empty_laser_annotations)
        {
            data.laser_notes = {{1,100,100,15,18,true,1,L"90,00"},
                {1,200,100,15,18,true,1,L"60,00"}, {1,300,100,15,18,false,1,L"hidden"}};
            data.laser_symbols = {true, false};
            for (ProMdl owner : {model, flat})
                for (ProType type : {PRO_DIMENSION, PRO_REF_DIMENSION})
                    data.laser_dimensions[{owner, type}] = true;
        }
        data.solids = { reinterpret_cast<ProSolid>(flat) };
        data.views = {{1, 1, 100, 100}};
        fake::dxf_flat_models.emplace_back(model_data->name);
        return fake::fail_dxf_template ? PRO_TK_DWGCREATE_ERRORS : PRO_TK_NO_ERROR;
    }
    CHECK(SameName(template_name, L"TEST_TEMPLATE"));
    data.solids = { reinterpret_cast<ProSolid>(fake::generic), reinterpret_cast<ProSolid>(fake::generic_flat) };
    for (int sheet = 1; sheet <= 2; ++sheet)
        for (int view = 0; view < 4; ++view)
            data.views.push_back({ sheet * 10 + view, sheet, 100.0 + view * 150.0, 100.0 });
    if (fake::hook_fixture)
    {
        // Measured outlines and parent relationships of the user's real Creo 8 template.
        data.views = {
            {3, 1, (87.719+379.576)/2, (633.922+642.255)/2, 379.576-87.719, 642.255-633.922, .1, 1, 1, PRO_VIEW_GENERAL, 0},
            {4, 1, (87.719+379.576)/2, (450.388+593.245)/2, 379.576-87.719, 593.245-450.388, .1, 1, 1, PRO_VIEW_PROJECTION, 3},
            {5, 1, (103.434+221.973)/2, (195.092+278.425)/2, 221.973-103.434, 278.425-195.092, 1, 1, 1, PRO_VIEW_DETAIL, 3},
            {6, 1, (268.633+407.398)/2, (191.265+274.598)/2, 407.398-268.633, 274.598-191.265, 1, 1, 1, PRO_VIEW_DETAIL, 3},
            {7, 1, (520.870+830.668)/2, (446.774+596.225)/2, 830.668-520.870, 596.225-446.774, .1, 1, 1, PRO_VIEW_GENERAL, 0}
        };
    }
    return fake::template_errors ? PRO_TK_DWGCREATE_ERRORS : PRO_TK_NO_ERROR;
}
ProError ProDrawingViewsCollect(ProDrawing drawing, ProView** views)
{
    fake::Api(); std::vector<ProView> values;
    for (auto& view : fake::M(reinterpret_cast<ProMdl>(drawing)).views) values.push_back(reinterpret_cast<ProView>(&view));
    fake::Array(values, views); return PRO_TK_NO_ERROR;
}
ProError ProDrawingViewIdGet(ProDrawing, ProView view, int* id)
{ fake::Api(); *id = fake::V(view).id; return PRO_TK_NO_ERROR; }
ProError ProDrawingViewInit(ProDrawing drawing, int id, ProView* view)
{
    fake::Api(); if (fake::invalid_view_handle) return PRO_TK_BAD_INPUTS;
    for (auto& item : fake::M(reinterpret_cast<ProMdl>(drawing)).views)
        if (item.id == id) { *view = reinterpret_cast<ProView>(&item); return PRO_TK_NO_ERROR; }
    return PRO_TK_BAD_INPUTS;
}
ProError ProDrawingViewSheetGet(ProDrawing, ProView view, int* sheet)
{ fake::Api(); *sheet = fake::V(view).sheet; return PRO_TK_NO_ERROR; }
ProError ProDrawingViewTypeGet(ProDrawing, ProView view, ProViewType* type)
{ fake::Api(); *type = fake::V(view).type; return PRO_TK_NO_ERROR; }
ProError ProDrawingViewParentGet(ProDrawing drawing, ProView view, ProView* parent)
{
    fake::Api(); *parent = nullptr;
    if (fake::V(view).parent_id != 0)
        return ProDrawingViewInit(drawing, fake::V(view).parent_id, parent);
    return PRO_TK_E_NOT_FOUND;
}
ProError ProDrawingViewOutlineGet(ProDrawing drawing, ProView view, ProPoint3d outline[2])
{
    fake::Api(); if (fake::fail_outline) return PRO_TK_GENERAL_ERROR;
    auto& data = fake::V(view);
    double scale = data.scale;
    if (data.type == PRO_VIEW_PROJECTION)
        for (const auto& parent : fake::M(reinterpret_cast<ProMdl>(drawing)).views)
            if (parent.id == data.parent_id) scale = parent.scale;
    const double base_scale = fake::hook_fixture && data.type != PRO_VIEW_DETAIL ? .1 : 1;
    const double width = data.width * data.geometry * scale / base_scale;
    const double height = data.height * data.geometry_y * scale / base_scale;
    outline[0][0] = data.x - width / 2; outline[1][0] = data.x + width / 2;
    outline[0][1] = data.y - height / 2; outline[1][1] = data.y + height / 2;
    outline[0][2] = outline[1][2] = 0;
    if (fake::nan_outline) outline[0][0] = std::numeric_limits<double>::quiet_NaN();
    return PRO_TK_NO_ERROR;
}
ProError ProDrawingViewScaleGet(ProDrawing, ProView view, double* scale)
{ fake::Api(); *scale = fake::V(view).scale; return PRO_TK_NO_ERROR; }
ProError ProDrawingViewScaleSet(ProDrawing drawing, ProView view, double scale)
{ fake::Api(); fake::ActiveDrawing(drawing); CHECK(fake::M(reinterpret_cast<ProMdl>(drawing)).sheet == fake::V(view).sheet); fake::V(view).scale = scale; return PRO_TK_NO_ERROR; }
ProError ProDrawingViewMove(ProDrawing drawing, ProView view, ProVector move)
{
    fake::Api(); fake::ActiveDrawing(drawing);
    if (fake::fail_annotation_move && !fake::annotations.empty()) return PRO_TK_GENERAL_ERROR;
    auto& current = fake::V(view);
    if (current.type == PRO_VIEW_PROJECTION) CHECK(std::abs(move[0]) < 0.1);
    current.x += move[0]; current.y += move[1];
    for (auto& note : fake::annotations) if (note.view_id == current.id && !fake::ignore_annotation_move)
    { note.x += move[0]; note.y += move[1]; ++fake::annotation_moves; }
    for (auto& child : fake::M(reinterpret_cast<ProMdl>(drawing)).views)
        if (child.parent_id == current.id && child.type == PRO_VIEW_PROJECTION) child.x += move[0];
    return PRO_TK_NO_ERROR;
}
ProError ProDrawingCurrentSheetGet(ProDrawing drawing, int* sheet)
{ fake::Api(); *sheet = fake::M(reinterpret_cast<ProMdl>(drawing)).sheet; return PRO_TK_NO_ERROR; }
ProError ProDrawingCurrentSheetSet(ProDrawing drawing, int sheet)
{ fake::Api(); fake::ActiveDrawing(drawing); fake::M(reinterpret_cast<ProMdl>(drawing)).sheet = sheet; return PRO_TK_NO_ERROR; }
ProError ProDrawingSheetsCount(ProDrawing, int* count)
{ fake::Api(); *count = fake::hook_fixture ? 1 : 2; return PRO_TK_NO_ERROR; }
ProError ProDwgSheetRegenerate(ProDrawing drawing, int sheet)
{
    fake::Api(); fake::ActiveDrawing(drawing);
    CHECK(fake::M(reinterpret_cast<ProMdl>(drawing)).sheet == sheet);
    fake::last_regenerated_model = reinterpret_cast<ProMdl>(drawing);
    ++fake::regen_count;
    auto& model = fake::M(reinterpret_cast<ProMdl>(drawing));
    if (model.laser_drawing && ++model.laser_regens == 2 && fake::cleanup_failure == "regen")
        return PRO_TK_GENERAL_ERROR;
    return fake::fail_regen ? PRO_TK_GENERAL_ERROR : PRO_TK_NO_ERROR;
}
ProError ProDrawingSolidsCollect(ProDrawing drawing, ProSolid** solids)
{ fake::Api(); fake::Array(fake::M(reinterpret_cast<ProMdl>(drawing)).solids, solids); return PRO_TK_NO_ERROR; }
ProError ProDrawingSolidReplace(ProDrawing drawing, ProSolid from, ProSolid to, ProBoolean)
{
    fake::Api(); if (fake::fail_replace) return PRO_TK_GENERAL_ERROR;
    auto& data = fake::M(reinterpret_cast<ProMdl>(drawing));
    for (auto& solid : data.solids) if (solid == from) solid = to;
    for (auto& view : data.views) { view.geometry = 0.5; view.geometry_y = 0.5; }
    if (fake::hook_fixture)
    {
        double length = 0, height = 0;
        CHECK(swscanf_s(fake::M(reinterpret_cast<ProMdl>(to)).name.c_str(),
            L"HOOK_ON_%lf_%lf", &length, &height) == 2);
        for (auto& view : data.views)
        {
            view.geometry = 1; view.geometry_y = 1;
            if (view.id == 3 || view.id == 4) view.geometry = (length + 26) / 1226;
            if (view.id == 4) view.geometry_y = height / 600;
            if (view.id == 7)
            {
                view.geometry = (length + 101.15) / 1301.15;
                view.geometry_y = (height + 27.7) / 627.7;
            }
        }
    }
    return PRO_TK_NO_ERROR;
}
ProError ProDrawingCurrentsolidSet(ProDrawing, ProSolid) { fake::Api(); return PRO_TK_NO_ERROR; }
ProError ProDwgcreateErrsCountGet(ProDwgcreateErrs, int* count) { *count = 0; return PRO_TK_NO_ERROR; }
ProError ProDwgcreateErrsFree(ProDwgcreateErrs*) { return PRO_TK_NO_ERROR; }
ProError ProDwgcreateErrObjNameGet(ProDrawing, ProDwgcreateErrs, int, ProName) { return PRO_TK_GENERAL_ERROR; }
ProError ProDwgcreateErrTypeGet(ProDwgcreateErrs, int, ProDwgcreateErrType*) { return PRO_TK_GENERAL_ERROR; }
ProError ProMdlToModelitem(ProMdl, ProModelitem*) { return PRO_TK_GENERAL_ERROR; }
ProError ProParameterInit(ProModelitem*, ProName, ProParameter*) { return PRO_TK_GENERAL_ERROR; }
ProError ProParameterValueGet(ProParameter*, ProParamvalue*) { return PRO_TK_GENERAL_ERROR; }
ProError ProDimensionSymbolGet(ProDimension*, ProName) { return PRO_TK_GENERAL_ERROR; }
ProError ProDimensionValueGet(ProDimension*, double*) { return PRO_TK_GENERAL_ERROR; }
ProError ProSolidDimensionVisit(ProSolid solid, ProBoolean reference, ProDimensionVisitAction action,
    ProDimensionFilterAction filter, ProAppData data)
{
    fake::Api();
    auto& active = fake::M(fake::windows[fake::active_window]);
    if (!active.laser_drawing || fake::cleanup_failure == "model_dimensions") return PRO_TK_GENERAL_ERROR;
    CHECK(filter == nullptr);
    if (active.laser_dimensions.empty()) return PRO_TK_E_NOT_FOUND;
    for (int id : {0, 1})
    {
        ProDimension dim = {}; dim.owner = reinterpret_cast<ProMdl>(solid);
        dim.type = reference ? PRO_REF_DIMENSION : PRO_DIMENSION; dim.id = id;
        const ProError err = action(&dim, PRO_TK_NO_ERROR, data);
        if (err != PRO_TK_NO_ERROR) return err;
    }
    return PRO_TK_NO_ERROR;
}
ProError ProDrawingDimensionVisit(ProDrawing drawing, ProType type, ProDimensionVisitAction action,
    ProDimensionFilterAction filter, ProAppData data)
{
    fake::Api(); fake::ActiveDrawing(drawing); CHECK(filter == nullptr);
    auto& model = fake::M(reinterpret_cast<ProMdl>(drawing)); CHECK(model.laser_drawing);
    if (fake::cleanup_failure == "drawing_dimensions") return PRO_TK_GENERAL_ERROR;
    if (model.laser_dimensions.empty()) return PRO_TK_E_NOT_FOUND;
    for (int id : {0, 1})
    {
        ProDimension dim = {}; dim.owner = reinterpret_cast<ProMdl>(drawing); dim.type = type; dim.id = id;
        const ProError err = action(&dim, PRO_TK_NO_ERROR, data);
        if (err != PRO_TK_NO_ERROR) return err;
    }
    return PRO_TK_NO_ERROR;
}
ProError ProAnnotationIsShown(ProAnnotation* annotation, ProDrawing drawing, ProBoolean* shown)
{
    fake::Api(); fake::ActiveDrawing(drawing);
    auto& model = fake::M(reinterpret_cast<ProMdl>(drawing)); CHECK(model.laser_drawing);
    const bool symbol = annotation->type == PRO_SYMBOL_INSTANCE;
    if (fake::cleanup_failure == (symbol ? "read_symbol" : "read_dimension")) return PRO_TK_GENERAL_ERROR;
    *shown = (symbol ? model.laser_symbols.at(annotation->id) :
        annotation->id == 0 && model.laser_dimensions.at({annotation->owner, annotation->type})) ? PRO_B_TRUE : PRO_B_FALSE;
    return PRO_TK_NO_ERROR;
}
ProError ProDrawingAnnotationErase(ProDrawing drawing, ProAnnotation* annotation)
{
    fake::Api(); fake::ActiveDrawing(drawing);
    auto& model = fake::M(reinterpret_cast<ProMdl>(drawing)); CHECK(model.laser_drawing);
    CHECK(annotation->id == 0);
    if (fake::cleanup_failure == "erase_dimension") return PRO_TK_GENERAL_ERROR;
    model.laser_dimensions.at({annotation->owner, annotation->type}) = false;
    return PRO_TK_NO_ERROR;
}
ProError ProDrawingDtlsyminstsCollect(ProDrawing drawing, int sheet, ProDtlsyminst** symbols)
{
    fake::Api(); fake::ActiveDrawing(drawing); CHECK(sheet == 1);
    auto& model = fake::M(reinterpret_cast<ProMdl>(drawing)); CHECK(model.laser_drawing);
    if (fake::cleanup_failure == "collect_symbols") return PRO_TK_GENERAL_ERROR;
    if (model.laser_symbols.empty()) return PRO_TK_E_NOT_FOUND;
    std::vector<ProDtlsyminst> items;
    for (size_t i = 0; i < model.laser_symbols.size(); ++i)
    {
        ProDtlsyminst item = {}; item.type = PRO_SYMBOL_INSTANCE; item.id = static_cast<int>(i);
        item.owner = reinterpret_cast<ProMdl>(drawing); items.push_back(item);
    }
    fake::Array(items, symbols); return PRO_TK_NO_ERROR;
}
ProError ProDtlsyminstRemove(ProDtlsyminst* symbol)
{
    fake::Api(); fake::ActiveDrawing(reinterpret_cast<ProDrawing>(symbol->owner));
    auto& model = fake::M(symbol->owner); CHECK(model.laser_drawing);
    CHECK(model.laser_symbols.at(symbol->id));
    if (fake::cleanup_failure == "remove_symbol") return PRO_TK_GENERAL_ERROR;
    model.laser_symbols.at(symbol->id) = false; return PRO_TK_NO_ERROR;
}
int ProTKPrintf(const char*, ...) { fake::Api(); return 0; }
ProError ProConfigoptSet(ProName, ProPath) { return PRO_TK_NO_ERROR; }
ProError ProCmdActionAdd(char*, uiCmdCmdActFn, uiCmdPriority, uiCmdAccessFn, ProBoolean, ProBoolean, uiCmdCmdId*) { return PRO_TK_NO_ERROR; }
ProError ProCmdCmdIdFind(char*, uiCmdCmdId*) { return PRO_TK_NO_ERROR; }
ProError ProCmdDesignate(uiCmdCmdId, ProCmdItemLabel, ProCmdLineHelp, ProCmdDescription, ProFileName) { return PRO_TK_NO_ERROR; }
ProError ProCmdIconSet(uiCmdCmdId, ProCmdItemIcon) { return PRO_TK_NO_ERROR; }
ProError ProMenubarmenuPushbuttonAdd(ProMenuItemName, ProMenuItemName, ProMenuItemLabel, ProMenuLineHelp, ProMenuItemName, ProBoolean, uiCmdCmdId, ProFileName) { return PRO_TK_NO_ERROR; }

struct AnnotationSnapshot { fake::Annotation note; ProMdl owner; };
ProError ProDrawingSheetSizeGet(ProDrawing, int, ProPlotPaperSize*, double* width, double* height)
{ fake::Api(); *width=420; *height=297; return PRO_TK_NO_ERROR; }
ProError ProDrawingSheetTrfGet(ProDrawing, int, ProName, ProMatrix matrix)
{
    fake::Api(); memset(matrix,0,sizeof(ProMatrix));
    matrix[0][0]=matrix[1][1]=matrix[2][2]=.42;
    matrix[3][1]=-28.688; matrix[3][3]=1;
    return PRO_TK_NO_ERROR;
}
ProError ProDrawingSheetUnitsGet(ProDrawing, int, ProUnititem*) { fake::Api(); return PRO_TK_NO_ERROR; }
ProError ProUnitInit(ProMdl, ProName, ProUnititem*) { fake::Api(); return PRO_TK_NO_ERROR; }
ProError ProUnitConversionCalculate(ProUnititem*, ProUnititem*, ProUnitConversion* conversion)
{ fake::Api(); conversion->scale=1; conversion->offset=0; return PRO_TK_NO_ERROR; }
ProError ProDrawingDtlnotesCollect(ProDrawing drawing, ProDtlsymdef*, int sheet, ProDtlnote** notes)
{
    fake::Api();
    auto& model = fake::M(reinterpret_cast<ProMdl>(drawing));
    if (model.laser_drawing && fake::cleanup_failure == "collect_notes") return PRO_TK_GENERAL_ERROR;
    const auto& source = model.laser_drawing ? model.laser_notes : fake::annotations;
    if(source.empty() || sheet!=1) return PRO_TK_E_NOT_FOUND;
    std::vector<ProDtlnote> values;
    for(size_t i=0;i<source.size();++i) {
        ProDtlnote note={};note.id=static_cast<int>(i);note.owner=reinterpret_cast<ProMdl>(drawing);note.type=PRO_NOTE;
        values.push_back(note);
    }
    fake::Array(values,notes);return PRO_TK_NO_ERROR;
}
ProError ProDtlnoteDataGet(ProDtlnote* note, ProDtlsymdef*, ProDisplayMode mode, ProDtlnotedata* data)
{
    fake::Api(); CHECK(mode==PRODISPMODE_SYMBOLIC);
    auto& model = fake::M(note->owner);
    if (model.laser_drawing && fake::cleanup_failure == "read_note") return PRO_TK_GENERAL_ERROR;
    const auto& source = model.laser_drawing ? model.laser_notes : fake::annotations;
    *data=reinterpret_cast<ProDtlnotedata>(new AnnotationSnapshot{source.at(note->id),note->owner});
    ++fake::annotation_data_live;return PRO_TK_NO_ERROR;
}
ProError ProDtlnotedataFree(ProDtlnotedata data)
{ delete reinterpret_cast<AnnotationSnapshot*>(data);--fake::annotation_data_live;return PRO_TK_NO_ERROR; }
ProError ProDtlnotedataIsDisplayed(ProDtlnotedata data, ProBoolean* displayed)
{ *displayed=reinterpret_cast<AnnotationSnapshot*>(data)->note.displayed?PRO_B_TRUE:PRO_B_FALSE;return PRO_TK_NO_ERROR; }
ProError ProDtlnoteRemove(ProDtlnote* note)
{
    fake::Api(); fake::ActiveDrawing(reinterpret_cast<ProDrawing>(note->owner));
    auto& model = fake::M(note->owner); CHECK(model.laser_drawing);
    CHECK(model.laser_notes.at(note->id).displayed);
    if (fake::cleanup_failure == "remove_note") return PRO_TK_GENERAL_ERROR;
    model.laser_notes.at(note->id).displayed = false; return PRO_TK_NO_ERROR;
}
ProError ProDtlnotedataAttachmentGet(ProDtlnotedata data, ProDtlattach* attachment)
{
    *attachment=reinterpret_cast<ProDtlattach>(new AnnotationSnapshot(*reinterpret_cast<AnnotationSnapshot*>(data)));
    ++fake::annotation_attach_live;return PRO_TK_NO_ERROR;
}
ProError ProDtlattachFree(ProDtlattach attachment)
{ delete reinterpret_cast<AnnotationSnapshot*>(attachment);--fake::annotation_attach_live;return PRO_TK_NO_ERROR; }
ProError ProDtlattachGet(ProDtlattach attachment, ProDtlattachType* type, ProView* view, ProVector point, ProSelection* reference)
{
    auto& item=*reinterpret_cast<AnnotationSnapshot*>(attachment);
    *type=PRO_DTLATTACHTYPE_FREE;*view=nullptr;*reference=nullptr;
    point[0]=item.note.x;point[1]=item.note.y;point[2]=0;
    if(item.note.view_id!=0) CHECK(ProDrawingViewInit(reinterpret_cast<ProDrawing>(item.owner),item.note.view_id,view)==PRO_TK_NO_ERROR);
    return PRO_TK_NO_ERROR;
}
ProError ProDtlnotedataLinesCollect(ProDtlnotedata data, ProDtlnoteline** lines)
{
    std::vector<ProDtlnoteline> values(reinterpret_cast<AnnotationSnapshot*>(data)->note.lines,nullptr);
    fake::Array(values,lines);return PRO_TK_NO_ERROR;
}
ProError ProDtlnoteLineEnvelopeGet(ProDtlnote* note, int line, ProVector points[4])
{
    if(fake::fail_annotation_measure) return PRO_TK_GENERAL_ERROR;
    auto& item=fake::annotations.at(note->id);
    const double x=item.x, y=item.y-line*item.height;
    // Deliberately rotate corner order, so implementations must inspect all 4.
    double corners[4][2]={{x+item.width,y},{x+item.width,y-item.height},{x,y},{x,y-item.height}};
    for(int i=0;i<4;++i){points[i][0]=corners[i][0];points[i][1]=corners[i][1];points[i][2]=0;}
    return PRO_TK_NO_ERROR;
}

void TestAnnotationFrame()
{
    auto drawing=[]() {
        fake::Reset(0);
        ProMdl mdl=fake::Add(L"ANNOTATION_TEST",PRO_MDL_DRAWING);
        fake::M(mdl).views={{10,1,300,400,80,40},
            {11,1,300,280,80,40,1,1,1,PRO_VIEW_PROJECTION,10},
            {12,1,500,220,80,40,1,1,1,PRO_VIEW_DETAIL,10}};
        fake::windows[1]=mdl;
        fake::annotations={{10,180,790,15,18,true,2,L"&view_name"}};
        return reinterpret_cast<ProDrawing>(mdl);
    };
    ProDrawing drw=drawing();
    auto before=fake::M(reinterpret_cast<ProMdl>(drw)).views;
    CHECK(drawing_annotations::Fit(drw,1,{12,11,10},nullptr)); // Children deliberately precede parent.
    CHECK(fake::annotation_moves==1);
    CHECK(fake::annotations[0].text==L"&view_name");
    CHECK(fake::annotations[0].y*.42-28.688 <=277.001);
    const auto& after=fake::M(reinterpret_cast<ProMdl>(drw)).views;
    double dy=after[0].y-before[0].y;
    CHECK(dy<0);
    for(size_t i=0;i<after.size();++i) {
        CHECK(std::abs(after[i].y-before[i].y-(i==0?dy:0))<.001);
        CHECK(std::abs(after[i].x-before[i].x)<.001);
        CHECK(after[i].scale==before[i].scale);
    }
    CHECK(drawing_annotations::Fit(drw,1,{10,11,12},nullptr));
    CHECK(fake::annotation_moves==1); // Repeated calls leave fitted layout unchanged.
    CHECK(fake::arrays.empty() && fake::annotation_data_live==0 && fake::annotation_attach_live==0);
    puts("PASS detail callouts inside frame; unaffected views, scale and symbolic references preserved");

    for(auto position : {std::pair<double,double>{20,400},{990,400},{300,60}}) {
        drw=drawing();fake::annotations[0].x=position.first;fake::annotations[0].y=position.second;
        CHECK(drawing_annotations::Fit(drw,1,{10,11,12},nullptr));
        const auto& note=fake::annotations[0];
        CHECK(note.x*.42>=21.999 && (note.x+note.width)*.42<=413.001);
        CHECK((note.y-2*note.height)*.42-28.688>=6.999 && note.y*.42-28.688<=277.001);
    }
    drw=drawing(); fake::annotations[0].view_id=0; // Background note outside sheet.
    CHECK(drawing_annotations::Fit(drw,1,{10,11,12},nullptr)); CHECK(fake::annotation_moves==0);
    drw=drawing(); fake::annotations[0].displayed=false;
    CHECK(drawing_annotations::Fit(drw,1,{10,11,12},nullptr)); CHECK(fake::annotation_moves==0);
    puts("PASS all frame edges and multiline envelopes; background and hidden notes excluded");

    for(int failure=0;failure<4;++failure) {
        drw=drawing();
        if(failure==0) fake::fail_annotation_measure=true;
        if(failure==1) fake::fail_annotation_move=true;
        if(failure==2) fake::ignore_annotation_move=true;
        if(failure==3) fake::annotations[0].width=2000;
        CHECK(!drawing_annotations::Fit(drw,1,{10,11,12},nullptr));
        CHECK(fake::arrays.empty() && fake::annotation_data_live==0 && fake::annotation_attach_live==0);
    }
    drw=drawing();fake::M(reinterpret_cast<ProMdl>(drw)).views[1].y=320;
    CHECK(!drawing_annotations::Fit(drw,1,{10,11,12},nullptr)); // Would collide after correction.
    fake::Reset(3);fake::annotations={{10,180,790,2000,18,true,1,L"&view_name"}};
    fake::Run();
    CHECK(fake::saved.empty() && fake::pdf_exports.empty() && fake::dxf_exports.empty());
    CHECK(fake::LoadedDrawings()==1 && fake::retrieve_count==2);
    puts("PASS annotation errors, collisions and oversized views prevent save/export and retain the drawing");
}

void TestReadableScales()
{
    const auto ratio = [](double limit, double denominator) {
        CHECK(std::abs(ReadableScaleAtMost(limit) - 1.0 / denominator) < 1e-12);
    };
    ratio(0.034, 30); // Formerly 1:40: 1:30 is 33% larger and still fits.
    ratio(0.0301, 35); // Prefer a round denominator to 1:34 with a small size loss.
    ratio(0.067, 15); // A familiar ratio missing from decimal-factor rounding.
    ratio(0.014, 75);
    ratio(0.126, 8);  // Do not halve the view to reach 1:10.
    ratio(0.115, 10); // Prefer 1:10 over 1:9 when the loss is only 10%.
    ratio(0.41, 2.5);
    ratio(0.499, 2.5);
    ratio(0.099, 11); // 1:10 does not fit: never round upward across a real limit.
    ratio(0.1 * (1.0 - 1e-12), 10); // Ignore floating-point measurement noise.
    CHECK(ReadableScaleAtMost(1.0) == 1.0);
    CHECK(ReadableScaleAtMost(2.7) == 2.5);
    CHECK(ReadableScaleAtMost(6.1) == 6.0);
    for (double invalid : {0.0, -1.0, std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::quiet_NaN()}) CHECK(ReadableScaleAtMost(invalid) == 0.0);
    double previous = 0;
    for (int i = 0; i <= 12000; ++i)
    {
        const double limit = std::pow(10.0, -6.0 + i / 2000.0);
        const double chosen = ReadableScaleAtMost(limit);
        CHECK(chosen > 0 && chosen <= limit * (1.0 + 1e-10));
        CHECK(chosen >= previous - 1e-12);
        CHECK(chosen >= (0.9 - 1e-10) / std::ceil(1.0 / limit));
        const double denominator = 1.0 / chosen;
        CHECK(std::abs(denominator - std::round(denominator)) < 1e-7 ||
            std::abs(denominator - 2.5) < 1e-10);
        previous = chosen;
    }
    CHECK(ScaleRatio(1.0 / 30.0) == "1:30");
    CHECK(ScaleRatio(0.4) == "1:2.5");
    CHECK(ScaleRatio(2.5) == "2.5:1");
    puts("PASS readable ratios: fitting bounds, familiar scales, integer fallback and monotonic selection");
}

int main()
{
    try
    {
        TestReadableScales();
        TestAnnotationFrame();
        CreateDirectoryW(L"x64\\Tests\\runtime", nullptr);
        CreateDirectoryW(L"x64\\Tests\\runtime\\config", nullptr);
        FILE* config = nullptr;
        CHECK(_wfopen_s(&config, L"x64\\Tests\\runtime\\config\\panel_drawings.cfg", L"w") == 0);
        fputs("TEMPLATE TEST_TEMPLATE\nDXF_TEMPLATE FLAT_TO_DXF\nFLAT_SUFFIX _FLAT\n", config);
        fclose(config);
        for (const char* failure : {"current_model", "model_type", "model_window", "directory",
                "family_init", "family_check", "family_visit"})
        {
            fake::Reset(3); fake::startup_failure = failure; fake::Run();
            CHECK(fake::ui_error_messages == 1 && !fake::last_error_message.empty());
            CHECK(fake::ui_open_count == 0 && fake::retrieve_count == 0 && fake::saved.empty());
            CHECK(fake::arrays.empty() && !g_batch && !g_command_running);
        }
        fake::Reset(3); fake::M(fake::generic).type = PRO_MDL_DRAWING; fake::Run();
        CHECK(fake::ui_error_messages == 1 && fake::last_error_message.find(L"model window") != std::wstring::npos);
        CHECK(fake::ui_open_count == 0 && fake::retrieve_count == 0);
        fake::Reset(0); fake::Run();
        CHECK(fake::ui_error_messages == 1 && fake::last_error_message.find(L"FLAT_SUFFIX") != std::wstring::npos);
        puts("PASS startup failures and empty candidate lists show actionable messages without loading models");

        for (int metadata : {1, 2})
        {
            fake::Reset(12); fake::flat_metadata_mode = metadata; fake::Run();
            CHECK(fake::saved.size() == 12 && fake::dxf_exports.size() == 12);
            CHECK(fake::ui_error_messages == 0 && fake::flat_metadata_calls == 0);
            CHECK(fake::retrieve_count == 24);
            for (const auto& name : fake::saved) CHECK(!EndsWithName(name, L"_FLAT"));
        }
        puts("PASS folded rows marked flat by Creo and ordinary family pairs remain selectable by suffix");
        fake::Reset(5);
        fake::selection_mode = fake::SelectionMode::Subset;
        fake::picked_rows = {3, 1};
        fake::reenter_selector = true;
        fake::Run();
        CHECK(fake::saved == std::vector<std::wstring>({L"PANEL_2", L"PANEL_4"}));
        CHECK(fake::pdf_exports == std::vector<std::wstring>({
            L"C:\\selected_pdf_output\\PANEL_2.pdf",
            L"C:\\selected_pdf_output\\PANEL_4.pdf"}));
        CHECK(fake::dxf_exports == std::vector<std::wstring>({
            L"C:\\selected_pdf_output\\PANEL_2.dxf",
            L"C:\\selected_pdf_output\\PANEL_4.dxf"}));
        CHECK(fake::dxf_flat_models == std::vector<std::wstring>({
            L"PANEL_2_FLAT", L"PANEL_4_FLAT"}));
        CHECK(fake::retrieve_count == 4);
        CHECK(fake::ui_open_count == 1 && fake::ui_destroy_count == 1);
        CHECK(fake::ui_resource_attempts == 0);
        puts("PASS manual checkbox pre-commit callbacks refresh count; selected subset and family order");
        puts("PASS programmatic dialog works when all resource-file loads fail");

        fake::Reset(5);
        fake::selection_mode = fake::SelectionMode::ClearThenSubset;
        fake::picked_rows = {4};
        fake::Run();
        CHECK(fake::saved == std::vector<std::wstring>({L"PANEL_5"}));
        CHECK(fake::dxf_exports.size() == 1);
        CHECK(fake::retrieve_count == 2);
        puts("PASS select all, clear selection, and create one checked instance");

        for (auto mode : {fake::SelectionMode::Cancel, fake::SelectionMode::Close, fake::SelectionMode::Empty})
        {
            fake::Reset(5); fake::selection_mode = mode; fake::Run();
            CHECK(fake::saved.empty() && fake::dxf_exports.empty() && fake::retrieve_count == 0);
            CHECK(fake::ui_destroy_count == 1);
        }
        fake::Reset(0); fake::Run(); CHECK(fake::ui_open_count == 0);
        puts("PASS cancel, window close, empty selection and empty family: no drawings or retrieval");

        fake::Reset(5); fake::cancel_pdf_directory = true; fake::Run();
        CHECK(fake::saved.empty() && fake::pdf_exports.empty() && fake::retrieve_count == 0);
        fake::Reset(5); fake::fail_pdf_options = true; fake::Run();
        CHECK(fake::saved.empty() && fake::pdf_exports.empty() && fake::retrieve_count == 0);
        puts("PASS PDF folder cancellation and options failure abort before retrieving models");

        for (bool* failure : {&fake::fail_ui_create, &fake::fail_ui_activate, &fake::fail_ui_read,
                &fake::fail_ui_set, &fake::mixed_ui_state, &fake::fail_ui_on_click, &fake::fail_ui_component})
        {
            fake::Reset(5); *failure = true; fake::Run();
            CHECK(fake::saved.empty() && fake::retrieve_count == 0);
            CHECK(fake::ui_open_count == fake::ui_destroy_count);
            CHECK(fake::ui_error_messages > 0);
        }
        puts("PASS selector resource/API/state failures abort without falling back to all instances");

        fake::Reset(5);
        fake::hook_fixture = true;
        fake::M(fake::generic).name = L"HOOK_ON_1200_600";
        fake::M(fake::generic_flat).name = L"HOOK_ON_1200_600_FLAT";
        fake::names = {L"HOOK_ON_600_300", L"HOOK_ON_600_600", L"HOOK_ON_2200_1600", L"HOOK_ON_4500_3000", L"HOOK_ON_1000_500"};
        fake::Run();
        CHECK(fake::saved.size() == 5);
        CHECK(fake::dxf_exports.size() == 5);
        CHECK(fake::max_drawings == 1);
        CHECK(fake::max_windows == 2);
        CHECK(std::abs(fake::saved_root_scales.at(L"HOOK_ON_600_300") - 0.2) < 1e-8);
        CHECK(std::abs(fake::saved_root_scales.at(L"HOOK_ON_600_600") - 1.0 / 7.0) < 1e-8);
        CHECK(std::abs(fake::saved_root_scales.at(L"HOOK_ON_4500_3000") - 1.0 / 35.0) < 1e-8);
        puts("PASS real-template regression: all 5 sizes saved with clearances and projection alignment");

        fake::Reset(0);
        fake::hook_fixture = true;
        fake::M(fake::generic).name = L"HOOK_ON_1200_600";
        fake::M(fake::generic_flat).name = L"HOOK_ON_1200_600_FLAT";
        for (int width : {300, 600, 1000, 2200, 4500})
            for (int height : {300, 600, 1000, 2200, 4500})
                fake::names.push_back(L"HOOK_ON_" + std::to_wstring(width) + L"_" + std::to_wstring(height));
        fake::Run();
        CHECK(fake::saved.size() == 25);
        CHECK(fake::dxf_exports.size() == 25);
        CHECK(fake::max_models == 5);
        puts("PASS 25 wide/tall/square sizes on the measured template; bounded session size");
        fake::Reset(100);
        fake::nested_command = true;
        fake::Run();
        CHECK(fake::saved.size() == 100);
        CHECK(fake::dxf_exports.size() == 100);
        CHECK(fake::max_drawings == 1);
        CHECK(fake::max_windows == 2);
        CHECK(fake::max_models == 5); // Generic + generic flat + one instance pair + one drawing.
        CHECK(fake::LoadedDrawings() == 0);
        CHECK(fake::windows.size() == 1);
        CHECK(fake::retrieve_count == 200);
        CHECK(fake::regen_count == 800); // 600 layout passes plus DXF before/after cleanup per item.
        for (const auto& model : fake::models)
            CHECK(!model->loaded || model.get() == reinterpret_cast<fake::Model*>(fake::generic) ||
                model.get() == reinterpret_cast<fake::Model*>(fake::generic_flat));
        puts("PASS 100 instances, 2 sheets, 4 roots: bounded drawings/windows, cleanup, batching, re-entry");

        fake::Reset(2);
        const ProMdl normal = fake::Add(L"PANEL_2", PRO_MDL_PART);
        const ProMdl flat = fake::Add(L"PANEL_2_FLAT", PRO_MDL_PART);
        const ProMdl existing = fake::Add(L"PANEL_1", PRO_MDL_DRAWING);
        fake::Run();
        CHECK(fake::saved.size() == 1);
        CHECK(fake::dxf_exports.size() == 1);
        CHECK(fake::retrieve_count == 0);
        CHECK(fake::M(normal).loaded && fake::M(flat).loaded && fake::M(existing).loaded);
        puts("PASS pre-existing drawing and instances preserved; no redundant retrieval");

        fake::Reset(3);
        fake::absent_flat = L"PANEL_2_FLAT";
        fake::Run();
        CHECK(fake::saved.size() == 2);
        CHECK(fake::pdf_exports.size() == 2);
        CHECK(fake::dxf_exports.size() == 2);
        CHECK(fake::retrieve_count == 4);
        puts("PASS missing flat skipped before retrieval, later instances continue");

        fake::Reset(3); fake::fail_pdf_export = true; fake::Run();
        CHECK(fake::saved.size() == 3 && fake::pdf_exports.empty());
        CHECK(fake::dxf_exports.size() == 3);
        CHECK(fake::LoadedDrawings() == 0 && fake::retrieve_count == 6);
        puts("PASS PDF export errors preserve saved drawings and continue the selected batch");

        fake::Reset(3); fake::fail_dxf_export = true; fake::Run();
        CHECK(fake::saved.size() == 3 && fake::pdf_exports.size() == 3);
        CHECK(fake::dxf_exports.empty() && fake::LoadedDrawings() == 0);
        fake::Reset(3); fake::fail_dxf_template = true; fake::Run();
        CHECK(fake::saved.size() == 3 && fake::pdf_exports.size() == 3);
        CHECK(fake::dxf_exports.empty() && fake::LoadedDrawings() == 0);
        puts("PASS DXF template/export errors keep DRW/PDF results and continue cleanup");

        fake::Reset(3); fake::empty_laser_annotations = true; fake::Run();
        CHECK(fake::dxf_exports.size() == 3 && fake::LoadedDrawings() == 0);
        for (const char* failure : {"collect_notes", "read_note", "remove_note", "collect_symbols",
                "read_symbol", "remove_symbol", "drawing_dimensions", "model_dimensions",
                "read_dimension", "erase_dimension", "regen"})
        {
            fake::Reset(3); fake::cleanup_failure = failure; fake::Run();
            CHECK(fake::saved.size() == 3 && fake::pdf_exports.size() == 3);
            CHECK(fake::dxf_exports.empty() && fake::LoadedDrawings() == 0 && fake::arrays.empty());
            CHECK(fake::annotation_data_live == 0);
        }
        puts("PASS clean DXF notes/symbols/drawing and model dimensions; failures prevent dirty export and continue batch");

        for (bool* failure : { &fake::fail_save, &fake::fail_regen, &fake::fail_replace,
                &fake::template_errors, &fake::fail_outline, &fake::invalid_view_handle, &fake::nan_outline })
        {
            fake::Reset(25); *failure = true; fake::Run();
            CHECK(fake::saved.empty()); CHECK(fake::LoadedDrawings() == 1);
            CHECK(fake::pdf_exports.empty() && fake::dxf_exports.empty());
            CHECK(fake::retrieve_count == 2);
        }
        puts("PASS save/regen/replace/template/outline/handle/NaN errors retain drawing and stop queue");

        fake::Reset(25); fake::fail_erase = true; fake::Run();
        CHECK(fake::saved.size() == 1); CHECK(fake::LoadedDrawings() == 1);
        CHECK(fake::retrieve_count == 2);
        puts("PASS failed cleanup stops before loading next instance");

        fake::Reset(25); fake::fail_schedule = true; fake::Run();
        CHECK(fake::models.size() == 2);
        fake::Reset(25); fake::fail_activate = true; fake::Run();
        CHECK(fake::saved.empty()); CHECK(fake::LoadedDrawings() == 1);
        puts("PASS callback registration and window activation failures");

        fake::Reset(25); RunPanelDrawings(nullptr, nullptr, nullptr);
        fake::working_directory = L"C:\\changed";
        fake::Pump(); CHECK(fake::retrieve_count == 0);
        puts("PASS changing working directory stops batch before writes");

        fake::Reset(25); RunPanelDrawings(nullptr, nullptr, nullptr);
        user_terminate(); CHECK(!fake::pending_action); CHECK(!g_batch);
        puts("PASS unload removes queued callback");
        return 0;
    }
    catch (const std::exception& error)
    {
        fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
