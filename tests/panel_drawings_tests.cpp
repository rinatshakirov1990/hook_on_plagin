// Contract tests use the real Creo 8 headers and a deterministic Toolkit simulation.
// They verify lifecycle/order/error handling; geometric correctness still requires Creo.
#include "../src/panel_drawings.cpp"
#include <map>
#include <stdexcept>
#include <functional>
#include <limits>

namespace fake
{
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
{ fake::Api(); wcscpy_s(path, PRO_PATH_SIZE, fake::working_directory.c_str()); return PRO_TK_NO_ERROR; }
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
{ fake::Api(); *model = fake::windows[fake::active_window]; return PRO_TK_NO_ERROR; }
ProError ProMdlnameInit(ProMdlName name, ProMdlfileType type, ProMdl* model)
{ fake::Api(); *model = fake::Find(name, static_cast<ProMdlType>(type)); return *model ? PRO_TK_NO_ERROR : PRO_TK_E_NOT_FOUND; }
ProError ProMdlTypeGet(ProMdl model, ProMdlType* type)
{ fake::Api(); *type = fake::M(model).type; return PRO_TK_NO_ERROR; }
ProError ProMdlNameGet(ProMdl model, ProName name)
{ fake::Api(); wcscpy_s(name, PRO_NAME_SIZE, fake::M(model).name.c_str()); return PRO_TK_NO_ERROR; }
ProError ProMdlExtensionGet(ProMdl, ProMdlExtension ext)
{ fake::Api(); wcscpy_s(ext, 4, L"prt"); return PRO_TK_NO_ERROR; }
ProError ProMdlWindowGet(ProMdl model, int* id)
{
    fake::Api();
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
{ fake::Api(); CHECK(model == fake::generic); *table = {}; return PRO_TK_NO_ERROR; }
ProError ProFamtableCheck(ProFamtable*) { fake::Api(); return PRO_TK_NO_ERROR; }
ProError ProFamtableInstanceVisit(ProFamtable* table, ProFamtableInstanceAction visit, ProFamtableInstanceFilter, ProAppData data)
{
    fake::Api();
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
{ fake::Api(); *flat = EndsWithName(instance->name, L"_FLAT") ? PRO_B_TRUE : PRO_B_FALSE; return PRO_TK_NO_ERROR; }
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
    auto& current = fake::V(view);
    if (current.type == PRO_VIEW_PROJECTION) CHECK(std::abs(move[0]) < 0.1);
    current.x += move[0]; current.y += move[1];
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
ProError ProSolidDimensionVisit(ProSolid, ProBoolean, ProDimensionVisitAction, ProDimensionFilterAction, ProAppData) { return PRO_TK_GENERAL_ERROR; }
int ProTKPrintf(const char*, ...) { fake::Api(); return 0; }
ProError ProConfigoptSet(ProName, ProPath) { return PRO_TK_NO_ERROR; }
ProError ProCmdActionAdd(char*, uiCmdCmdActFn, uiCmdPriority, uiCmdAccessFn, ProBoolean, ProBoolean, uiCmdCmdId*) { return PRO_TK_NO_ERROR; }
ProError ProCmdCmdIdFind(char*, uiCmdCmdId*) { return PRO_TK_NO_ERROR; }
ProError ProCmdDesignate(uiCmdCmdId, ProCmdItemLabel, ProCmdLineHelp, ProCmdDescription, ProFileName) { return PRO_TK_NO_ERROR; }
ProError ProCmdIconSet(uiCmdCmdId, ProCmdItemIcon) { return PRO_TK_NO_ERROR; }
ProError ProMenubarmenuPushbuttonAdd(ProMenuItemName, ProMenuItemName, ProMenuItemLabel, ProMenuLineHelp, ProMenuItemName, ProBoolean, uiCmdCmdId, ProFileName) { return PRO_TK_NO_ERROR; }

int main()
{
    try
    {
        CreateDirectoryW(L"x64\\Tests\\runtime", nullptr);
        CreateDirectoryW(L"x64\\Tests\\runtime\\config", nullptr);
        FILE* config = nullptr;
        CHECK(_wfopen_s(&config, L"x64\\Tests\\runtime\\config\\panel_drawings.cfg", L"w") == 0);
        fputs("TEMPLATE TEST_TEMPLATE\nDXF_TEMPLATE FLAT_TO_DXF\nFLAT_SUFFIX _FLAT\n", config);
        fclose(config);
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
        CHECK(std::abs(fake::saved_root_scales.at(L"HOOK_ON_600_600") - 0.1) < 1e-8);
        CHECK(std::abs(fake::saved_root_scales.at(L"HOOK_ON_4500_3000") - 0.025) < 1e-8);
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
        CHECK(fake::regen_count == 700); // 600 layout passes plus one DXF-sheet pass per item.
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
