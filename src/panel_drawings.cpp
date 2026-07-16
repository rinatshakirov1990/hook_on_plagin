#include <ProToolkit.h>
#include <ProArray.h>
#include <ProDrawing.h>
#include <ProDrawingView.h>
#include <ProFaminstance.h>
#include <ProFamtable.h>
#include <ProMdl.h>
#include <ProMenuBar.h>
#include <ProModelitem.h>
#include <ProParameter.h>
#include <ProSheetmetal.h>
#include <ProSolid.h>
#include <ProTKRunTime.h>
#include <ProUICmd.h>
#include <ProUIDialog.h>
#include <ProUILabel.h>
#include <ProUIList.h>
#include <ProUIPushbutton.h>
#include <ProUtil.h>
#include <ProWindows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace
{
constexpr wchar_t kConfigPath[] =
    L"C:\\\u0421++\\plagin_creo_8\\hook_on_plagin\\config\\panel_drawings.cfg";
constexpr wchar_t kLogPath[] =
    L"C:\\\u0421++\\plagin_creo_8\\hook_on_plagin\\panel_drawings.log";
constexpr wchar_t kMessageFile[] = L"panel_drawings.txt";
constexpr char kCommandIcon[] = "panel_drawings.png";
constexpr char kInstanceDialog[] = "panel_drawings_instances";
constexpr char kInstanceList[] = "panel_drawings_instance_list";
constexpr char kInstanceInstruction[] = "panel_drawings_instruction";
constexpr char kInstanceSelectAll[] = "panel_drawings_select_all";
constexpr char kInstanceClear[] = "panel_drawings_clear";
constexpr char kInstanceCreate[] = "panel_drawings_create";
constexpr char kInstanceCancel[] = "panel_drawings_cancel";

constexpr int kInstanceDialogCancelled = 0;
constexpr int kInstanceDialogConfirmed = 1;

struct TemplateRule
{
    double from = 0.0;
    double to = 0.0;
    std::wstring drawing_template;
};

struct TemplateConfig
{
    std::wstring default_template;
    std::wstring flat_suffix = L"_FLAT";
    std::wstring parameter_name;
    std::wstring dimension_symbol;
    std::vector<TemplateRule> rules;
};

struct VisitContext
{
    TemplateConfig config;
    ProMdl generic_model = nullptr;
    ProMdlType generic_type = PRO_MDL_UNUSED;
    int queued = 0;
    int skipped = 0;
    int failed = 0;
    FILE* log = nullptr;
};

struct InstanceNameCollection
{
    const TemplateConfig* config = nullptr;
    std::vector<std::wstring>* names = nullptr;
    int auxiliary_skipped = 0;
    FILE* log = nullptr;
};

struct InstanceSelectionDialogData
{
    std::vector<std::string> internal_names;
    std::vector<char*> internal_name_ptrs;
    FILE* log = nullptr;
};

enum class InstanceSelectionResult
{
    Confirmed,
    Cancelled,
    Failed
};

struct DimensionSearch
{
    std::wstring symbol;
    double value = 0.0;
    bool found = false;
};

struct DrawingViewLayout
{
    ProView view = nullptr;
    int view_id = 0;
    ProViewType view_type = PRO_VIEW_GENERAL;
    ProView scale_view = nullptr;
    int scale_view_id = 0;
    int sheet = 0;
    ProPoint3d outline[2] = {};
};

struct ViewScaleRequest
{
    ProView view = nullptr;
    int view_id = 0;
    double factor = 1.0;
};

struct ViewOutlineMeasurement
{
    const DrawingViewLayout* layout = nullptr;
    ProPoint3d outline[2] = {};
};

struct PendingDrawingLayout
{
    ProDrawing drawing = nullptr;
    std::wstring drawing_name;
    std::vector<DrawingViewLayout> layouts;
    int window_id = -1;
    int activation_attempts = 0;
};

std::vector<PendingDrawingLayout> g_pending_layouts;
size_t g_pending_layout_index = 0;
bool g_layout_action_pending = false;

constexpr double kOutlineTolerance = 0.1;
constexpr double kViewFitInset = 0.95;
constexpr double kScaleProbeFactor = 1.10;
constexpr double kScaleProbeSensitivity = 0.005;
constexpr double kMaxViewScaleUp = 4.0;
constexpr double kScaleChangeTolerance = 0.005;
constexpr double kGroupedViewTargetExpansion = 1.50;

template <size_t N>
void CopyWide(wchar_t (&target)[N], const std::wstring& source)
{
    wcsncpy_s(target, N, source.c_str(), _TRUNCATE);
}

std::wstring ToUpper(std::wstring value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(towupper(ch));
    });
    return value;
}

bool SameName(const std::wstring& left, const std::wstring& right)
{
    return ToUpper(left) == ToUpper(right);
}

bool EndsWithName(const std::wstring& value, const std::wstring& suffix)
{
    if (suffix.size() > value.size())
    {
        return false;
    }

    return SameName(value.substr(value.size() - suffix.size()), suffix);
}

void Log(FILE* file, const char* format, ...)
{
    if (file == nullptr)
    {
        return;
    }

    va_list args;
    va_start(args, format);
    vfprintf(file, format, args);
    va_end(args);
    fflush(file);
}

void LogResult(
    FILE* file,
    const std::wstring& instance_name,
    const char* result,
    ProError toolkit_status = PRO_TK_NO_ERROR)
{
    Log(file, "RESULT instance=%S result=%s toolkit_status=%d\n",
        instance_name.c_str(), result, toolkit_status);
}

FILE* OpenLog()
{
    FILE* file = nullptr;
    _wfopen_s(&file, kLogPath, L"a");
    return file;
}

bool LoadConfig(TemplateConfig* config, FILE* log)
{
    if (config == nullptr)
    {
        return false;
    }

    FILE* file = nullptr;
    if (_wfopen_s(&file, kConfigPath, L"r, ccs=UTF-8") != 0 || file == nullptr)
    {
        Log(log, "Cannot open config file: %S\n", kConfigPath);
        return false;
    }

    wchar_t line[512] = {};

    while (fgetws(line, static_cast<int>(std::size(line)), file) != nullptr)
    {
        wchar_t first[PRO_MDLNAME_SIZE] = {};
        wchar_t second[PRO_MDLNAME_SIZE] = {};
        wchar_t third[PRO_MDLNAME_SIZE] = {};

        if (line[0] == L'\0' || line[0] == L'#' || line[0] == L'\n')
        {
            continue;
        }

        const int word_count = swscanf_s(
            line,
            L"%179ls %179ls %179ls",
            first,
            static_cast<unsigned>(std::size(first)),
            second,
            static_cast<unsigned>(std::size(second)),
            third,
            static_cast<unsigned>(std::size(third)));

        if (word_count >= 2 && SameName(first, L"TEMPLATE"))
        {
            config->default_template = second;
            continue;
        }

        if (word_count >= 2 && SameName(first, L"FLAT_SUFFIX"))
        {
            config->flat_suffix = second;
            continue;
        }

        if (word_count == 3 && SameName(first, L"PARAM"))
        {
            config->parameter_name = second;
            config->dimension_symbol = third;
            continue;
        }

        double from = 0.0;
        double to = 0.0;
        wchar_t template_name[PRO_MDLNAME_SIZE] = {};
        if (swscanf_s(line, L"%lf %lf %179ls",
                      &from,
                      &to,
                      template_name,
                      static_cast<unsigned>(std::size(template_name))) == 3)
        {
            TemplateRule rule;
            rule.from = from;
            rule.to = to;
            rule.drawing_template = template_name;
            config->rules.push_back(rule);
        }
    }

    fclose(file);

    const bool has_default_template = !config->default_template.empty();
    const bool has_template_rules =
        !config->parameter_name.empty() && !config->rules.empty();
    if ((!has_default_template && !has_template_rules) || config->flat_suffix.empty())
    {
        Log(log,
            "Config is incomplete: template='%S', flat_suffix='%S', parameter='%S', rules=%zu\n",
            config->default_template.c_str(),
            config->flat_suffix.c_str(),
            config->parameter_name.c_str(),
            config->rules.size());
        return false;
    }

    Log(log, "Config: template='%S', flat_suffix='%S', rules=%zu\n",
        config->default_template.c_str(), config->flat_suffix.c_str(), config->rules.size());
    return true;
}

bool SelectTemplate(const TemplateConfig& config, double length, std::wstring* drawing_template)
{
    if (!config.default_template.empty())
    {
        *drawing_template = config.default_template;
        return true;
    }

    for (const TemplateRule& rule : config.rules)
    {
        if (length >= rule.from && length < rule.to)
        {
            *drawing_template = rule.drawing_template;
            return true;
        }
    }

    if (!config.rules.empty())
    {
        const TemplateRule& last = config.rules.back();
        if (length >= last.from && length <= last.to)
        {
            *drawing_template = last.drawing_template;
            return true;
        }
    }

    return false;
}

bool LengthFromName(const std::wstring& name, double* value)
{
    const size_t pos = name.find_last_of(L'_');
    if (pos == std::wstring::npos || pos + 1 >= name.size())
    {
        return false;
    }

    wchar_t* end = nullptr;
    const double parsed = wcstod(name.c_str() + pos + 1, &end);
    if (end == name.c_str() + pos + 1)
    {
        return false;
    }

    *value = parsed;
    return true;
}

bool LengthFromParameter(ProMdl model, const std::wstring& parameter_name, double* value)
{
    ProModelitem owner;
    ProName param_name = {};
    ProParameter parameter;
    ProParamvalue param_value;

    CopyWide(param_name, parameter_name);

    if (ProMdlToModelitem(model, &owner) != PRO_TK_NO_ERROR)
    {
        return false;
    }

    if (ProParameterInit(&owner, param_name, &parameter) != PRO_TK_NO_ERROR)
    {
        return false;
    }

    if (ProParameterValueGet(&parameter, &param_value) != PRO_TK_NO_ERROR)
    {
        return false;
    }

    if (param_value.type == PRO_PARAM_DOUBLE)
    {
        *value = param_value.value.d_val;
        return true;
    }

    if (param_value.type == PRO_PARAM_INTEGER)
    {
        *value = static_cast<double>(param_value.value.i_val);
        return true;
    }

    return false;
}

ProError DimensionVisitAction(ProDimension* dimension, ProError status, ProAppData data)
{
    if (status != PRO_TK_NO_ERROR || dimension == nullptr || data == nullptr)
    {
        return PRO_TK_NO_ERROR;
    }

    DimensionSearch* search = reinterpret_cast<DimensionSearch*>(data);
    ProName symbol = {};

    if (ProDimensionSymbolGet(dimension, symbol) == PRO_TK_NO_ERROR &&
        SameName(symbol, search->symbol))
    {
        double value = 0.0;
        if (ProDimensionValueGet(dimension, &value) == PRO_TK_NO_ERROR)
        {
            search->value = value;
            search->found = true;
            return PRO_TK_GENERAL_ERROR;
        }
    }

    return PRO_TK_NO_ERROR;
}

bool LengthFromDimension(ProMdl model, const std::wstring& dimension_symbol, double* value)
{
    DimensionSearch search;
    search.symbol = dimension_symbol;

    const ProError status = ProSolidDimensionVisit(
        reinterpret_cast<ProSolid>(model),
        PRO_B_FALSE,
        DimensionVisitAction,
        nullptr,
        reinterpret_cast<ProAppData>(&search));

    if ((status == PRO_TK_NO_ERROR || status == PRO_TK_GENERAL_ERROR) && search.found)
    {
        *value = search.value;
        return true;
    }

    return false;
}

bool GetLength(ProMdl model, const TemplateConfig& config, const std::wstring& instance_name, double* value)
{
    if (LengthFromParameter(model, config.parameter_name, value))
    {
        return true;
    }

    if (!config.dimension_symbol.empty() && LengthFromDimension(model, config.dimension_symbol, value))
    {
        return true;
    }

    return LengthFromName(instance_name, value);
}

void FillModelShortData(ProMdl model, const std::wstring& instance_name, ProMdlnameShortdata* model_data)
{
    if (model_data == nullptr)
    {
        return;
    }

    CopyWide(model_data->name, instance_name);
    if (ProMdlExtensionGet(model, model_data->type) != PRO_TK_NO_ERROR)
    {
        ProMdlType model_type = PRO_MDL_UNUSED;
        if (ProMdlTypeGet(model, &model_type) == PRO_TK_NO_ERROR && model_type == PRO_MDL_ASSEMBLY)
        {
            CopyWide(model_data->type, L"asm");
        }
        else
        {
            CopyWide(model_data->type, L"prt");
        }
    }
}

void LogDrawingCreateErrors(FILE* log, ProDrawing drawing, ProDwgcreateErrs errors)
{
    if (errors == nullptr)
    {
        return;
    }

    int count = 0;
    if (ProDwgcreateErrsCountGet(errors, &count) != PRO_TK_NO_ERROR)
    {
        return;
    }

    Log(log, "  template errors: %d\n", count);
    for (int i = 0; i < count; ++i)
    {
        ProDwgcreateErrType type;
        if (ProDwgcreateErrTypeGet(errors, i, &type) == PRO_TK_NO_ERROR)
        {
            Log(log, "  template error[%d] type=%d\n", i, static_cast<int>(type));
        }

        ProName object_name = {};
        if (ProDwgcreateErrObjNameGet(drawing, errors, i, object_name) == PRO_TK_NO_ERROR)
        {
            Log(log, "  invalid object[%d]=%S\n", i, object_name);
        }
    }
}

double OutlineWidth(const ProPoint3d outline[2])
{
    return outline[1][0] - outline[0][0];
}

double OutlineHeight(const ProPoint3d outline[2])
{
    return outline[1][1] - outline[0][1];
}

double OutlineCenter(const ProPoint3d outline[2], int coordinate)
{
    return (outline[0][coordinate] + outline[1][coordinate]) / 2.0;
}

bool OutlinesOverlap(const ProPoint3d left[2], const ProPoint3d right[2])
{
    return left[0][0] < right[1][0] - kOutlineTolerance &&
        left[1][0] > right[0][0] + kOutlineTolerance &&
        left[0][1] < right[1][1] - kOutlineTolerance &&
        left[1][1] > right[0][1] + kOutlineTolerance;
}

bool InheritsParentScale(ProViewType view_type)
{
    return view_type == PRO_VIEW_PROJECTION ||
        view_type == PRO_VIEW_AUXILIARY;
}

bool IsProjectionChild(const DrawingViewLayout& layout)
{
    return layout.view != layout.scale_view &&
        InheritsParentScale(layout.view_type);
}

bool IsGroupedScaleController(
    const std::vector<DrawingViewLayout>& layouts,
    int sheet,
    ProView scale_view)
{
    int count = 0;
    for (const DrawingViewLayout& layout : layouts)
    {
        if (layout.sheet == sheet && layout.scale_view == scale_view)
        {
            ++count;
            if (count > 1)
            {
                return true;
            }
        }
    }
    return false;
}

std::vector<DrawingViewLayout> CaptureDrawingViewLayout(ProDrawing drawing, FILE* log)
{
    std::vector<DrawingViewLayout> layouts;
    ProView* views = nullptr;
    ProError err = ProDrawingViewsCollect(drawing, &views);
    if (err != PRO_TK_NO_ERROR || views == nullptr)
    {
        Log(log, "  WARN collect views before model replacement, status=%d\n", err);
        return layouts;
    }

    int count = 0;
    err = ProArraySizeGet(reinterpret_cast<ProArray>(views), &count);
    if (err == PRO_TK_NO_ERROR)
    {
        layouts.reserve(count);
        for (int i = 0; i < count; ++i)
        {
            DrawingViewLayout layout;
            layout.view = views[i];
            layout.scale_view = layout.view;

            const ProError sheet_err = ProDrawingViewSheetGet(drawing, layout.view, &layout.sheet);
            const ProError outline_err = ProDrawingViewOutlineGet(drawing, layout.view, layout.outline);
            const ProError type_err =
                ProDrawingViewTypeGet(drawing, layout.view, &layout.view_type);
            ProDrawingViewIdGet(drawing, layout.view, &layout.view_id);
            // Projection and auxiliary views inherit their parent's scale.
            // Detail views have their own scale even though Creo reports a
            // parent view for them. Treating a detail's parent as its scale
            // controller can collapse the whole projection group when only
            // the detail outline grows after model replacement.
            if (type_err == PRO_TK_NO_ERROR &&
                InheritsParentScale(layout.view_type))
            {
                for (int depth = 0; depth < 32; ++depth)
                {
                    ProView parent_view = nullptr;
                    const ProError parent_err =
                        ProDrawingViewParentGet(
                            drawing, layout.scale_view, &parent_view);
                    if (parent_err != PRO_TK_NO_ERROR || parent_view == nullptr ||
                        parent_view == layout.scale_view)
                    {
                        break;
                    }
                    layout.scale_view = parent_view;

                    ProViewType parent_type = PRO_VIEW_GENERAL;
                    if (ProDrawingViewTypeGet(
                            drawing, parent_view, &parent_type) !=
                            PRO_TK_NO_ERROR ||
                        !InheritsParentScale(parent_type))
                    {
                        break;
                    }
                }
            }
            ProDrawingViewIdGet(drawing, layout.scale_view, &layout.scale_view_id);
            if (sheet_err != PRO_TK_NO_ERROR || outline_err != PRO_TK_NO_ERROR ||
                OutlineWidth(layout.outline) <= kOutlineTolerance ||
                OutlineHeight(layout.outline) <= kOutlineTolerance)
            {
                Log(log, "  WARN skip view layout[%d], id=%d sheet_status=%d outline_status=%d\n",
                    i, layout.view_id, sheet_err, outline_err);
                continue;
            }

            Log(log,
                "  view layout target id=%d type=%d type_status=%d scale_view=%d sheet=%d outline=(%.3f,%.3f)-(%.3f,%.3f)\n",
                layout.view_id,
                static_cast<int>(layout.view_type),
                type_err,
                layout.scale_view_id,
                layout.sheet,
                layout.outline[0][0],
                layout.outline[0][1],
                layout.outline[1][0],
                layout.outline[1][1]);
            layouts.push_back(layout);
        }
    }
    else
    {
        Log(log, "  WARN get drawing views count, status=%d\n", err);
    }

    ProArray array = reinterpret_cast<ProArray>(views);
    ProArrayFree(&array);
    return layouts;
}

bool RegenerateDrawingSheets(ProDrawing drawing, FILE* log)
{
    int sheet_count = 0;
    const ProError count_err = ProDrawingSheetsCount(drawing, &sheet_count);
    if (count_err != PRO_TK_NO_ERROR)
    {
        Log(log, "  WARN drawing sheets count status=%d\n", count_err);
        return false;
    }

    bool success = true;
    for (int sheet = 1; sheet <= sheet_count; ++sheet)
    {
        const ProError regen_err = ProDwgSheetRegenerate(drawing, sheet);
        Log(log, "  regenerate sheet %d status=%d\n", sheet, regen_err);
        success = success && regen_err == PRO_TK_NO_ERROR;
    }
    return success;
}

int EnlargeDrawingViewsToTargets(
    ProDrawing drawing,
    const std::vector<DrawingViewLayout>& layouts,
    int sheet,
    FILE* log)
{
    std::vector<ViewScaleRequest> controllers;
    for (const DrawingViewLayout& layout : layouts)
    {
        if (layout.sheet != sheet)
        {
            continue;
        }

        const auto existing = std::find_if(
            controllers.begin(),
            controllers.end(),
            [&layout](const ViewScaleRequest& request) {
                return request.view == layout.scale_view;
            });
        if (existing == controllers.end())
        {
            ViewScaleRequest request;
            request.view = layout.scale_view;
            request.view_id = layout.scale_view_id;
            controllers.push_back(request);
        }
    }

    int failures = 0;
    for (const ViewScaleRequest& controller : controllers)
    {
        double current_scale = 0.0;
        const ProError scale_err =
            ProDrawingViewScaleGet(drawing, controller.view, &current_scale);
        if (scale_err != PRO_TK_NO_ERROR || current_scale <= 0.0)
        {
            ++failures;
            Log(log, "  WARN view layout enlarge scale id=%d status=%d\n",
                controller.view_id, scale_err);
            continue;
        }

        std::vector<ViewOutlineMeasurement> measurements;
        for (const DrawingViewLayout& layout : layouts)
        {
            if (layout.sheet != sheet || layout.scale_view != controller.view)
            {
                continue;
            }

            ViewOutlineMeasurement measurement;
            measurement.layout = &layout;
            const ProError outline_err =
                ProDrawingViewOutlineGet(drawing, layout.view, measurement.outline);
            if (outline_err != PRO_TK_NO_ERROR)
            {
                ++failures;
                Log(log, "  WARN view layout enlarge baseline id=%d status=%d\n",
                    layout.view_id, outline_err);
                continue;
            }
            measurements.push_back(measurement);
        }
        if (measurements.empty())
        {
            continue;
        }
        const bool grouped_controller = measurements.size() > 1;

        const double probe_scale = current_scale * kScaleProbeFactor;
        const ProError probe_err =
            ProDrawingViewScaleSet(drawing, controller.view, probe_scale);
        if (probe_err != PRO_TK_NO_ERROR)
        {
            ++failures;
            Log(log, "  WARN view layout enlarge probe id=%d old=%.6f probe=%.6f status=%d\n",
                controller.view_id, current_scale, probe_scale, probe_err);
            continue;
        }
        ProDwgSheetRegenerate(drawing, sheet);

        bool responds_to_scale = false;
        double maximum_scale = current_scale * kMaxViewScaleUp;
        for (const ViewOutlineMeasurement& measurement : measurements)
        {
            ProPoint3d probe_outline[2] = {};
            const ProError outline_err =
                ProDrawingViewOutlineGet(drawing, measurement.layout->view, probe_outline);
            if (outline_err != PRO_TK_NO_ERROR)
            {
                ++failures;
                Log(log, "  WARN view layout enlarge probe measure id=%d status=%d\n",
                    measurement.layout->view_id, outline_err);
                continue;
            }

            const double baseline_extents[2] = {
                OutlineWidth(measurement.outline),
                OutlineHeight(measurement.outline)};
            const double probe_extents[2] = {
                OutlineWidth(probe_outline),
                OutlineHeight(probe_outline)};
            const double target_extents[2] = {
                OutlineWidth(measurement.layout->outline),
                OutlineHeight(measurement.layout->outline)};
            const int dominant_coordinate =
                target_extents[0] >= target_extents[1] ? 0 : 1;

            for (int coordinate = 0; coordinate < 2; ++coordinate)
            {
                if (grouped_controller && coordinate != dominant_coordinate)
                {
                    continue;
                }

                const double extent_change =
                    probe_extents[coordinate] - baseline_extents[coordinate];
                const double sensitivity = std::max(
                    kOutlineTolerance,
                    baseline_extents[coordinate] * kScaleProbeSensitivity);
                if (extent_change <= sensitivity)
                {
                    continue;
                }

                responds_to_scale = true;
                const double target_extent = target_extents[coordinate] *
                    (grouped_controller ? kGroupedViewTargetExpansion : 1.0);
                const double available_growth =
                    target_extent - baseline_extents[coordinate];
                const double scale_limit = current_scale +
                    available_growth * (probe_scale - current_scale) / extent_change;
                maximum_scale = std::min(maximum_scale, scale_limit);
            }
        }

        double new_scale = current_scale;
        if (responds_to_scale &&
            maximum_scale > current_scale * (1.0 + kScaleChangeTolerance))
        {
            const double limited_scale = std::min(
                maximum_scale,
                current_scale * kMaxViewScaleUp);
            new_scale = current_scale +
                (limited_scale - current_scale) * kViewFitInset;
        }

        const ProError set_err =
            ProDrawingViewScaleSet(drawing, controller.view, new_scale);
        Log(log,
            "  view layout enlarge controller=%d grouped=%d old=%.6f probe=%.6f limit=%.6f new=%.6f responsive=%d status=%d\n",
            controller.view_id,
            grouped_controller ? 1 : 0,
            current_scale,
            probe_scale,
            maximum_scale,
            new_scale,
            responds_to_scale ? 1 : 0,
            set_err);
        if (set_err != PRO_TK_NO_ERROR)
        {
            ++failures;
            continue;
        }
        ProDwgSheetRegenerate(drawing, sheet);

        double correction = 1.0;
        for (const ViewOutlineMeasurement& measurement : measurements)
        {
            ProPoint3d enlarged_outline[2] = {};
            const ProError outline_err =
                ProDrawingViewOutlineGet(drawing, measurement.layout->view, enlarged_outline);
            if (outline_err != PRO_TK_NO_ERROR)
            {
                ++failures;
                continue;
            }

            const double target_extents[2] = {
                OutlineWidth(measurement.layout->outline),
                OutlineHeight(measurement.layout->outline)};
            const double enlarged_extents[2] = {
                OutlineWidth(enlarged_outline),
                OutlineHeight(enlarged_outline)};
            const int dominant_coordinate =
                target_extents[0] >= target_extents[1] ? 0 : 1;
            for (int coordinate = 0; coordinate < 2; ++coordinate)
            {
                if (grouped_controller && coordinate != dominant_coordinate)
                {
                    continue;
                }

                const double target_extent = target_extents[coordinate] *
                    (grouped_controller ? kGroupedViewTargetExpansion : 1.0);
                if (enlarged_extents[coordinate] >
                    target_extent + kOutlineTolerance)
                {
                    correction = std::min(
                        correction,
                        target_extent / enlarged_extents[coordinate]);
                }
            }
        }

        if (correction < 1.0)
        {
            const double corrected_scale = new_scale * correction * kViewFitInset;
            const ProError correction_err =
                ProDrawingViewScaleSet(drawing, controller.view, corrected_scale);
            Log(log,
                "  view layout enlarge correction controller=%d old=%.6f new=%.6f factor=%.6f status=%d\n",
                controller.view_id,
                new_scale,
                corrected_scale,
                correction,
                correction_err);
            if (correction_err != PRO_TK_NO_ERROR)
            {
                ++failures;
            }
            else
            {
                ProDwgSheetRegenerate(drawing, sheet);
            }
        }
    }
    return failures;
}

bool RestoreDrawingViewLayout(
    ProDrawing drawing,
    const std::vector<DrawingViewLayout>& layouts,
    FILE* log)
{
    if (layouts.empty())
    {
        Log(log, "  WARN no drawing view layout was captured\n");
        return false;
    }

    int original_sheet = 0;
    ProDrawingCurrentSheetGet(drawing, &original_sheet);
    ProMdlDisplay(reinterpret_cast<ProMdl>(drawing));

    std::vector<int> sheets;
    for (const DrawingViewLayout& layout : layouts)
    {
        if (std::find(sheets.begin(), sheets.end(), layout.sheet) == sheets.end())
        {
            sheets.push_back(layout.sheet);
        }
    }

    int scale_failures = 0;
    int move_failures = 0;
    int verification_failures = 0;

    for (int sheet : sheets)
    {
        const ProError sheet_err = ProDrawingCurrentSheetSet(drawing, sheet);
        Log(log, "  layout select sheet %d status=%d\n", sheet, sheet_err);
        if (sheet_err != PRO_TK_NO_ERROR)
        {
            ++verification_failures;
            continue;
        }

        ProDwgSheetRegenerate(drawing, sheet);

        for (int pass = 0; pass < 3; ++pass)
        {
            std::vector<ViewScaleRequest> scale_requests;
            for (const DrawingViewLayout& layout : layouts)
            {
                if (layout.sheet != sheet)
                {
                    continue;
                }

                ProPoint3d current_outline[2] = {};
                const ProError outline_err =
                    ProDrawingViewOutlineGet(drawing, layout.view, current_outline);
                if (outline_err != PRO_TK_NO_ERROR)
                {
                    ++scale_failures;
                    Log(log, "  WARN view layout measure id=%d outline_status=%d\n",
                        layout.view_id, outline_err);
                    continue;
                }

                const double target_width = OutlineWidth(layout.outline);
                const double target_height = OutlineHeight(layout.outline);
                const double current_width = OutlineWidth(current_outline);
                const double current_height = OutlineHeight(current_outline);
                double factor = 1.0;
                if (current_width > target_width + kOutlineTolerance)
                {
                    factor = std::min(factor, target_width / current_width);
                }
                if (current_height > target_height + kOutlineTolerance)
                {
                    factor = std::min(factor, target_height / current_height);
                }

                if (factor >= 1.0)
                {
                    continue;
                }

                const auto existing = std::find_if(
                    scale_requests.begin(),
                    scale_requests.end(),
                    [&layout](const ViewScaleRequest& request) {
                        return request.view == layout.scale_view;
                    });
                if (existing == scale_requests.end())
                {
                    ViewScaleRequest request;
                    request.view = layout.scale_view;
                    request.view_id = layout.scale_view_id;
                    request.factor = factor;
                    scale_requests.push_back(request);
                }
                else
                {
                    existing->factor = std::min(existing->factor, factor);
                }
            }

            bool scale_changed = false;
            for (const ViewScaleRequest& request : scale_requests)
            {
                double current_scale = 0.0;
                const ProError scale_err =
                    ProDrawingViewScaleGet(drawing, request.view, &current_scale);
                if (scale_err != PRO_TK_NO_ERROR || current_scale <= 0.0)
                {
                    ++scale_failures;
                    Log(log, "  WARN view layout controller scale id=%d status=%d\n",
                        request.view_id, scale_err);
                    continue;
                }

                const double new_scale = current_scale * request.factor * kViewFitInset;
                const ProError set_err =
                    ProDrawingViewScaleSet(drawing, request.view, new_scale);
                Log(log,
                    "  view layout scale controller=%d pass=%d old=%.6f new=%.6f factor=%.6f status=%d\n",
                    request.view_id,
                    pass + 1,
                    current_scale,
                    new_scale,
                    request.factor,
                    set_err);
                if (set_err == PRO_TK_NO_ERROR)
                {
                    scale_changed = true;
                }
                else
                {
                    ++scale_failures;
                }
            }

            if (!scale_changed)
            {
                break;
            }
            ProDwgSheetRegenerate(drawing, sheet);
        }

        scale_failures +=
            EnlargeDrawingViewsToTargets(drawing, layouts, sheet, log);

        for (int pass = 0; pass < 2; ++pass)
        {
            bool view_moved = false;
            for (const DrawingViewLayout& layout : layouts)
            {
                if (layout.sheet != sheet)
                {
                    continue;
                }

                const bool grouped_controller = IsGroupedScaleController(
                    layouts, sheet, layout.scale_view);

                ProPoint3d current_outline[2] = {};
                const ProError outline_err =
                    ProDrawingViewOutlineGet(drawing, layout.view, current_outline);
                if (outline_err != PRO_TK_NO_ERROR)
                {
                    ++move_failures;
                    continue;
                }

                ProVector move = {};
                if (grouped_controller && layout.view == layout.scale_view)
                {
                    move[0] = layout.outline[0][0] - current_outline[0][0];
                    move[1] = OutlineCenter(layout.outline, 1) -
                        OutlineCenter(current_outline, 1);
                }
                else if (grouped_controller && IsProjectionChild(layout))
                {
                    const DrawingViewLayout* root_layout = nullptr;
                    for (const DrawingViewLayout& candidate : layouts)
                    {
                        if (candidate.sheet == sheet &&
                            candidate.view == layout.scale_view)
                        {
                            root_layout = &candidate;
                            break;
                        }
                    }

                    const bool vertically_aligned = root_layout != nullptr &&
                        std::abs(OutlineCenter(layout.outline, 0) -
                            OutlineCenter(root_layout->outline, 0)) <=
                            kOutlineTolerance;
                    if (vertically_aligned)
                    {
                        ProPoint3d root_outline[2] = {};
                        const ProError root_outline_err =
                            ProDrawingViewOutlineGet(
                                drawing, root_layout->view, root_outline);
                        if (root_outline_err == PRO_TK_NO_ERROR)
                        {
                            move[0] = OutlineCenter(root_outline, 0) -
                                OutlineCenter(current_outline, 0);
                        }
                    }
                    else
                    {
                        const DrawingViewLayout* reference_layout = nullptr;
                        double reference_right = -1.0e30;
                        for (const DrawingViewLayout& candidate : layouts)
                        {
                            if (candidate.sheet != sheet ||
                                candidate.scale_view != layout.scale_view ||
                                candidate.view == layout.view ||
                                std::abs(OutlineCenter(candidate.outline, 1) -
                                    OutlineCenter(layout.outline, 1)) >
                                    kOutlineTolerance ||
                                candidate.outline[1][0] >
                                    layout.outline[0][0] + kOutlineTolerance)
                            {
                                continue;
                            }
                            if (candidate.outline[1][0] > reference_right)
                            {
                                reference_layout = &candidate;
                                reference_right = candidate.outline[1][0];
                            }
                        }

                        if (reference_layout != nullptr)
                        {
                            ProPoint3d reference_outline[2] = {};
                            const ProError reference_err =
                                ProDrawingViewOutlineGet(
                                    drawing,
                                    reference_layout->view,
                                    reference_outline);
                            if (reference_err == PRO_TK_NO_ERROR)
                            {
                                const double original_gap =
                                    layout.outline[0][0] -
                                    reference_layout->outline[1][0];
                                move[0] = reference_outline[1][0] +
                                    original_gap - current_outline[0][0];
                            }
                        }
                    }
                    move[1] = OutlineCenter(layout.outline, 1) -
                        OutlineCenter(current_outline, 1);
                }
                else
                {
                    move[0] = OutlineCenter(layout.outline, 0) -
                        OutlineCenter(current_outline, 0);
                    move[1] = OutlineCenter(layout.outline, 1) -
                        OutlineCenter(current_outline, 1);
                }
                if (std::abs(move[0]) <= kOutlineTolerance &&
                    std::abs(move[1]) <= kOutlineTolerance)
                {
                    continue;
                }

                const ProError move_err = ProDrawingViewMove(drawing, layout.view, move);
                Log(log,
                    "  view layout move id=%d pass=%d vector=(%.3f,%.3f) status=%d\n",
                    layout.view_id, pass + 1, move[0], move[1], move_err);
                if (move_err == PRO_TK_NO_ERROR)
                {
                    view_moved = true;
                }
                else
                {
                    ++move_failures;
                }
            }

            if (!view_moved)
            {
                break;
            }
            ProDwgSheetRegenerate(drawing, sheet);
        }

        ProDwgSheetRegenerate(drawing, sheet);
        std::vector<DrawingViewLayout> final_layouts;
        for (const DrawingViewLayout& layout : layouts)
        {
            if (layout.sheet != sheet)
            {
                continue;
            }

            DrawingViewLayout final_layout = layout;
            const ProError outline_err =
                ProDrawingViewOutlineGet(drawing, layout.view, final_layout.outline);
            const bool grouped_controller = IsGroupedScaleController(
                layouts, sheet, layout.scale_view);
            const bool keep_group_position = grouped_controller &&
                (layout.view == layout.scale_view || IsProjectionChild(layout));
            bool fits = false;
            if (outline_err == PRO_TK_NO_ERROR && keep_group_position)
            {
                const double target_extents[2] = {
                    OutlineWidth(layout.outline),
                    OutlineHeight(layout.outline)};
                const double final_extents[2] = {
                    OutlineWidth(final_layout.outline),
                    OutlineHeight(final_layout.outline)};
                const int dominant_coordinate =
                    target_extents[0] >= target_extents[1] ? 0 : 1;
                fits = final_extents[dominant_coordinate] <=
                    target_extents[dominant_coordinate] *
                        kGroupedViewTargetExpansion + kOutlineTolerance;
            }
            else if (outline_err == PRO_TK_NO_ERROR)
            {
                fits =
                    final_layout.outline[0][0] >=
                        layout.outline[0][0] - kOutlineTolerance &&
                    final_layout.outline[0][1] >=
                        layout.outline[0][1] - kOutlineTolerance &&
                    final_layout.outline[1][0] <=
                        layout.outline[1][0] + kOutlineTolerance &&
                    final_layout.outline[1][1] <=
                        layout.outline[1][1] + kOutlineTolerance;
            }
            Log(log,
                "  view layout result id=%d fits=%d outline=(%.3f,%.3f)-(%.3f,%.3f)\n",
                layout.view_id,
                fits ? 1 : 0,
                final_layout.outline[0][0],
                final_layout.outline[0][1],
                final_layout.outline[1][0],
                final_layout.outline[1][1]);
            if (!fits)
            {
                ++verification_failures;
            }
            if (outline_err == PRO_TK_NO_ERROR)
            {
                final_layouts.push_back(final_layout);
            }
        }

        for (size_t i = 0; i < final_layouts.size(); ++i)
        {
            for (size_t j = i + 1; j < final_layouts.size(); ++j)
            {
                if (OutlinesOverlap(final_layouts[i].outline, final_layouts[j].outline))
                {
                    ++verification_failures;
                    Log(log, "  WARN view layout overlap sheet=%d ids=%d,%d\n",
                        sheet, final_layouts[i].view_id, final_layouts[j].view_id);
                }
            }
        }
    }

    if (original_sheet > 0)
    {
        ProDrawingCurrentSheetSet(drawing, original_sheet);
    }

    Log(log, "  view layout summary: views=%zu scale_failures=%d move_failures=%d verify_failures=%d\n",
        layouts.size(), scale_failures, move_failures, verification_failures);
    return scale_failures == 0 && move_failures == 0 && verification_failures == 0;
}

void DeferredDrawingLayoutAction(char*, char*, ProAppData);

bool ScheduleNextDrawingLayout(FILE* log)
{
    while (g_pending_layout_index < g_pending_layouts.size())
    {
        PendingDrawingLayout& pending = g_pending_layouts[g_pending_layout_index];
        const ProError display_err =
            ProMdlDisplay(reinterpret_cast<ProMdl>(pending.drawing));
        const ProError window_err =
            ProMdlWindowGet(reinterpret_cast<ProMdl>(pending.drawing), &pending.window_id);
        ProError activate_err = PRO_TK_E_NOT_FOUND;
        ProError schedule_err = PRO_TK_E_NOT_FOUND;
        if (window_err == PRO_TK_NO_ERROR)
        {
            activate_err = ProWindowActivate(pending.window_id);
            schedule_err = activate_err;
            ++pending.activation_attempts;
        }

        Log(log,
            "  deferred layout activate %S display_status=%d window_status=%d window=%d activate_status=%d attempt=%d\n",
            pending.drawing_name.c_str(),
            display_err,
            window_err,
            pending.window_id,
            activate_err,
            pending.activation_attempts);

        if (window_err == PRO_TK_NO_ERROR && activate_err == PRO_TK_NO_ERROR)
        {
            const ProError action_err = ProUIDialogAppActionSet(
                nullptr,
                DeferredDrawingLayoutAction,
                nullptr);
            Log(log, "  deferred layout callback register %S status=%d\n",
                pending.drawing_name.c_str(), action_err);
            if (action_err == PRO_TK_NO_ERROR)
            {
                g_layout_action_pending = true;
                return true;
            }
            schedule_err = action_err;
        }

        Log(log, "  FAIL schedule deferred drawing layout for %S\n",
            pending.drawing_name.c_str());
        if (schedule_err == PRO_TK_NO_ERROR)
        {
            schedule_err = PRO_TK_GENERAL_ERROR;
        }
        LogResult(log, pending.drawing_name, "REGEN_OR_SAVE_ERROR", schedule_err);
        ++g_pending_layout_index;
    }

    const size_t completed_count = g_pending_layouts.size();
    g_pending_layouts.clear();
    g_pending_layout_index = 0;
    g_layout_action_pending = false;
    if (completed_count > 0)
    {
        ProTKPrintf("Panel drawings: layout processing finished for %d drawing(s)\n",
                    static_cast<int>(completed_count));
    }
    return false;
}

void DeferredDrawingLayoutAction(char*, char*, ProAppData)
{
    g_layout_action_pending = false;
    FILE* log = OpenLog();

    if (g_pending_layout_index >= g_pending_layouts.size())
    {
        ScheduleNextDrawingLayout(log);
        if (log != nullptr)
        {
            fclose(log);
        }
        return;
    }

    PendingDrawingLayout& pending = g_pending_layouts[g_pending_layout_index];
    int current_window = -1;
    const ProError current_err = ProWindowCurrentGet(&current_window);
    Log(log, "\n--- deferred drawing layout %S ---\n", pending.drawing_name.c_str());
    Log(log, "  current window status=%d current=%d expected=%d\n",
        current_err, current_window, pending.window_id);

    if (current_err != PRO_TK_NO_ERROR || current_window != pending.window_id)
    {
        if (pending.activation_attempts < 3)
        {
            Log(log, "  WARN drawing window is not active; scheduling another activation\n");
            ScheduleNextDrawingLayout(log);
            if (log != nullptr)
            {
                fclose(log);
            }
            return;
        }

        Log(log, "  FAIL drawing window did not become active for %S\n",
            pending.drawing_name.c_str());
        LogResult(
            log,
            pending.drawing_name,
            "REGEN_OR_SAVE_ERROR",
            current_err == PRO_TK_NO_ERROR ? PRO_TK_GENERAL_ERROR : current_err);
    }
    else
    {
        const bool regen_ok = RegenerateDrawingSheets(pending.drawing, log);
        const bool layout_ok =
            RestoreDrawingViewLayout(pending.drawing, pending.layouts, log);
        const ProError save_err =
            ProMdlSave(reinterpret_cast<ProMdl>(pending.drawing));
        Log(log, "  deferred layout save %S regen_ok=%d layout_ok=%d status=%d\n",
            pending.drawing_name.c_str(), regen_ok ? 1 : 0, layout_ok ? 1 : 0, save_err);
        if (regen_ok && layout_ok && save_err == PRO_TK_NO_ERROR)
        {
            LogResult(log, pending.drawing_name, "DRAWING_CREATED");
        }
        else
        {
            LogResult(
                log,
                pending.drawing_name,
                "REGEN_OR_SAVE_ERROR",
                save_err == PRO_TK_NO_ERROR ? PRO_TK_GENERAL_ERROR : save_err);
        }
    }

    ++g_pending_layout_index;
    ScheduleNextDrawingLayout(log);
    if (log != nullptr)
    {
        fclose(log);
    }
}

std::wstring ModelName(ProMdl model)
{
    ProName name = {};
    if (model != nullptr && ProMdlNameGet(model, name) == PRO_TK_NO_ERROR)
    {
        return name;
    }

    return std::wstring();
}

bool IsFlatStateInstance(ProFaminstance* instance)
{
    if (instance == nullptr)
    {
        return false;
    }

    ProBoolean is_flat = PRO_B_FALSE;
    const ProError err = ProFaminstanceIsFlatState(instance, &is_flat);
    return err == PRO_TK_NO_ERROR && is_flat == PRO_B_TRUE;
}

ProError CollectSelectableInstance(
    ProFaminstance* instance,
    ProError status,
    ProAppData data)
{
    if (status != PRO_TK_NO_ERROR || instance == nullptr || data == nullptr)
    {
        return PRO_TK_NO_ERROR;
    }

    InstanceNameCollection* collection =
        reinterpret_cast<InstanceNameCollection*>(data);
    if (collection->config == nullptr || collection->names == nullptr)
    {
        return PRO_TK_BAD_INPUTS;
    }

    const std::wstring instance_name = instance->name;
    if (IsFlatStateInstance(instance) ||
        EndsWithName(instance_name, collection->config->flat_suffix))
    {
        ++collection->auxiliary_skipped;
        Log(collection->log, "SKIP auxiliary flat instance: %S\n",
            instance_name.c_str());
        return PRO_TK_NO_ERROR;
    }

    collection->names->push_back(instance_name);
    return PRO_TK_NO_ERROR;
}

void InstanceDialogConfirmAction(char* dialog, char*, ProAppData)
{
    int selection_count = 0;
    char** selections = nullptr;
    const ProError err = ProUIListSelectednamesGet(
        dialog,
        const_cast<char*>(kInstanceList),
        &selection_count,
        &selections);

    if (selections != nullptr)
    {
        ProStringarrayFree(selections, selection_count);
    }

    if (err == PRO_TK_NO_ERROR && selection_count > 0)
    {
        ProUIDialogExit(dialog, kInstanceDialogConfirmed);
        return;
    }

    wchar_t instruction[] =
        L"\u0412\u044b\u0431\u0435\u0440\u0438\u0442\u0435 \u0445\u043e\u0442\u044f \u0431\u044b \u043e\u0434\u0438\u043d \u044d\u043a\u0437\u0435\u043c\u043f\u043b\u044f\u0440.";
    ProUILabelTextSet(
        dialog,
        const_cast<char*>(kInstanceInstruction),
        instruction);
}

void InstanceDialogCancelAction(char* dialog, char*, ProAppData)
{
    ProUIDialogExit(dialog, kInstanceDialogCancelled);
}

void InstanceDialogSelectAllAction(char* dialog, char*, ProAppData data)
{
    InstanceSelectionDialogData* dialog_data =
        reinterpret_cast<InstanceSelectionDialogData*>(data);
    if (dialog_data == nullptr || dialog_data->internal_name_ptrs.empty())
    {
        return;
    }

    const ProError err = ProUIListSelectednamesSet(
        dialog,
        const_cast<char*>(kInstanceList),
        static_cast<int>(dialog_data->internal_name_ptrs.size()),
        dialog_data->internal_name_ptrs.data());
    Log(dialog_data->log, "Instance dialog select all status=%d\n", err);
}

void InstanceDialogClearAction(char* dialog, char*, ProAppData data)
{
    InstanceSelectionDialogData* dialog_data =
        reinterpret_cast<InstanceSelectionDialogData*>(data);
    char* empty_selection = nullptr;
    const ProError err = ProUIListSelectednamesSet(
        dialog,
        const_cast<char*>(kInstanceList),
        0,
        &empty_selection);
    Log(dialog_data != nullptr ? dialog_data->log : nullptr,
        "Instance dialog clear selection status=%d\n", err);
}

InstanceSelectionResult SelectInstancesForDrawing(
    const std::vector<std::wstring>& available_instances,
    std::vector<std::wstring>* selected_instances,
    FILE* log)
{
    if (available_instances.empty() || selected_instances == nullptr)
    {
        return InstanceSelectionResult::Failed;
    }

    selected_instances->clear();

    InstanceSelectionDialogData dialog_data;
    dialog_data.log = log;
    dialog_data.internal_names.reserve(available_instances.size());
    for (size_t i = 0; i < available_instances.size(); ++i)
    {
        dialog_data.internal_names.push_back("instance_" + std::to_string(i));
    }

    dialog_data.internal_name_ptrs.reserve(dialog_data.internal_names.size());
    for (std::string& name : dialog_data.internal_names)
    {
        dialog_data.internal_name_ptrs.push_back(name.data());
    }

    std::vector<wchar_t*> labels;
    labels.reserve(available_instances.size());
    for (const std::wstring& instance_name : available_instances)
    {
        labels.push_back(const_cast<wchar_t*>(instance_name.c_str()));
    }

    ProError err = ProUIDialogCreate(
        const_cast<char*>(kInstanceDialog),
        const_cast<char*>(kInstanceDialog));
    if (err != PRO_TK_NO_ERROR)
    {
        Log(log, "FAIL create instance selection dialog, status=%d\n", err);
        return InstanceSelectionResult::Failed;
    }

    auto Configure = [log](ProError status, const char* operation) {
        if (status != PRO_TK_NO_ERROR)
        {
            Log(log, "FAIL configure instance dialog: %s status=%d\n",
                operation, status);
            return false;
        }
        return true;
    };

    wchar_t title[] =
        L"\u0412\u044b\u0431\u043e\u0440 \u044d\u043a\u0437\u0435\u043c\u043f\u043b\u044f\u0440\u043e\u0432 \u0434\u043b\u044f \u0447\u0435\u0440\u0442\u0435\u0436\u0435\u0439";
    wchar_t instruction[] =
        L"\u0412\u044b\u0431\u0435\u0440\u0438\u0442\u0435 \u044d\u043a\u0437\u0435\u043c\u043f\u043b\u044f\u0440\u044b \u0441\u0435\u043c\u0435\u0439\u0441\u0442\u0432\u0430, \u0434\u043b\u044f \u043a\u043e\u0442\u043e\u0440\u044b\u0445 \u043d\u0443\u0436\u043d\u043e \u0441\u043e\u0437\u0434\u0430\u0442\u044c \u0447\u0435\u0440\u0442\u0435\u0436\u0438.";
    wchar_t select_all_text[] =
        L"\u0412\u044b\u0431\u0440\u0430\u0442\u044c \u0432\u0441\u0435";
    wchar_t clear_text[] =
        L"\u0421\u043d\u044f\u0442\u044c \u0432\u044b\u0431\u043e\u0440";
    wchar_t create_text[] =
        L"\u0421\u043e\u0437\u0434\u0430\u0442\u044c";
    wchar_t cancel_text[] =
        L"\u041e\u0442\u043c\u0435\u043d\u0430";

    const int instance_count = static_cast<int>(available_instances.size());
    const int visible_rows = std::min(18, std::max(6, instance_count));

    const bool configured =
        Configure(ProUIDialogTitleSet(
            const_cast<char*>(kInstanceDialog), title), "dialog title") &&
        Configure(ProUIDialogAboveactivewindowSet(
            const_cast<char*>(kInstanceDialog), PRO_B_TRUE), "dialog foreground") &&
        Configure(ProUILabelTextSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceInstruction),
            instruction), "instruction label") &&
        Configure(ProUIPushbuttonTextSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceSelectAll),
            select_all_text), "select all label") &&
        Configure(ProUIPushbuttonTextSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceClear),
            clear_text), "clear label") &&
        Configure(ProUIPushbuttonTextSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceCreate),
            create_text), "create label") &&
        Configure(ProUIPushbuttonTextSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceCancel),
            cancel_text), "cancel label") &&
        Configure(ProUIListSelectionpolicySet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceList),
            PROUISELPOLICY_MULTIPLE), "list selection policy") &&
        Configure(ProUIListNamesSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceList),
            instance_count,
            dialog_data.internal_name_ptrs.data()), "list names") &&
        Configure(ProUIListLabelsSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceList),
            instance_count,
            labels.data()), "list labels") &&
        Configure(ProUIListVisiblerowsSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceList),
            visible_rows), "visible list rows") &&
        Configure(ProUIListMinrowsSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceList),
            6), "minimum list rows") &&
        Configure(ProUIListMincolumnsSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceList),
            36), "minimum list columns") &&
        Configure(ProUIPushbuttonActivateActionSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceSelectAll),
            InstanceDialogSelectAllAction,
            reinterpret_cast<ProAppData>(&dialog_data)), "select all action") &&
        Configure(ProUIPushbuttonActivateActionSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceClear),
            InstanceDialogClearAction,
            reinterpret_cast<ProAppData>(&dialog_data)), "clear action") &&
        Configure(ProUIPushbuttonActivateActionSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceCreate),
            InstanceDialogConfirmAction,
            nullptr), "create action") &&
        Configure(ProUIPushbuttonActivateActionSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceCancel),
            InstanceDialogCancelAction,
            nullptr), "cancel action") &&
        Configure(ProUIDialogCloseActionSet(
            const_cast<char*>(kInstanceDialog),
            InstanceDialogCancelAction,
            nullptr), "dialog close action") &&
        Configure(ProUIDialogDefaultbuttonSet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceCreate)), "default button");

    if (!configured)
    {
        ProUIDialogDestroy(const_cast<char*>(kInstanceDialog));
        return InstanceSelectionResult::Failed;
    }

    int exit_status = kInstanceDialogCancelled;
    err = ProUIDialogActivate(
        const_cast<char*>(kInstanceDialog),
        &exit_status);
    if (err != PRO_TK_NO_ERROR)
    {
        Log(log, "FAIL activate instance selection dialog, status=%d\n", err);
        ProUIDialogDestroy(const_cast<char*>(kInstanceDialog));
        return InstanceSelectionResult::Failed;
    }

    if (exit_status == kInstanceDialogConfirmed)
    {
        int selection_count = 0;
        char** selections = nullptr;
        err = ProUIListSelectednamesGet(
            const_cast<char*>(kInstanceDialog),
            const_cast<char*>(kInstanceList),
            &selection_count,
            &selections);
        if (err == PRO_TK_NO_ERROR && selections != nullptr && selection_count > 0)
        {
            for (size_t i = 0; i < dialog_data.internal_names.size(); ++i)
            {
                const auto selected = std::find_if(
                    selections,
                    selections + selection_count,
                    [&dialog_data, i](const char* selection) {
                        return selection != nullptr &&
                            strcmp(selection, dialog_data.internal_names[i].c_str()) == 0;
                    });
                if (selected != selections + selection_count)
                {
                    selected_instances->push_back(available_instances[i]);
                }
            }
        }

        if (selections != nullptr)
        {
            ProStringarrayFree(selections, selection_count);
        }

        if (err != PRO_TK_NO_ERROR || selected_instances->empty())
        {
            Log(log, "FAIL read selected instances, status=%d count=%d\n",
                err, selection_count);
            ProUIDialogDestroy(const_cast<char*>(kInstanceDialog));
            return InstanceSelectionResult::Failed;
        }
    }

    const ProError destroy_err =
        ProUIDialogDestroy(const_cast<char*>(kInstanceDialog));
    Log(log, "Instance selection dialog exit=%d destroy_status=%d selected=%zu\n",
        exit_status, destroy_err, selected_instances->size());

    return exit_status == kInstanceDialogConfirmed
        ? InstanceSelectionResult::Confirmed
        : InstanceSelectionResult::Cancelled;
}

bool RetrieveFlatInstanceModel(
    ProFamtable* family_table,
    const std::wstring& flat_instance_name,
    ProMdl* flat_model,
    FILE* log)
{
    if (family_table == nullptr || flat_model == nullptr || flat_instance_name.empty())
    {
        return false;
    }

    ProName name = {};
    ProFaminstance flat_instance = {};
    CopyWide(name, flat_instance_name);
    *flat_model = nullptr;

    ProError err = ProFaminstanceInit(name, family_table, &flat_instance);
    if (err != PRO_TK_NO_ERROR)
    {
        Log(log, "  flat instance %S is absent, init_status=%d\n",
            flat_instance_name.c_str(), err);
        return false;
    }

    ProBoolean is_flat = PRO_B_FALSE;
    const ProError flat_err = ProFaminstanceIsFlatState(&flat_instance, &is_flat);
    if (flat_err != PRO_TK_NO_ERROR || is_flat != PRO_B_TRUE)
    {
        Log(log, "  instance %S is not a sheetmetal flat state, status=%d is_flat=%d\n",
            flat_instance_name.c_str(), flat_err, static_cast<int>(is_flat));
        return false;
    }

    err = ProFaminstanceMdlGet(&flat_instance, flat_model);
    if (err != PRO_TK_NO_ERROR)
    {
        err = ProFaminstanceRetrieve(&flat_instance, flat_model);
    }

    if (err != PRO_TK_NO_ERROR || *flat_model == nullptr)
    {
        Log(log, "  FAIL retrieve flat instance %S, status=%d\n",
            flat_instance_name.c_str(), err);
        return false;
    }

    return true;
}

ProMdl TargetModelForTemplateSolid(
    ProMdl template_solid,
    const std::wstring& generic_name,
    const std::wstring& flat_template_name,
    const std::wstring& flat_instance_name,
    ProMdl instance_model,
    ProMdl flat_model,
    FILE* log)
{
    const std::wstring template_name = ModelName(template_solid);
    if (template_name.empty())
    {
        Log(log, "  FAIL template solid name is empty\n");
        return nullptr;
    }

    if (SameName(template_name, generic_name))
    {
        Log(log, "  map drawing solid %S -> %S\n",
            template_name.c_str(), ModelName(instance_model).c_str());
        return instance_model;
    }

    if (SameName(template_name, flat_template_name))
    {
        Log(log, "  map drawing solid %S -> %S\n",
            template_name.c_str(), flat_instance_name.c_str());
        return flat_model;
    }

    Log(log, "  WARN no target mapping for drawing solid %S\n", template_name.c_str());
    return nullptr;
}

bool ReplaceDrawingSolidsWithInstances(
    ProDrawing drawing,
    const std::wstring& generic_name,
    const std::wstring& flat_template_name,
    const std::wstring& flat_instance_name,
    ProMdl instance_model,
    ProMdl flat_model,
    std::vector<DrawingViewLayout>* view_layouts,
    FILE* log)
{
    if (drawing == nullptr || instance_model == nullptr || flat_model == nullptr ||
        view_layouts == nullptr)
    {
        return false;
    }

    *view_layouts = CaptureDrawingViewLayout(drawing, log);

    ProSolid* solids = nullptr;
    ProError err = ProDrawingSolidsCollect(drawing, &solids);
    if (err != PRO_TK_NO_ERROR || solids == nullptr)
    {
        Log(log, "  FAIL collect drawing solids, status=%d\n", err);
        return false;
    }

    int count = 0;
    err = ProArraySizeGet(reinterpret_cast<ProArray>(solids), &count);
    if (err != PRO_TK_NO_ERROR)
    {
        ProArray array = reinterpret_cast<ProArray>(solids);
        ProArrayFree(&array);
        Log(log, "  FAIL get drawing solids count, status=%d\n", err);
        return false;
    }

    int replaced = 0;
    int already_present = 0;
    int failed = 0;
    bool normal_model_mapped = false;
    bool flat_model_mapped = false;

    for (int i = 0; i < count; ++i)
    {
        ProMdl target_model = TargetModelForTemplateSolid(
            reinterpret_cast<ProMdl>(solids[i]),
            generic_name,
            flat_template_name,
            flat_instance_name,
            instance_model,
            flat_model,
            log);
        if (target_model == nullptr)
        {
            ++failed;
            continue;
        }

        normal_model_mapped = normal_model_mapped || target_model == instance_model;
        flat_model_mapped = flat_model_mapped || target_model == flat_model;

        ProSolid target_solid = reinterpret_cast<ProSolid>(target_model);
        if (solids[i] == target_solid)
        {
            ++already_present;
            continue;
        }

        err = ProDrawingSolidReplace(drawing, solids[i], target_solid, PRO_B_TRUE);
        Log(log, "  replace drawing solid[%d] status=%d\n", i, err);
        if (err == PRO_TK_NO_ERROR)
        {
            ++replaced;
        }
        else if (err == PRO_TK_E_FOUND)
        {
            ++already_present;
        }
        else
        {
            ++failed;
        }
    }

    ProArray array = reinterpret_cast<ProArray>(solids);
    ProArrayFree(&array);

    const ProError current_err = ProDrawingCurrentsolidSet(drawing, reinterpret_cast<ProSolid>(instance_model));
    Log(log, "  set current drawing solid status=%d\n", current_err);

    Log(log,
        "  solids replace summary: count=%d replaced=%d already=%d failed=%d normal=%d flat=%d views=%zu\n",
        count,
        replaced,
        already_present,
        failed,
        normal_model_mapped ? 1 : 0,
        flat_model_mapped ? 1 : 0,
        view_layouts->size());
    return failed == 0 && current_err == PRO_TK_NO_ERROR &&
        normal_model_mapped && flat_model_mapped && !view_layouts->empty();
}

ProError ProcessInstance(ProFaminstance* instance, ProError status, ProAppData data)
{
    if (status != PRO_TK_NO_ERROR || instance == nullptr || data == nullptr)
    {
        return PRO_TK_NO_ERROR;
    }

    VisitContext* context = reinterpret_cast<VisitContext*>(data);
    const std::wstring instance_name = instance->name;

    if (IsFlatStateInstance(instance) ||
        EndsWithName(instance_name, context->config.flat_suffix))
    {
        ++context->skipped;
        Log(context->log, "SKIP auxiliary flat instance: %S\n", instance_name.c_str());
        return PRO_TK_NO_ERROR;
    }

    ProMdl instance_model = nullptr;
    ProError err = ProFaminstanceMdlGet(instance, &instance_model);
    if (err != PRO_TK_NO_ERROR)
    {
        err = ProFaminstanceRetrieve(instance, &instance_model);
    }

    if (err != PRO_TK_NO_ERROR || instance_model == nullptr)
    {
        ++context->failed;
        Log(context->log, "FAIL retrieve instance %S, status=%d\n", instance_name.c_str(), err);
        LogResult(context->log, instance_name, "CREATE_ERROR", err);
        return PRO_TK_NO_ERROR;
    }

    const std::wstring flat_instance_name = instance_name + context->config.flat_suffix;
    ProMdl flat_model = nullptr;
    if (!RetrieveFlatInstanceModel(
            &instance->famtab, flat_instance_name, &flat_model, context->log))
    {
        ++context->failed;
        LogResult(context->log, instance_name, "FLAT_NOT_FOUND", PRO_TK_E_NOT_FOUND);
        return PRO_TK_NO_ERROR;
    }

    double length = 0.0;
    if (context->config.default_template.empty() &&
        !GetLength(instance_model, context->config, instance_name, &length))
    {
        ++context->failed;
        Log(context->log, "FAIL length not found for %S\n", instance_name.c_str());
        LogResult(context->log, instance_name, "CREATE_ERROR", PRO_TK_E_NOT_FOUND);
        return PRO_TK_NO_ERROR;
    }

    std::wstring drawing_template;
    if (!SelectTemplate(context->config, length, &drawing_template))
    {
        ++context->failed;
        Log(context->log, "FAIL no template for %S, length=%.3f\n", instance_name.c_str(), length);
        LogResult(context->log, instance_name, "CREATE_ERROR", PRO_TK_E_NOT_FOUND);
        return PRO_TK_NO_ERROR;
    }

    ProMdlName drawing_name = {};
    ProMdlName template_name = {};
    ProName generic_name = {};
    ProMdlnameShortdata model_data = {};
    ProDrawing drawing = nullptr;
    ProDwgcreateErrs errors = nullptr;

    CopyWide(drawing_name, instance_name);
    CopyWide(template_name, drawing_template);
    if (ProMdlNameGet(context->generic_model, generic_name) != PRO_TK_NO_ERROR)
    {
        ++context->failed;
        Log(context->log, "FAIL generic model name not found for %S\n", instance_name.c_str());
        LogResult(context->log, instance_name, "CREATE_ERROR", PRO_TK_E_NOT_FOUND);
        return PRO_TK_NO_ERROR;
    }
    const std::wstring flat_template_name =
        std::wstring(generic_name) + context->config.flat_suffix;
    FillModelShortData(context->generic_model, generic_name, &model_data);

    err = ProDrawingFromTemplateCreate(
        drawing_name,
        template_name,
        &model_data,
        PRODWGCREATE_DISPLAY_DRAWING | PRODWGCREATE_WRITE_ERRORS_TO_FILE,
        &drawing,
        &errors);

    if (err == PRO_TK_E_FOUND)
    {
        ++context->skipped;
        Log(context->log, "SKIP drawing exists: %S\n", instance_name.c_str());
        LogResult(context->log, instance_name, "DRAWING_EXISTS", err);
    }
    else if (err == PRO_TK_NO_ERROR || err == PRO_TK_DWGCREATE_ERRORS)
    {
        Log(context->log, "CREATE %S from %S, status=%d\n",
            instance_name.c_str(), drawing_template.c_str(), err);
        LogDrawingCreateErrors(context->log, drawing, errors);

        if (drawing != nullptr)
        {
            std::vector<DrawingViewLayout> view_layouts;
            const bool replacement_ok = ReplaceDrawingSolidsWithInstances(
                    drawing,
                    generic_name,
                    flat_template_name,
                    flat_instance_name,
                    instance_model,
                    flat_model,
                    &view_layouts,
                    context->log);
            if (!replacement_ok)
            {
                ++context->failed;
                Log(context->log, "FAIL drawing models were not replaced for instance %S\n",
                    instance_name.c_str());
                LogResult(context->log, instance_name, "CREATE_ERROR", PRO_TK_GENERAL_ERROR);
            }
            else
            {
                ++context->queued;
                PendingDrawingLayout pending;
                pending.drawing = drawing;
                pending.drawing_name = instance_name;
                pending.layouts = std::move(view_layouts);
                g_pending_layouts.push_back(std::move(pending));
                Log(context->log, "  queued deferred drawing layout for %S\n",
                    instance_name.c_str());
            }
        }
        else
        {
            ++context->failed;
            Log(context->log, "FAIL drawing handle is null for %S\n", instance_name.c_str());
            LogResult(context->log, instance_name, "CREATE_ERROR", err);
        }
    }
    else
    {
        ++context->failed;
        Log(context->log, "FAIL create drawing %S from %S, status=%d\n",
            instance_name.c_str(), drawing_template.c_str(), err);
        LogResult(context->log, instance_name, "CREATE_ERROR", err);
    }

    if (errors != nullptr)
    {
        ProDwgcreateErrsFree(&errors);
    }

    return PRO_TK_NO_ERROR;
}

int RunPanelDrawings()
{
    FILE* log = OpenLog();
    Log(log, "\n--- panel drawings run ---\n");

    if (!g_pending_layouts.empty() || g_layout_action_pending)
    {
        Log(log, "Panel drawings layout is still processing\n");
        ProTKPrintf("Panel drawings: previous layout is still processing\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }

    VisitContext context;
    context.log = log;

    if (!LoadConfig(&context.config, log))
    {
        ProTKPrintf("Panel drawings: cannot load panel_drawings.cfg\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }

    ProMdl current_model = nullptr;
    ProError err = ProMdlCurrentGet(&current_model);
    if (err != PRO_TK_NO_ERROR || current_model == nullptr)
    {
        Log(log, "No current model, status=%d\n", err);
        ProTKPrintf("Panel drawings: open a generic part or assembly first\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }

    err = ProMdlTypeGet(current_model, &context.generic_type);
    if (err != PRO_TK_NO_ERROR ||
        (context.generic_type != PRO_MDL_PART && context.generic_type != PRO_MDL_ASSEMBLY))
    {
        Log(log, "Current model is not a part/assembly, status=%d, type=%d\n", err, context.generic_type);
        ProTKPrintf("Panel drawings: current model must be a part or assembly\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }

    context.generic_model = current_model;

    ProFamtable family_table;
    err = ProFamtableInit(current_model, &family_table);
    if (err == PRO_TK_NO_ERROR)
    {
        err = ProFamtableCheck(&family_table);
    }

    if (err != PRO_TK_NO_ERROR)
    {
        Log(log, "Family table is not available or empty, status=%d\n", err);
        ProTKPrintf("Panel drawings: family table is empty or unavailable\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }

    std::vector<std::wstring> available_instances;
    InstanceNameCollection collection;
    collection.config = &context.config;
    collection.names = &available_instances;
    collection.log = log;

    err = ProFamtableInstanceVisit(
        &family_table,
        CollectSelectableInstance,
        nullptr,
        reinterpret_cast<ProAppData>(&collection));
    if (err != PRO_TK_NO_ERROR)
    {
        Log(log, "FAIL collect family table instances, status=%d\n", err);
        ProTKPrintf("Panel drawings: cannot read family table instances\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }

    context.skipped = collection.auxiliary_skipped;
    Log(log, "Selectable family instances: available=%zu auxiliary_skipped=%d\n",
        available_instances.size(), collection.auxiliary_skipped);
    if (available_instances.empty())
    {
        Log(log, "No normal family table instances are available\n");
        ProTKPrintf("Panel drawings: no normal family instances found\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }

    std::vector<std::wstring> selected_instances;
    const InstanceSelectionResult selection_result = SelectInstancesForDrawing(
        available_instances,
        &selected_instances,
        log);
    if (selection_result == InstanceSelectionResult::Cancelled)
    {
        Log(log, "Instance selection cancelled by user\n");
        ProTKPrintf("Panel drawings: instance selection cancelled\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }
    if (selection_result == InstanceSelectionResult::Failed)
    {
        Log(log, "Instance selection dialog failed\n");
        ProTKPrintf("Panel drawings: cannot open instance selection dialog\n");
        if (log != nullptr)
        {
            fclose(log);
        }
        return 0;
    }

    Log(log, "Selected family instances: %zu of %zu\n",
        selected_instances.size(), available_instances.size());
    for (const std::wstring& instance_name : selected_instances)
    {
        Log(log, "SELECT instance: %S\n", instance_name.c_str());

        ProName name = {};
        ProFaminstance instance = {};
        CopyWide(name, instance_name);
        err = ProFaminstanceInit(name, &family_table, &instance);
        if (err != PRO_TK_NO_ERROR)
        {
            ++context.failed;
            Log(log, "FAIL initialize selected instance %S, status=%d\n",
                instance_name.c_str(), err);
            LogResult(log, instance_name, "CREATE_ERROR", err);
            continue;
        }

        ProcessInstance(
            &instance,
            PRO_TK_NO_ERROR,
            reinterpret_cast<ProAppData>(&context));
    }

    Log(log, "Processing done: selected=%zu queued=%d skipped=%d failed=%d\n",
        selected_instances.size(), context.queued, context.skipped, context.failed);
    ProTKPrintf("Panel drawings: queued=%d skipped=%d failed=%d\n",
                context.queued, context.skipped, context.failed);

    if (!g_pending_layouts.empty())
    {
        g_pending_layout_index = 0;
        const bool scheduled = ScheduleNextDrawingLayout(log);
        Log(log, "Deferred drawing layout queue: count=%zu scheduled=%d\n",
            g_pending_layouts.size(), scheduled ? 1 : 0);
    }

    if (log != nullptr)
    {
        fclose(log);
    }

    return 0;
}

uiCmdAccessState AccessAvailable(uiCmdAccessMode)
{
    return ACCESS_AVAILABLE;
}
}

extern "C" __declspec(dllexport) int user_initialize(
    int argc,
    char* argv[],
    char* version,
    char* build,
    wchar_t errbuf[80])
{
    (void)argc;
    (void)argv;
    (void)version;
    (void)build;
    (void)errbuf;

    FILE* log = OpenLog();
    Log(log, "\n--- panel drawings initialize ---\n");
    Log(log, "version=%s build=%s\n", version != nullptr ? version : "", build != nullptr ? build : "");

    wchar_t ribbon_save_option[] = L"tk_enable_ribbon_custom_save";
    wchar_t ribbon_save_value[] = L"yes";
    const ProError ribbon_save_status = ProConfigoptSet(
        ribbon_save_option,
        ribbon_save_value);
    Log(log, "ProConfigoptSet tk_enable_ribbon_custom_save=yes status=%d\n",
        ribbon_save_status);

    uiCmdCmdId command_id = nullptr;
    ProError status = ProCmdActionAdd(
        "PanelDrawingsCreate",
        reinterpret_cast<uiCmdCmdActFn>(RunPanelDrawings),
        uiProe2ndImmediate,
        AccessAvailable,
        PRO_B_TRUE,
        PRO_B_TRUE,
        &command_id);

    if (status == PRO_TK_E_FOUND)
    {
        Log(log, "ProCmdActionAdd status=%d command already registered\n", status);
        status = ProCmdCmdIdFind("PanelDrawingsCreate", &command_id);
        Log(log, "ProCmdCmdIdFind status=%d command_id=%d\n", status, command_id);
    }

    if (status == PRO_TK_NO_ERROR && command_id != nullptr)
    {
        Log(log, "ProCmdActionAdd status=%d command_id=%d\n", status, command_id);
        const ProError icon_status = ProCmdIconSet(
            command_id,
            const_cast<char*>(kCommandIcon));
        Log(log, "ProCmdIconSet status=%d icon=%s\n", icon_status, kCommandIcon);

        const ProError designate_status = ProCmdDesignate(
            command_id,
            "PanelDrawingsCreate",
            "PanelDrawingsHelp",
            "PanelDrawingsHelp",
            const_cast<wchar_t*>(kMessageFile));
        Log(log, "ProCmdDesignate status=%d\n", designate_status);

        status = ProMenubarmenuPushbuttonAdd(
            "Applications",
            "PanelDrawingsCreate",
            "PanelDrawingsCreate",
            "PanelDrawingsHelp",
            nullptr,
            PRO_B_FALSE,
            command_id,
            const_cast<wchar_t*>(kMessageFile));
        Log(log, "ProMenubarmenuPushbuttonAdd status=%d\n", status);
    }
    else
    {
        Log(log, "ProCmdActionAdd status=%d\n", status);
    }

    if (status != PRO_TK_NO_ERROR && errbuf != nullptr)
    {
        wcsncpy_s(errbuf, 80, L"panel_drawings init failed", _TRUNCATE);
    }

    if (log != nullptr)
    {
        fclose(log);
    }

    return status == PRO_TK_NO_ERROR ? 0 : static_cast<int>(status);
}

extern "C" __declspec(dllexport) void user_terminate()
{
    FILE* log = OpenLog();
    if (g_layout_action_pending)
    {
        const ProError remove_err = ProUIDialogAppActionRemove(
            nullptr,
            DeferredDrawingLayoutAction,
            nullptr);
        Log(log, "deferred layout callback remove status=%d\n", remove_err);
    }
    g_pending_layouts.clear();
    g_pending_layout_index = 0;
    g_layout_action_pending = false;
    Log(log, "--- panel drawings terminate ---\n");
    if (log != nullptr)
    {
        fclose(log);
    }
}
