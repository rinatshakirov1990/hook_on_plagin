#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <ProToolkit.h>
#include <ProArray.h>
#include <ProDrawing.h>
#include <ProDrawingView.h>
#include <ProFaminstance.h>
#include <ProFamtable.h>
#include <ProMdl.h>
#include <ProMenuBar.h>
#include <ProMessage.h>
#include <ProModelitem.h>
#include <ProParameter.h>
#include <ProPDF.h>
#include <ProSolid.h>
#include <ProTKRunTime.h>
#include <ProUICmd.h>
#include <ProUIDialog.h>
#include <ProUIList.h>
#include <ProUILabel.h>
#include <ProUILayout.h>
#include <ProUIMessage.h>
#include <ProUIPushbutton.h>
#include <ProUtil.h>
#include <ProWindows.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <climits>
#include <cstring>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "drawing_annotations.h"
#include "flat_export_cleanup.h"

namespace
{
std::wstring g_application_path;
constexpr wchar_t kMessageFile[] = L"panel_drawings.txt";
constexpr char kCommandIcon[] = "panel_drawings.png";
constexpr char kLayoutVersion[] = "bounded_zones_v4_readable_scales";

struct TemplateRule
{
    double from = 0.0;
    double to = 0.0;
    std::wstring drawing_template;
};

struct TemplateConfig
{
    std::wstring default_template;
    std::wstring dxf_template = L"flat_to_dxf";
    std::wstring flat_suffix = L"_FLAT";
    std::wstring parameter_name;
    std::wstring dimension_symbol;
    std::vector<TemplateRule> rules;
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
    int depth = 0;
    int parent_id = 0;
    ProPoint3d outline[2] = {};
    ProPoint3d zone[2] = {};
};

using Clock = std::chrono::steady_clock;

struct DrawingJob
{
    ProDrawing drawing = nullptr;
    ProDrawing dxf_drawing = nullptr;
    std::wstring drawing_name;
    std::wstring dxf_drawing_name;
    std::wstring flat_name;
    ProMdl instance_model = nullptr;
    ProMdl flat_model = nullptr;
    bool own_instance = false;
    bool own_flat = false;
    std::vector<DrawingViewLayout> layouts;
    int window_id = -1;
    int dxf_window_id = -1;
    int activation_attempts = 0;
    bool main_created = false;
    bool dxf_result_recorded = false;
    Clock::time_point started;
};

enum class BatchPhase
{
    Create,
    Layout,
    ReturnToSource,
    EraseDrawing,
    CreateDxf,
    ExportDxf,
    ReturnFromDxf,
    EraseDxf,
    EraseFlat,
    EraseInstance,
    Advance
};

struct DrawingBatch
{
    TemplateConfig config;
    ProMdl generic_model = nullptr;
    ProMdlType generic_type = PRO_MDL_UNUSED;
    std::wstring generic_name;
    std::wstring working_directory;
    std::wstring export_directory;
    ProPDFOptions pdf_options = nullptr;
    std::vector<std::wstring> names;
    size_t index = 0;
    DrawingJob job;
    BatchPhase phase = BatchPhase::Create;
    int source_window = -1;
    int created = 0;
    int pdf_exported = 0;
    int pdf_failed = 0;
    int dxf_exported = 0;
    int dxf_failed = 0;
    int skipped = 0;
    int failed = 0;
    bool callback_pending = false;
    bool in_callback = false;
    bool stopping = false;
    FILE* log = nullptr;
    Clock::time_point started = Clock::now();

    ~DrawingBatch()
    {
        if (pdf_options != nullptr) ProPDFoptionsFree(pdf_options);
        if (log != nullptr) fclose(log);
    }
};

std::unique_ptr<DrawingBatch> g_batch;
bool g_command_running = false;

constexpr double kOutlineTolerance = 0.1;
constexpr double kViewFitInset = 0.95;
constexpr double kScaleProbeFactor = 1.10;
constexpr double kScaleProbeSensitivity = 0.005;
constexpr double kMaxViewScaleUp = 4.0;
constexpr double kViewSpacing = 20.0; // Logical screen units; reduced only for tighter template gaps.
constexpr double kZoneExpansion = 0.25;

class ToolkitArrayGuard
{
public:
    explicit ToolkitArrayGuard(ProArray array) : array_(array) {}
    ~ToolkitArrayGuard() { if (array_ != nullptr) ProArrayFree(&array_); }
    ToolkitArrayGuard(const ToolkitArrayGuard&) = delete;
    ToolkitArrayGuard& operator=(const ToolkitArrayGuard&) = delete;
private:
    ProArray array_;
};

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
    if (!g_application_path.empty())
        _wfopen_s(&file, (g_application_path + L"\\panel_drawings.log").c_str(), L"a");
    return file;
}

bool LoadConfig(TemplateConfig* config, FILE* log)
{
    if (config == nullptr)
    {
        return false;
    }

    FILE* file = nullptr;
    const std::wstring config_path = g_application_path + L"\\config\\panel_drawings.cfg";
    if (_wfopen_s(&file, config_path.c_str(), L"r, ccs=UTF-8") != 0 || file == nullptr)
    {
        Log(log, "Cannot open config file: %S\n", config_path.c_str());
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

        if (word_count >= 2 && SameName(first, L"DXF_TEMPLATE"))
        {
            config->dxf_template = second;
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

    const auto valid_template = [](const std::wstring& name) {
        return !name.empty() && name.size() < PRO_NAME_SIZE &&
            name.find_first_of(L"./\\:*?\"<>|") == std::wstring::npos;
    };
    if ((!config->default_template.empty() && !valid_template(config->default_template)) ||
        !valid_template(config->dxf_template) ||
        config->parameter_name.size() >= PRO_NAME_SIZE ||
        config->dimension_symbol.size() >= PRO_NAME_SIZE ||
        std::any_of(config->rules.begin(), config->rules.end(),
            [&valid_template](const TemplateRule& rule) {
                return !std::isfinite(rule.from) || !std::isfinite(rule.to) ||
                    rule.from >= rule.to || !valid_template(rule.drawing_template);
            }))
    {
        Log(log, "Invalid template name, parameter name, or numeric interval in config\n");
        return false;
    }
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

    Log(log, "Config: template='%S', dxf_template='%S', flat_suffix='%S', rules=%zu\n",
        config->default_template.c_str(), config->dxf_template.c_str(),
        config->flat_suffix.c_str(), config->rules.size());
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
    if (end == name.c_str() + pos + 1 || *end != L'\0' || !std::isfinite(parsed))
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
        if (drawing != nullptr &&
            ProDwgcreateErrObjNameGet(drawing, errors, i, object_name) == PRO_TK_NO_ERROR)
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

ProError GetViewOutline(ProDrawing drawing, ProView view, ProPoint3d outline[2])
{
    const ProError err = ProDrawingViewOutlineGet(drawing, view, outline);
    if (err != PRO_TK_NO_ERROR) return err;
    for (int corner = 0; corner < 2; ++corner)
        for (int axis = 0; axis < 2; ++axis)
            if (!std::isfinite(outline[corner][axis])) return PRO_TK_GENERAL_ERROR;
    return OutlineWidth(outline) > kOutlineTolerance && OutlineHeight(outline) > kOutlineTolerance ?
        PRO_TK_NO_ERROR : PRO_TK_GENERAL_ERROR;
}

bool OutlinesOverlap(const ProPoint3d left[2], const ProPoint3d right[2])
{
    return left[0][0] < right[1][0] - kOutlineTolerance &&
        left[1][0] > right[0][0] + kOutlineTolerance &&
        left[0][1] < right[1][1] - kOutlineTolerance &&
        left[1][1] > right[0][1] + kOutlineTolerance;
}

bool IsProjectionChild(const DrawingViewLayout& layout)
{
    return layout.view != layout.scale_view &&
        (layout.view_type == PRO_VIEW_PROJECTION ||
            layout.view_type == PRO_VIEW_AUXILIARY);
}

std::vector<DrawingViewLayout> CaptureDrawingViewLayout(ProDrawing drawing, FILE* log)
{
    std::vector<DrawingViewLayout> layouts;
    ProView* views = nullptr;
    ProError err = ProDrawingViewsCollect(drawing, &views);
    ToolkitArrayGuard views_guard(reinterpret_cast<ProArray>(views));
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
            const ProError outline_err = GetViewOutline(drawing, layout.view, layout.outline);
            const ProError type_err =
                ProDrawingViewTypeGet(drawing, layout.view, &layout.view_type);
            const ProError id_err = ProDrawingViewIdGet(drawing, layout.view, &layout.view_id);
            ProError hierarchy_err = PRO_TK_NO_ERROR;
            for (int depth = 0; depth < 32; ++depth)
            {
                ProView parent_view = nullptr;
                const ProError parent_err =
                    ProDrawingViewParentGet(drawing, layout.scale_view, &parent_view);
                if (parent_err == PRO_TK_E_NOT_FOUND) break;
                if (parent_err != PRO_TK_NO_ERROR || parent_view == nullptr ||
                    parent_view == layout.scale_view || depth == 31)
                {
                    hierarchy_err = PRO_TK_GENERAL_ERROR;
                    break;
                }
                layout.scale_view = parent_view;
                ++layout.depth;
                if (depth == 0 && ProDrawingViewIdGet(drawing, parent_view, &layout.parent_id) != PRO_TK_NO_ERROR)
                    hierarchy_err = PRO_TK_GENERAL_ERROR;
            }
            const ProError scale_id_err = ProDrawingViewIdGet(drawing, layout.scale_view, &layout.scale_view_id);
            if (sheet_err != PRO_TK_NO_ERROR || outline_err != PRO_TK_NO_ERROR ||
                type_err != PRO_TK_NO_ERROR || id_err != PRO_TK_NO_ERROR || scale_id_err != PRO_TK_NO_ERROR ||
                hierarchy_err != PRO_TK_NO_ERROR ||
                OutlineWidth(layout.outline) <= kOutlineTolerance ||
                OutlineHeight(layout.outline) <= kOutlineTolerance)
            {
                Log(log, "  WARN skip view layout[%d], id=%d sheet_status=%d outline_status=%d\n",
                    i, layout.view_id, sheet_err, outline_err);
                layouts.clear();
                return layouts;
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

    return layouts;
}

bool RegenerateSheet(ProDrawing drawing, int sheet, FILE* log)
{
    const auto start = Clock::now();
    const ProError err = ProDwgSheetRegenerate(drawing, sheet);
    Log(log, "REGEN sheet=%d status=%d seconds=%.3f\n", sheet, err,
        std::chrono::duration<double>(Clock::now() - start).count());
    return err == PRO_TK_NO_ERROR;
}

bool BuildViewZones(std::vector<DrawingViewLayout>* layouts, FILE* log)
{
    // Reserve a bounded neighbourhood of each template view inside the original
    // drawing footprint. Do not treat all blank space (which can contain notes)
    // as available. Every pair then contributes one separating boundary.
    for (DrawingViewLayout& layout : *layouts)
    {
        for (int axis = 0; axis < 2; ++axis)
        {
            layout.zone[0][axis] = layout.outline[0][axis];
            layout.zone[1][axis] = layout.outline[1][axis];
            for (const DrawingViewLayout& other : *layouts)
            {
                if (other.sheet != layout.sheet) continue;
                layout.zone[0][axis] = std::min(layout.zone[0][axis], other.outline[0][axis]);
                layout.zone[1][axis] = std::max(layout.zone[1][axis], other.outline[1][axis]);
            }
            const double allowance = std::max(OutlineWidth(layout.outline), OutlineHeight(layout.outline)) * kZoneExpansion;
            layout.zone[0][axis] = std::max(layout.zone[0][axis], layout.outline[0][axis] - allowance);
            layout.zone[1][axis] = std::min(layout.zone[1][axis], layout.outline[1][axis] + allowance);
        }
    }
    for (size_t i = 0; i < layouts->size(); ++i)
        for (size_t j = i + 1; j < layouts->size(); ++j)
        {
            DrawingViewLayout& a = (*layouts)[i];
            DrawingViewLayout& b = (*layouts)[j];
            if (a.sheet != b.sheet) continue;
            const bool separate_x = a.outline[1][0] <= b.outline[0][0] || b.outline[1][0] <= a.outline[0][0];
            const bool separate_y = a.outline[1][1] <= b.outline[0][1] || b.outline[1][1] <= a.outline[0][1];
            if (!separate_x && !separate_y)
            {
                Log(log, "FAIL overlapping template views sheet=%d ids=%d,%d\n", a.sheet, a.view_id, b.view_id);
                return false;
            }
            const double dx = std::abs(OutlineCenter(a.outline, 0) - OutlineCenter(b.outline, 0)) /
                (OutlineWidth(a.outline) + OutlineWidth(b.outline));
            const double dy = std::abs(OutlineCenter(a.outline, 1) - OutlineCenter(b.outline, 1)) /
                (OutlineHeight(a.outline) + OutlineHeight(b.outline));
            const int axis = separate_x && (!separate_y || dx >= dy * 0.9) ? 0 : 1;
            DrawingViewLayout& low = a.outline[1][axis] <= b.outline[0][axis] ? a : b;
            DrawingViewLayout& high = &low == &a ? b : a;
            const double gap = high.outline[0][axis] - low.outline[1][axis];
            const double split = (low.outline[1][axis] + high.outline[0][axis]) / 2.0;
            const double half_spacing = std::min(kViewSpacing, gap) / 2.0;
            low.zone[1][axis] = std::min(low.zone[1][axis], split - half_spacing);
            high.zone[0][axis] = std::max(high.zone[0][axis], split + half_spacing);
        }
    for (const DrawingViewLayout& layout : *layouts)
    {
        if (OutlineWidth(layout.zone) <= kOutlineTolerance || OutlineHeight(layout.zone) <= kOutlineTolerance)
            return false;
        Log(log, "  view zone id=%d sheet=%d box=(%.3f,%.3f)-(%.3f,%.3f)\n",
            layout.view_id, layout.sheet, layout.zone[0][0], layout.zone[0][1], layout.zone[1][0], layout.zone[1][1]);
    }
    return true;
}

double ReadableScaleAtMost(double limit)
{
    if (!std::isfinite(limit) || limit <= 0.0) return 0.0;
    // Work with the printed ratio, not decimal scale factors. Rounding 0.034
    // down to 0.025 unnecessarily shrinks a view: 1:30 still fits the same box.
    constexpr double tolerance = 1e-10;
    if (limit < 1.0)
    {
        const double denominator = std::ceil((1.0 / limit) / (1.0 + tolerance));
        const double fitted = 1.0 / denominator;
        if (!std::isfinite(denominator) || fitted <= 0.0) return 0.0;

        // Prefer familiar ratios if they cost at most 10% of the linear size.
        // Otherwise keep the largest fitting ratio with an integer denominator.
        // The 1:2.5 ratio is an intentional exception to integer denominators.
        double preferred = 0.0;
        const double decade = std::pow(10.0, std::floor(std::log10(denominator)));
        for (double multiplier : {1.0, 1.5, 2.0, 2.5, 4.0, 5.0, 7.5, 10.0})
        {
            const double divisor = multiplier * decade;
            if (divisor < 2.0 || divisor == 7.5) continue;
            const double candidate = 1.0 / divisor;
            if (candidate <= limit * (1.0 + tolerance)) preferred = std::max(preferred, candidate);
        }
        if (preferred >= fitted * (0.9 - tolerance)) return preferred;
        // Prefer a round denominator such as 35 to 34, subject to the same
        // size budget. This also keeps similar large panels at the same scale.
        const double step = std::max(1.0, decade / 2.0);
        const double rounded = 1.0 / (std::ceil(denominator / step) * step);
        return rounded >= fitted * (0.9 - tolerance) ? rounded : fitted;
    }

    // Enlargements use familiar N:1 ratios, with integer steps in between.
    const double fitted = std::floor(limit * (1.0 + tolerance));
    double preferred = 1.0;
    const double decade = std::pow(10.0, std::floor(std::log10(limit)));
    for (double multiplier : {1.0, 2.0, 2.5, 4.0, 5.0, 10.0})
    {
        const double candidate = multiplier * decade;
        if (candidate <= limit * (1.0 + tolerance)) preferred = std::max(preferred, candidate);
    }
    return preferred >= fitted * (0.9 - tolerance) ? preferred : fitted;
}

std::string ScaleRatio(double scale)
{
    char ratio[64] = {};
    if (!std::isfinite(scale) || scale <= 0.0) return "invalid";
    if (scale < 1.0) sprintf_s(ratio, "1:%.10g", 1.0 / scale);
    else sprintf_s(ratio, "%.10g:1", scale);
    return ratio;
}

bool FitDrawingViewScales(ProDrawing drawing, const std::vector<DrawingViewLayout>& layouts, int sheet, FILE* log)
{
    struct Measurement
    {
        const DrawingViewLayout* layout = nullptr;
        ProPoint3d baseline[2] = {};
        bool responsive[2] = {};
    };
    struct Controller
    {
        ProView view = nullptr;
        int id = 0;
        double original = 0.0;
        double chosen = 0.0;
        std::vector<Measurement> measurements;
    };
    std::vector<Controller> controllers;
    for (const DrawingViewLayout& layout : layouts)
    {
        if (layout.sheet != sheet) continue;
        auto controller = std::find_if(controllers.begin(), controllers.end(),
            [&layout](const Controller& item) { return item.view == layout.scale_view; });
        if (controller == controllers.end())
        {
            Controller item;
            item.view = layout.scale_view;
            item.id = layout.scale_view_id;
            if (ProDrawingViewScaleGet(drawing, item.view, &item.original) != PRO_TK_NO_ERROR ||
                !std::isfinite(item.original) || item.original <= 0.0) return false;
            item.chosen = item.original;
            controllers.push_back(std::move(item));
            controller = controllers.end() - 1;
        }
        Measurement measurement;
        measurement.layout = &layout;
        if (GetViewOutline(drawing, layout.view, measurement.baseline) != PRO_TK_NO_ERROR) return false;
        controller->measurements.push_back(measurement);
    }
    if (controllers.empty()) return true;

    // Probe all root views in one regeneration. Fixed-scale detail views may not
    // respond to their parent; do not let those views force repeated parent shrinkage.
    bool probes_ok = true;
    for (const Controller& controller : controllers)
        if (ProDrawingViewScaleSet(drawing, controller.view, controller.original * kScaleProbeFactor) != PRO_TK_NO_ERROR)
            probes_ok = false;
    if (!probes_ok || !RegenerateSheet(drawing, sheet, log))
    {
        for (const Controller& controller : controllers)
            ProDrawingViewScaleSet(drawing, controller.view, controller.original);
        return false;
    }
    bool measured = true;
    for (Controller& controller : controllers)
    {
        double maximum = controller.original * kMaxViewScaleUp;
        bool responsive = false;
        for (Measurement& measurement : controller.measurements)
        {
            ProPoint3d probe[2] = {};
            if (GetViewOutline(drawing, measurement.layout->view, probe) != PRO_TK_NO_ERROR)
            {
                measured = false;
                continue;
            }
            for (int axis = 0; axis < 2; ++axis)
            {
                const double baseline = measurement.baseline[1][axis] - measurement.baseline[0][axis];
                const double change = probe[1][axis] - probe[0][axis] - baseline;
                const double available = measurement.layout->zone[1][axis] - measurement.layout->zone[0][axis];
                measurement.responsive[axis] = change > std::max(kOutlineTolerance, baseline * kScaleProbeSensitivity);
                if (!measurement.responsive[axis])
                {
                    if (baseline > available + kOutlineTolerance) measured = false;
                    continue;
                }
                responsive = true;
                // Both width AND height constrain every projection group.
                const double limit = controller.original + (available * kViewFitInset - baseline) *
                    controller.original * (kScaleProbeFactor - 1.0) / change;
                maximum = std::min(maximum, limit);
            }
        }
        if (responsive) controller.chosen = ReadableScaleAtMost(maximum);
        Log(log, "  scale choice controller=%d limit=%.10g ratio=%s\n",
            controller.id, maximum, ScaleRatio(controller.chosen).c_str());
        if (!std::isfinite(controller.chosen) || controller.chosen <= 0.0) measured = false;
    }
    bool applied = true;
    for (const Controller& controller : controllers)
    {
        const double scale = measured ? controller.chosen : controller.original;
        if (ProDrawingViewScaleSet(drawing, controller.view, scale) != PRO_TK_NO_ERROR) applied = false;
        Log(log, "  fit scale controller=%d old=%.6f new=%.6f ratio=%s\n",
            controller.id, controller.original, scale, ScaleRatio(scale).c_str());
    }
    if (!measured || !applied || !RegenerateSheet(drawing, sheet, log)) return false;

    // Bounded correction for outlines whose response is not perfectly linear.
    for (int pass = 0; pass < 3; ++pass)
    {
        bool corrected = false;
        for (Controller& controller : controllers)
        {
            double factor = 1.0;
            for (const Measurement& measurement : controller.measurements)
            {
                ProPoint3d current[2] = {};
                if (GetViewOutline(drawing, measurement.layout->view, current) != PRO_TK_NO_ERROR) return false;
                for (int axis = 0; axis < 2; ++axis)
                {
                    const double extent = current[1][axis] - current[0][axis];
                    const double available = measurement.layout->zone[1][axis] - measurement.layout->zone[0][axis];
                    if (extent <= available + kOutlineTolerance) continue;
                    if (!measurement.responsive[axis]) return false;
                    factor = std::min(factor, available * kViewFitInset / extent);
                }
            }
            if (factor < 1.0)
            {
                if (pass == 2) return false;
                controller.chosen = ReadableScaleAtMost(controller.chosen * factor);
                if (controller.chosen <= 0.0 ||
                    ProDrawingViewScaleSet(drawing, controller.view, controller.chosen) != PRO_TK_NO_ERROR) return false;
                Log(log, "  scale correction controller=%d pass=%d ratio=%s\n",
                    controller.id, pass + 1, ScaleRatio(controller.chosen).c_str());
                corrected = true;
            }
        }
        if (!corrected) return true;
        if (!RegenerateSheet(drawing, sheet, log)) return false;
    }
    return false;
}

bool PositionDrawingViews(ProDrawing drawing, const std::vector<DrawingViewLayout>& layouts, int sheet, FILE* log)
{
    std::vector<const DrawingViewLayout*> ordered;
    for (const DrawingViewLayout& layout : layouts) if (layout.sheet == sheet) ordered.push_back(&layout);
    std::stable_sort(ordered.begin(), ordered.end(), [](const DrawingViewLayout* a, const DrawingViewLayout* b) {
        return a->depth < b->depth;
    });
    for (int pass = 0; pass < 2; ++pass)
    {
        bool moved = false;
        for (const DrawingViewLayout* layout : ordered)
        {
            ProPoint3d current[2] = {};
            if (GetViewOutline(drawing, layout->view, current) != PRO_TK_NO_ERROR) return false;
            ProVector move = {};
            for (int axis = 0; axis < 2; ++axis)
            {
                const double extent = current[1][axis] - current[0][axis];
                const double available = layout->zone[1][axis] - layout->zone[0][axis];
                if (extent > available + kOutlineTolerance) return false;
                const double padding = std::min(available * (1.0 - kViewFitInset) / 2.0,
                    std::max(0.0, (available - extent) / 2.0));
                const double low = layout->zone[0][axis] + extent / 2.0 + padding;
                const double high = std::max(low, layout->zone[1][axis] - extent / 2.0 - padding);
                const double target = std::clamp(OutlineCenter(layout->outline, axis), low, high);
                move[axis] = target - OutlineCenter(current, axis);
            }
            if (IsProjectionChild(*layout))
            {
                for (const DrawingViewLayout& parent : layouts)
                    if (parent.view_id == layout->parent_id && parent.sheet == sheet)
                        for (int axis = 0; axis < 2; ++axis)
                            if (std::abs(OutlineCenter(layout->outline, axis) - OutlineCenter(parent.outline, axis)) <= kOutlineTolerance)
                                move[axis] = 0.0; // Keep the native projection alignment to its parent.
            }
            if (std::abs(move[0]) <= kOutlineTolerance && std::abs(move[1]) <= kOutlineTolerance) continue;
            const ProError err = ProDrawingViewMove(drawing, layout->view, move);
            Log(log, "  position id=%d pass=%d move=(%.3f,%.3f) status=%d\n",
                layout->view_id, pass + 1, move[0], move[1], err);
            if (err != PRO_TK_NO_ERROR) return false;
            moved = true;
        }
        if (!moved) break;
        if (!RegenerateSheet(drawing, sheet, log)) return false;
    }
    std::vector<DrawingViewLayout> measured;
    for (const DrawingViewLayout* layout : ordered)
    {
        DrawingViewLayout current = *layout;
        if (GetViewOutline(drawing, layout->view, current.outline) != PRO_TK_NO_ERROR) return false;
        bool fits = true;
        for (int axis = 0; axis < 2; ++axis)
            fits = fits && current.outline[0][axis] >= layout->zone[0][axis] - kOutlineTolerance &&
                current.outline[1][axis] <= layout->zone[1][axis] + kOutlineTolerance;
        Log(log, "  view result id=%d fits=%d box=(%.3f,%.3f)-(%.3f,%.3f)\n", layout->view_id, fits ? 1 : 0,
            current.outline[0][0], current.outline[0][1], current.outline[1][0], current.outline[1][1]);
        if (!fits) return false;
        for (const DrawingViewLayout& other : measured)
            if (OutlinesOverlap(current.outline, other.outline)) return false;
        measured.push_back(current);
    }
    return true;
}

bool RestoreDrawingViewLayout(ProDrawing drawing, const std::vector<DrawingViewLayout>& captured, FILE* log)
{
    if (captured.empty()) return false;
    std::vector<DrawingViewLayout> layouts = captured;
    if (!BuildViewZones(&layouts, log)) return false;
    int original_sheet = 0, sheet_count = 0;
    if (ProDrawingCurrentSheetGet(drawing, &original_sheet) != PRO_TK_NO_ERROR ||
        ProDrawingSheetsCount(drawing, &sheet_count) != PRO_TK_NO_ERROR || sheet_count < 1) return false;
    for (int sheet = 1; sheet <= sheet_count; ++sheet)
    {
        if (ProDrawingCurrentSheetSet(drawing, sheet) != PRO_TK_NO_ERROR ||
            !RegenerateSheet(drawing, sheet, log) ||
            !FitDrawingViewScales(drawing, layouts, sheet, log) ||
            !PositionDrawingViews(drawing, layouts, sheet, log)) return false;
        std::vector<int> view_ids;
        for (const auto& layout : layouts)
            if (layout.sheet == sheet) view_ids.push_back(layout.view_id);
        if (!drawing_annotations::Fit(drawing, sheet, view_ids, log))
        {
            Log(log, "ANNOTATION_ERROR sheet=%d result=FAILED\n", sheet);
            return false;
        }
    }
    return ProDrawingCurrentSheetSet(drawing, original_sheet) == PRO_TK_NO_ERROR;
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
    if (view_layouts->empty()) return false;

    ProSolid* solids = nullptr;
    ProError err = ProDrawingSolidsCollect(drawing, &solids);
    ToolkitArrayGuard solids_guard(reinterpret_cast<ProArray>(solids));
    if (err != PRO_TK_NO_ERROR || solids == nullptr)
    {
        Log(log, "  FAIL collect drawing solids, status=%d\n", err);
        return false;
    }

    int count = 0;
    err = ProArraySizeGet(reinterpret_cast<ProArray>(solids), &count);
    if (err != PRO_TK_NO_ERROR)
    {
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
        else
        {
            ++failed;
        }
    }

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

double ElapsedSeconds(Clock::time_point start)
{
    return std::chrono::duration<double>(Clock::now() - start).count();
}

void LogMemory(FILE* log)
{
    PROCESS_MEMORY_COUNTERS_EX memory = {};
    memory.cb = sizeof(memory);
    if (GetProcessMemoryInfo(GetCurrentProcess(),
            reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)))
        Log(log, "MEMORY private_mb=%.1f working_set_mb=%.1f\n",
            memory.PrivateUsage / 1048576.0, memory.WorkingSetSize / 1048576.0);
}

ProMdl FindSessionModel(const std::wstring& name, ProMdlType type)
{
    ProMdlName mdl_name = {};
    CopyWide(mdl_name, name);
    ProMdl model = nullptr;
    return ProMdlnameInit(mdl_name, static_cast<ProMdlfileType>(type), &model) ==
        PRO_TK_NO_ERROR ? model : nullptr;
}

bool SessionModelAbsent(const std::wstring& name, ProMdlType type)
{
    ProMdlName mdl_name = {};
    CopyWide(mdl_name, name);
    ProMdl model = nullptr;
    // A lookup failure must not be mistaken for successful erasure.
    return ProMdlnameInit(mdl_name, static_cast<ProMdlfileType>(type), &model) == PRO_TK_E_NOT_FOUND;
}

bool DrawingFileExists(const std::wstring& directory, const std::wstring& name)
{
    const std::wstring path = directory + L"\\" + name + L".drw";
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        return true;

    WIN32_FIND_DATAW file = {};
    HANDLE search = FindFirstFileW((path + L".*").c_str(), &file);
    if (search == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do
    {
        const wchar_t* version = wcsrchr(file.cFileName, L'.');
        if (!(file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && version != nullptr &&
            version[1] != L'\0' &&
            wcsspn(version + 1, L"0123456789") == wcslen(version + 1))
        {
            found = true;
            break;
        }
    } while (FindNextFileW(search, &file));
    FindClose(search);
    return found;
}

bool ConfigurePdfExport(DrawingBatch* batch)
{
    if (batch == nullptr) return false;
    ProError err = ProPDFoptionsAlloc(&batch->pdf_options);
    if (err == PRO_TK_NO_ERROR)
        err = ProPDFoptionsBoolpropertySet(batch->pdf_options,
            PRO_PDFOPT_LAUNCH_VIEWER, PRO_B_FALSE);
    if (err == PRO_TK_NO_ERROR)
        err = ProPDFoptionsIntpropertySet(batch->pdf_options,
            PRO_PDFOPT_EXPORT_MODE, PRO_PDF_2D_DRAWING);
    Log(batch->log, "PDF_OPTIONS status=%d\n", err);
    if (err == PRO_TK_NO_ERROR) return true;
    if (batch->pdf_options != nullptr)
    {
        ProPDFoptionsFree(batch->pdf_options);
        batch->pdf_options = nullptr;
    }
    return false;
}

void ExportCurrentDrawingToPdf(DrawingBatch& batch, DrawingJob& job)
{
    std::wstring output_path = batch.export_directory;
    if (!output_path.empty() && output_path.back() != L'\\' && output_path.back() != L'/')
        output_path += L'\\';
    output_path += job.drawing_name + L".pdf";

    ProError err = PRO_TK_BAD_INPUTS;
    const auto started = Clock::now();
    if (output_path.size() < PRO_PATH_SIZE)
    {
        ProPath output_file = {};
        CopyWide(output_file, output_path);
        err = ProPDFExport(reinterpret_cast<ProMdl>(job.drawing), output_file,
            batch.pdf_options);
    }
    Log(batch.log, "TIMING pdf seconds=%.3f status=%d output=%S\n",
        ElapsedSeconds(started), err, output_path.c_str());
    if (err == PRO_TK_NO_ERROR)
    {
        ++batch.pdf_exported;
        Log(batch.log, "PDF_EXPORT instance=%S result=PDF_EXPORTED output=%S toolkit_status=%d\n",
            job.drawing_name.c_str(), output_path.c_str(), err);
    }
    else
    {
        ++batch.pdf_failed;
        Log(batch.log, "PDF_EXPORT instance=%S result=PDF_EXPORT_ERROR output=%S toolkit_status=%d\n",
            job.drawing_name.c_str(), output_path.c_str(), err);
    }
}

void RecordDxfResult(
    DrawingBatch& batch,
    DrawingJob& job,
    const char* result,
    ProError err,
    const std::wstring& output_path = std::wstring())
{
    if (job.dxf_result_recorded) return;
    job.dxf_result_recorded = true;
    if (err == PRO_TK_NO_ERROR) ++batch.dxf_exported;
    else ++batch.dxf_failed;
    Log(batch.log,
        "DXF_EXPORT instance=%S result=%s output=%S toolkit_status=%d\n",
        job.drawing_name.c_str(), result, output_path.c_str(), err);
}

void DrawingBatchAction(char*, char*, ProAppData);

void FinishBatch(const char* reason)
{
    if (!g_batch) return;
    if (g_batch->callback_pending)
    {
        const ProError remove_err = ProUIDialogAppActionRemove(nullptr, DrawingBatchAction, nullptr);
        if (remove_err != PRO_TK_NO_ERROR)
        {
            g_batch->stopping = true;
            Log(g_batch->log, "FAIL remove callback status=%d; stop deferred\n", remove_err);
            return;
        }
        g_batch->callback_pending = false;
    }
    Log(g_batch->log,
        "BATCH_END reason=%s created=%d pdf_exported=%d pdf_failed=%d dxf_exported=%d dxf_failed=%d skipped=%d failed=%d processed=%zu total=%zu seconds=%.3f\n",
        reason, g_batch->created, g_batch->pdf_exported, g_batch->pdf_failed,
        g_batch->dxf_exported, g_batch->dxf_failed,
        g_batch->skipped, g_batch->failed,
        g_batch->index, g_batch->names.size(), ElapsedSeconds(g_batch->started));
    LogMemory(g_batch->log);
    ProTKPrintf("Panel drawings: %s; created=%d PDF=%d PDF_errors=%d DXF=%d DXF_errors=%d skipped=%d failed=%d. See panel_drawings.log\n",
        reason, g_batch->created, g_batch->pdf_exported, g_batch->pdf_failed,
        g_batch->dxf_exported, g_batch->dxf_failed,
        g_batch->skipped, g_batch->failed);
    g_batch.reset();
}

bool ScheduleBatch(BatchPhase phase)
{
    g_batch->phase = phase;
    const ProError err = ProUIDialogAppActionSet(nullptr, DrawingBatchAction, nullptr);
    if (err != PRO_TK_NO_ERROR)
    {
        Log(g_batch->log, "FAIL schedule phase=%d status=%d; current drawing retained\n",
            static_cast<int>(phase), err);
        FinishBatch("callback registration failed");
        return false;
    }
    g_batch->callback_pending = true;
    return true;
}

bool IsActiveModel(ProMdl expected, int window)
{
    ProMdl active = nullptr;
    ProMdl owner = nullptr;
    int current = -1;
    return ProMdlCurrentGet(&active) == PRO_TK_NO_ERROR && active == expected &&
        ProWindowCurrentGet(&current) == PRO_TK_NO_ERROR && current == window &&
        ProWindowMdlGet(window, &owner) == PRO_TK_NO_ERROR && owner == expected;
}

void ActivateForPhase(int window, BatchPhase phase)
{
    if (!ScheduleBatch(phase)) return;
    // Activation is deferred by Creo. Register first, then yield without further Toolkit calls.
    const ProError err = ProWindowActivate(window);
    if (err != PRO_TK_NO_ERROR)
    {
        Log(g_batch->log, "FAIL activate window=%d status=%d\n", window, err);
        g_batch->stopping = true;
    }
}

bool MakeDxfDrawingName(DrawingBatch& batch, std::wstring* result)
{
    if (result == nullptr) return false;
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        wchar_t candidate[PRO_NAME_SIZE] = {};
        if (swprintf_s(candidate, L"PDXF_%08lX_%04zu_%02d",
                static_cast<unsigned long>(GetCurrentProcessId()),
                batch.index % 10000, attempt) < 0)
            return false;
        if (FindSessionModel(candidate, PRO_MDL_DRAWING) == nullptr &&
            !DrawingFileExists(batch.working_directory, candidate))
        {
            *result = candidate;
            return true;
        }
    }
    return false;
}

void CreateDxfDrawing()
{
    DrawingBatch& batch = *g_batch;
    DrawingJob& job = batch.job;
    if (!job.main_created || job.flat_model == nullptr)
    {
        ScheduleBatch(BatchPhase::EraseFlat);
        return;
    }
    if (!MakeDxfDrawingName(batch, &job.dxf_drawing_name))
    {
        RecordDxfResult(batch, job, "DXF_CREATE_ERROR", PRO_TK_INVALID_NAME);
        ScheduleBatch(BatchPhase::EraseFlat);
        return;
    }

    ProMdlName drawing_name = {};
    ProMdlName template_name = {};
    CopyWide(drawing_name, job.dxf_drawing_name);
    CopyWide(template_name, batch.config.dxf_template);
    ProMdlnameShortdata model_data = {};
    FillModelShortData(job.flat_model, job.flat_name, &model_data);
    ProDwgcreateErrs errors = nullptr;
    const auto started = Clock::now();
    const ProError create_err = ProDrawingFromTemplateCreate(drawing_name,
        template_name, &model_data, PRODWGCREATE_WRITE_ERRORS_TO_FILE,
        &job.dxf_drawing, &errors);
    Log(batch.log,
        "TIMING dxf_drawing_create seconds=%.3f status=%d template=%S model=%S temporary=%S\n",
        ElapsedSeconds(started), create_err, batch.config.dxf_template.c_str(),
        job.flat_name.c_str(), job.dxf_drawing_name.c_str());
    LogDrawingCreateErrors(batch.log, job.dxf_drawing, errors);
    if (errors != nullptr) ProDwgcreateErrsFree(&errors);
    if (create_err == PRO_TK_E_FOUND)
        job.dxf_drawing = nullptr; // Never operate on a pre-existing drawing.
    if (create_err != PRO_TK_NO_ERROR || job.dxf_drawing == nullptr)
    {
        RecordDxfResult(batch, job, "DXF_CREATE_ERROR", create_err);
        ScheduleBatch(job.dxf_drawing != nullptr ? BatchPhase::EraseDxf :
            BatchPhase::EraseFlat);
        return;
    }

    ProError err = ProObjectwindowMdlnameCreate(drawing_name, PRO_DRAWING,
        &job.dxf_window_id);
    if (err == PRO_TK_NO_ERROR)
        err = ProMdlDisplay(reinterpret_cast<ProMdl>(job.dxf_drawing));
    if (err != PRO_TK_NO_ERROR)
    {
        RecordDxfResult(batch, job, "DXF_CREATE_ERROR", err);
        ScheduleBatch(job.dxf_window_id >= 0 ? BatchPhase::ReturnFromDxf :
            BatchPhase::EraseDxf);
        return;
    }
    job.activation_attempts = 1;
    ActivateForPhase(job.dxf_window_id, BatchPhase::ExportDxf);
}

void ExportDxfDrawing()
{
    DrawingBatch& batch = *g_batch;
    DrawingJob& job = batch.job;
    if (FindSessionModel(job.dxf_drawing_name, PRO_MDL_DRAWING) !=
        reinterpret_cast<ProMdl>(job.dxf_drawing))
    {
        RecordDxfResult(batch, job, "DXF_EXPORT_ERROR", PRO_TK_E_NOT_FOUND);
        ActivateForPhase(batch.source_window, BatchPhase::ReturnFromDxf);
        return;
    }
    if (!IsActiveModel(reinterpret_cast<ProMdl>(job.dxf_drawing), job.dxf_window_id))
    {
        if (++job.activation_attempts <= 3)
            ActivateForPhase(job.dxf_window_id, BatchPhase::ExportDxf);
        else
        {
            RecordDxfResult(batch, job, "DXF_EXPORT_ERROR", PRO_TK_BAD_CONTEXT);
            ActivateForPhase(batch.source_window, BatchPhase::ReturnFromDxf);
        }
        return;
    }

    std::wstring output_path = batch.export_directory;
    if (!output_path.empty() && output_path.back() != L'\\' &&
        output_path.back() != L'/')
        output_path += L'\\';
    output_path += job.drawing_name + L".dxf";

    ProError err = PRO_TK_BAD_INPUTS;
    const auto started = Clock::now();
    if (output_path.size() < PRO_PATH_SIZE)
    {
        int sheet = 0;
        err = ProDrawingCurrentSheetGet(job.dxf_drawing, &sheet);
        if (err == PRO_TK_NO_ERROR)
            err = ProDwgSheetRegenerate(job.dxf_drawing, sheet);
        if (err == PRO_TK_NO_ERROR)
            err = flat_export_cleanup::Clean(job.dxf_drawing, sheet, batch.log);
        if (err == PRO_TK_NO_ERROR)
            err = ProDwgSheetRegenerate(job.dxf_drawing, sheet);
        if (err == PRO_TK_NO_ERROR)
        {
            ProPath output_file = {};
            CopyWide(output_file, output_path);
            err = Pro2dExport(PRO_DXF_FILE, output_file,
                reinterpret_cast<ProMdl>(job.dxf_drawing), nullptr);
        }
    }
    Log(batch.log, "TIMING dxf seconds=%.3f status=%d output=%S\n",
        ElapsedSeconds(started), err, output_path.c_str());
    RecordDxfResult(batch, job,
        err == PRO_TK_NO_ERROR ? "DXF_EXPORTED" : "DXF_EXPORT_ERROR",
        err, output_path);
    job.activation_attempts = 1;
    ActivateForPhase(batch.source_window, BatchPhase::ReturnFromDxf);
}

bool InitBatchInstance(const std::wstring& name, ProFaminstance* instance)
{
    ProFamtable table = {};
    ProName instance_name = {};
    if (name.size() >= std::size(instance_name)) return false;
    CopyWide(instance_name, name);
    return ProFamtableInit(g_batch->generic_model, &table) == PRO_TK_NO_ERROR &&
        ProFaminstanceInit(instance_name, &table, instance) == PRO_TK_NO_ERROR;
}

void FailJob(const char* result, ProError err)
{
    ++g_batch->failed;
    LogResult(g_batch->log, g_batch->job.drawing_name, result, err);
    if (g_batch->job.drawing != nullptr)
    {
        // Keep the incomplete drawing available for inspection/recovery. Never save it as success.
        FinishBatch("stopped; incomplete drawing retained in session");
        return;
    }
    ActivateForPhase(g_batch->source_window, BatchPhase::ReturnToSource);
}

void CreateNextDrawing()
{
    DrawingBatch& batch = *g_batch;
    if (batch.index == batch.names.size())
    {
        FinishBatch("finished");
        return;
    }

    batch.job = DrawingJob();
    DrawingJob& job = batch.job;
    job.started = Clock::now();
    job.drawing_name = batch.names[batch.index];
    job.flat_name = job.drawing_name + batch.config.flat_suffix;
    Log(batch.log, "\nITEM_BEGIN index=%zu total=%zu instance=%S\n",
        batch.index + 1, batch.names.size(), job.drawing_name.c_str());

    // Check before loading either instance or copying/regenerating the template.
    if (FindSessionModel(job.drawing_name, PRO_MDL_DRAWING) != nullptr ||
        DrawingFileExists(batch.working_directory, job.drawing_name))
    {
        ++batch.skipped;
        LogResult(batch.log, job.drawing_name, "DRAWING_EXISTS");
        ScheduleBatch(BatchPhase::Advance);
        return;
    }

    ProFaminstance instance = {};
    ProFaminstance flat = {};
    if (!InitBatchInstance(job.drawing_name, &instance))
    {
        FailJob("CREATE_ERROR", PRO_TK_E_NOT_FOUND);
        return;
    }
    // The configured suffix defines the pair. Creo's flat-state metadata is
    // not a geometric test and can also mark folded rows as flat-state instances.
    if (!InitBatchInstance(job.flat_name, &flat))
    {
        FailJob("FLAT_NOT_FOUND", PRO_TK_E_NOT_FOUND);
        return;
    }

    // Record ownership BEFORE retrieval of either instance: retrieval can load dependencies.
    ProError normal_status = ProFaminstanceMdlGet(&instance, &job.instance_model);
    ProError flat_status = ProFaminstanceMdlGet(&flat, &job.flat_model);
    if ((normal_status != PRO_TK_NO_ERROR && normal_status != PRO_TK_E_NOT_FOUND) ||
        (flat_status != PRO_TK_NO_ERROR && flat_status != PRO_TK_E_NOT_FOUND))
    {
        FailJob("CREATE_ERROR", PRO_TK_GENERAL_ERROR);
        return;
    }
    job.own_instance = normal_status == PRO_TK_E_NOT_FOUND;
    job.own_flat = flat_status == PRO_TK_E_NOT_FOUND;
    if (job.own_instance) normal_status = ProFaminstanceRetrieve(&instance, &job.instance_model);
    if (normal_status != PRO_TK_NO_ERROR || job.instance_model == nullptr)
    {
        FailJob("CREATE_ERROR", normal_status);
        return;
    }
    if (job.own_flat) flat_status = ProFaminstanceRetrieve(&flat, &job.flat_model);
    if (flat_status != PRO_TK_NO_ERROR || job.flat_model == nullptr)
    {
        FailJob("FLAT_NOT_FOUND", flat_status);
        return;
    }
    Log(batch.log, "TIMING retrieve seconds=%.3f\n", ElapsedSeconds(job.started));

    double length = 0.0;
    std::wstring selected_template;
    if ((batch.config.default_template.empty() &&
            !GetLength(job.instance_model, batch.config, job.drawing_name, &length)) ||
        !SelectTemplate(batch.config, length, &selected_template))
    {
        FailJob("CREATE_ERROR", PRO_TK_E_NOT_FOUND);
        return;
    }

    ProMdlName name = {}, template_name = {};
    CopyWide(name, job.drawing_name);
    CopyWide(template_name, selected_template);
    ProMdlnameShortdata model_data = {};
    FillModelShortData(batch.generic_model, batch.generic_name, &model_data);
    ProDwgcreateErrs errors = nullptr;
    const auto create_started = Clock::now();
    // Open a separate window explicitly, keeping the source generic window intact.
    const ProError create_err = ProDrawingFromTemplateCreate(name, template_name, &model_data,
        PRODWGCREATE_WRITE_ERRORS_TO_FILE, &job.drawing, &errors);
    Log(batch.log, "TIMING create seconds=%.3f status=%d template=%S\n",
        ElapsedSeconds(create_started), create_err, selected_template.c_str());
    LogDrawingCreateErrors(batch.log, job.drawing, errors);
    if (errors != nullptr) ProDwgcreateErrsFree(&errors);
    if (create_err == PRO_TK_E_FOUND)
    {
        job.drawing = nullptr; // An existing drawing is never owned by this run.
        ++batch.skipped;
        LogResult(batch.log, job.drawing_name, "DRAWING_EXISTS", create_err);
        ActivateForPhase(batch.source_window, BatchPhase::ReturnToSource);
        return;
    }
    if (create_err != PRO_TK_NO_ERROR || job.drawing == nullptr)
    {
        FailJob("CREATE_ERROR", create_err);
        return;
    }
    ProError err = ProObjectwindowMdlnameCreate(name, PRO_DRAWING, &job.window_id);
    if (err == PRO_TK_NO_ERROR) err = ProMdlDisplay(reinterpret_cast<ProMdl>(job.drawing));
    if (err != PRO_TK_NO_ERROR)
    {
        FailJob("CREATE_ERROR", err);
        return;
    }
    job.activation_attempts = 1;
    ActivateForPhase(job.window_id, BatchPhase::Layout);
}

bool RefreshViewHandles(ProDrawing drawing, std::vector<DrawingViewLayout>* layouts)
{
    for (DrawingViewLayout& layout : *layouts)
    {
        if (ProDrawingViewInit(drawing, layout.view_id, &layout.view) != PRO_TK_NO_ERROR ||
            ProDrawingViewInit(drawing, layout.scale_view_id, &layout.scale_view) != PRO_TK_NO_ERROR)
            return false;
    }
    return true;
}

void LayoutCurrentDrawing()
{
    DrawingBatch& batch = *g_batch;
    DrawingJob& job = batch.job;
    if (FindSessionModel(job.drawing_name, PRO_MDL_DRAWING) != reinterpret_cast<ProMdl>(job.drawing))
    {
        FinishBatch("drawing removed or replaced during processing");
        return;
    }
    if (!IsActiveModel(reinterpret_cast<ProMdl>(job.drawing), job.window_id))
    {
        if (++job.activation_attempts <= 3)
            ActivateForPhase(job.window_id, BatchPhase::Layout);
        else FailJob("REGEN_OR_SAVE_ERROR", PRO_TK_BAD_CONTEXT);
        return;
    }

    const auto layout_started = Clock::now();
    if (!ReplaceDrawingSolidsWithInstances(job.drawing, batch.generic_name,
            batch.generic_name + batch.config.flat_suffix, job.flat_name,
            job.instance_model, job.flat_model, &job.layouts, batch.log) ||
        !RefreshViewHandles(job.drawing, &job.layouts) ||
        !RestoreDrawingViewLayout(job.drawing, job.layouts, batch.log))
    {
        FailJob("REGEN_OR_SAVE_ERROR", PRO_TK_GENERAL_ERROR);
        return;
    }
    Log(batch.log, "TIMING layout seconds=%.3f\n", ElapsedSeconds(layout_started));
    const auto save_started = Clock::now();
    const ProError save_err = ProMdlSave(reinterpret_cast<ProMdl>(job.drawing));
    Log(batch.log, "TIMING save seconds=%.3f status=%d\n", ElapsedSeconds(save_started), save_err);
    if (save_err != PRO_TK_NO_ERROR)
    {
        FailJob("REGEN_OR_SAVE_ERROR", save_err);
        return;
    }
    ++batch.created;
    job.main_created = true;
    LogResult(batch.log, job.drawing_name, "DRAWING_CREATED");
    ExportCurrentDrawingToPdf(batch, job);
    job.layouts.clear();
    job.activation_attempts = 1;
    ActivateForPhase(batch.source_window, BatchPhase::ReturnToSource);
}

void EraseOwnedInstance(const std::wstring& name, bool owned, BatchPhase next)
{
    if (!owned)
    {
        ScheduleBatch(next);
        return;
    }
    ProFaminstance instance = {};
    ProMdl model = nullptr;
    if (!InitBatchInstance(name, &instance))
    {
        FinishBatch("family table changed; cleanup stopped");
        return;
    }
    const ProError get_err = ProFaminstanceMdlGet(&instance, &model);
    if (get_err == PRO_TK_E_NOT_FOUND)
    {
        ScheduleBatch(next);
        return;
    }
    int window = -1;
    if (get_err != PRO_TK_NO_ERROR || model == nullptr || model == g_batch->generic_model ||
        ProMdlWindowGet(model, &window) == PRO_TK_NO_ERROR)
    {
        FinishBatch("instance in use; cleanup stopped");
        return;
    }
    if (!ScheduleBatch(next)) return;
    const ProError err = ProFaminstanceErase(&instance);
    Log(g_batch->log, "CLEANUP instance=%S status=%d\n", name.c_str(), err);
    if (err != PRO_TK_NO_ERROR && err != PRO_TK_E_NOT_FOUND) g_batch->stopping = true;
    // No Toolkit calls after erasure. The next callback verifies it completed.
}

void AdvanceBatch()
{
    DrawingBatch& batch = *g_batch;
    if (batch.stopping)
    {
        FinishBatch("operation failed; remaining models retained");
        return;
    }
    ProPath directory = {};
    if (FindSessionModel(batch.generic_name, batch.generic_type) != batch.generic_model ||
        ProDirectoryCurrentGet(directory) != PRO_TK_NO_ERROR ||
        !SameName(directory, batch.working_directory))
    {
        FinishBatch("source model or working directory changed");
        return;
    }

    DrawingJob& job = batch.job;
    if (batch.phase != BatchPhase::Layout && batch.phase != BatchPhase::ExportDxf &&
        batch.phase != BatchPhase::ReturnToSource && batch.phase != BatchPhase::ReturnFromDxf &&
        !IsActiveModel(batch.generic_model, batch.source_window))
    {
        FinishBatch("active model changed; models retained");
        return;
    }
    switch (batch.phase)
    {
    case BatchPhase::Create:
        CreateNextDrawing();
        break;
    case BatchPhase::Layout:
        LayoutCurrentDrawing();
        break;
    case BatchPhase::ExportDxf:
        ExportDxfDrawing();
        break;
    case BatchPhase::ReturnToSource:
        if (!IsActiveModel(batch.generic_model, batch.source_window))
        {
            if (++job.activation_attempts <= 3)
                ActivateForPhase(batch.source_window, BatchPhase::ReturnToSource);
            else FinishBatch("source window unavailable; models retained");
            break;
        }
        if (job.window_id >= 0)
        {
            ProMdl owner = nullptr;
            if (job.window_id == batch.source_window ||
                ProWindowMdlGet(job.window_id, &owner) != PRO_TK_NO_ERROR ||
                owner != reinterpret_cast<ProMdl>(job.drawing) ||
                ProWindowDelete(job.window_id) != PRO_TK_NO_ERROR)
            {
                FinishBatch("cannot close generated drawing window");
                break;
            }
        }
        ScheduleBatch(BatchPhase::EraseDrawing);
        break;
    case BatchPhase::EraseDrawing:
        if (job.drawing == nullptr)
        {
            ScheduleBatch(job.main_created ? BatchPhase::CreateDxf :
                BatchPhase::EraseFlat);
            break;
        }
        if (FindSessionModel(job.drawing_name, PRO_MDL_DRAWING) != reinterpret_cast<ProMdl>(job.drawing))
        {
            FinishBatch("drawing changed before cleanup");
            break;
        }
        if (!ScheduleBatch(BatchPhase::CreateDxf)) break;
        {
            const ProError err = ProMdlErase(reinterpret_cast<ProMdl>(job.drawing));
            Log(batch.log, "CLEANUP drawing=%S status=%d\n", job.drawing_name.c_str(), err);
            if (err != PRO_TK_NO_ERROR) batch.stopping = true;
        }
        break; // Yield immediately after ProMdlErase, including for a non-active drawing.
    case BatchPhase::CreateDxf:
        if (job.drawing != nullptr && !SessionModelAbsent(job.drawing_name, PRO_MDL_DRAWING))
        {
            FinishBatch("drawing still in session after erase");
            break;
        }
        job.drawing = nullptr;
        CreateDxfDrawing();
        break;
    case BatchPhase::ReturnFromDxf:
        if (!IsActiveModel(batch.generic_model, batch.source_window))
        {
            if (++job.activation_attempts <= 3)
                ActivateForPhase(batch.source_window, BatchPhase::ReturnFromDxf);
            else FinishBatch("source window unavailable after DXF export; models retained");
            break;
        }
        if (job.dxf_window_id >= 0)
        {
            ProMdl owner = nullptr;
            if (job.dxf_window_id == batch.source_window ||
                ProWindowMdlGet(job.dxf_window_id, &owner) != PRO_TK_NO_ERROR ||
                owner != reinterpret_cast<ProMdl>(job.dxf_drawing) ||
                ProWindowDelete(job.dxf_window_id) != PRO_TK_NO_ERROR)
            {
                FinishBatch("cannot close temporary DXF drawing window");
                break;
            }
            job.dxf_window_id = -1;
        }
        ScheduleBatch(BatchPhase::EraseDxf);
        break;
    case BatchPhase::EraseDxf:
        if (job.dxf_drawing == nullptr)
        {
            ScheduleBatch(BatchPhase::EraseFlat);
            break;
        }
        if (FindSessionModel(job.dxf_drawing_name, PRO_MDL_DRAWING) !=
            reinterpret_cast<ProMdl>(job.dxf_drawing))
        {
            FinishBatch("temporary DXF drawing changed before cleanup");
            break;
        }
        if (!ScheduleBatch(BatchPhase::EraseFlat)) break;
        {
            const ProError err = ProMdlErase(reinterpret_cast<ProMdl>(job.dxf_drawing));
            Log(batch.log, "CLEANUP dxf_drawing=%S status=%d\n",
                job.dxf_drawing_name.c_str(), err);
            if (err != PRO_TK_NO_ERROR) batch.stopping = true;
        }
        break;
    case BatchPhase::EraseFlat:
        if (job.dxf_drawing != nullptr &&
            !SessionModelAbsent(job.dxf_drawing_name, PRO_MDL_DRAWING))
        {
            FinishBatch("temporary DXF drawing still in session after erase");
            break;
        }
        job.dxf_drawing = nullptr;
        EraseOwnedInstance(job.flat_name, job.own_flat, BatchPhase::EraseInstance);
        break;
    case BatchPhase::EraseInstance:
        if (job.own_flat && !SessionModelAbsent(job.flat_name, batch.generic_type))
        {
            FinishBatch("flat instance still in use after erase");
            break;
        }
        EraseOwnedInstance(job.drawing_name, job.own_instance, BatchPhase::Advance);
        break;
    case BatchPhase::Advance:
        if (job.own_instance && !SessionModelAbsent(job.drawing_name, batch.generic_type))
        {
            FinishBatch("instance still in use after erase");
            break;
        }
        Log(batch.log, "ITEM_END instance=%S seconds=%.3f\n",
            job.drawing_name.c_str(), ElapsedSeconds(job.started));
        LogMemory(batch.log);
        ++batch.index;
        ScheduleBatch(BatchPhase::Create);
        break;
    }
}

void DrawingBatchAction(char*, char*, ProAppData)
{
    if (!g_batch) return;
    g_batch->callback_pending = false;
    if (g_batch->in_callback)
    {
        g_batch->stopping = true;
        return;
    }
    g_batch->in_callback = true;
    try { AdvanceBatch(); }
    catch (...)
    {
        // C++ exceptions must never cross the C callback boundary into Creo.
        FinishBatch("unexpected C++ exception; current models retained");
    }
    if (g_batch) g_batch->in_callback = false;
}

ProError CollectInstanceName(ProFaminstance* instance, ProError status, ProAppData data)
{
    if (status != PRO_TK_NO_ERROR) return status;
    if (instance == nullptr || data == nullptr) return PRO_TK_BAD_INPUTS;
    DrawingBatch& batch = *static_cast<DrawingBatch*>(data);
    try
    {
        if (EndsWithName(instance->name, batch.config.flat_suffix)) return PRO_TK_NO_ERROR;
        batch.names.emplace_back(instance->name);
        return PRO_TK_NO_ERROR;
    }
    catch (...) { return PRO_TK_GENERAL_ERROR; }
}

char kSelectionDialog[] = "panel_drawings_select";
char kInstanceList[] = "instances";
char kCreateButton[] = "create";
char kSelectionCount[] = "selection_count";
char kSelectionButtons[] = "selection_buttons";

struct InstanceSelection
{
    const std::vector<std::wstring>* candidates = nullptr;
    std::vector<std::string> ids;
    std::vector<char*> id_pointers;
    std::vector<std::wstring> selected;
    std::wstring count_prefix;
    FILE* log = nullptr;
    bool accepted = false;
    bool failed = false;
    bool closing = false;
    bool updating = false;
    bool refresh_pending = false;
};

// Callbacks consult this pointer instead of holding a borrowed stack address in
// native UI data. Clear it before destroying the dialog, including on exceptions.
InstanceSelection* g_active_selection = nullptr;

std::wstring SelectionText(const char* key, const wchar_t* fallback)
{
    ProLine text = {};
    ProCharLine message_name = {};
    strncpy_s(message_name, key, _TRUNCATE);
    if (ProMessageToBuffer(text, const_cast<wchar_t*>(kMessageFile), message_name) == PRO_TK_NO_ERROR)
        return text;
    return fallback;
}

void ShowErrorMessage(std::wstring title, std::wstring message, FILE* log)
{
    ProUIMessageButton* buttons = nullptr;
    const ProError alloc_err = ProArrayAlloc(1, sizeof(ProUIMessageButton), 1,
        reinterpret_cast<ProArray*>(&buttons));
    ToolkitArrayGuard button_guard(reinterpret_cast<ProArray>(buttons));
    if (alloc_err != PRO_TK_NO_ERROR || buttons == nullptr) return;
    buttons[0] = PRO_UI_MESSAGE_OK;
    ProUIMessageButton choice = PRO_UI_MESSAGE_OK;
    const ProError display_err = ProUIMessageDialogDisplay(PROUIMESSAGE_ERROR, title.data(),
        message.data(), buttons, PRO_UI_MESSAGE_OK, &choice);
    Log(log, "ERROR_NOTIFICATION status=%d\n", display_err);
}

void ShowSelectionError(ProError status, FILE* log)
{
    std::wstring message = SelectionText("PanelDrawingsSelectError",
        L"Cannot open the instance selector. See panel_drawings.log.");
    message += L"\nCode: " + std::to_wstring(status);
    ShowErrorMessage(SelectionText("PanelDrawingsSelectTitle", L"Select instances"), message, log);
}

void ShowStartupError(FILE* log, const char* operation, ProError status,
    const char* message_key, const wchar_t* fallback)
{
    Log(log, "STARTUP_ERROR operation=%s status=%d\n", operation, status);
    ShowErrorMessage(SelectionText("PanelDrawingsCreate", L"Create panel drawings"),
        SelectionText(message_key, fallback), log);
}

bool ChooseExportDirectory(
    const std::wstring& default_directory,
    std::wstring* selected_directory,
    FILE* log)
{
    if (selected_directory == nullptr || default_directory.size() >= PRO_PATH_SIZE)
        return false;

    ProName dialog_title = {};
    ProPath default_path = {};
    ProPath selected_path = {};
    CopyWide(dialog_title,
        SelectionText("PanelDrawingsPdfFolderTitle", L"Select PDF and DXF folder"));
    CopyWide(default_path, default_directory);
    const ProError err = ProDirectoryChoose(dialog_title, nullptr, nullptr,
        default_path, selected_path);
    if (err == PRO_TK_USER_ABORT)
    {
        Log(log, "PDF_DIRECTORY_CANCELLED\n");
        return false;
    }
    if (err != PRO_TK_NO_ERROR || selected_path[0] == L'\0')
    {
        Log(log, "PDF_DIRECTORY_ERROR status=%d\n", err);
        ProTKPrintf("Panel drawings: cannot select PDF/DXF output folder; see panel_drawings.log\n");
        return false;
    }
    *selected_directory = selected_path;
    Log(log, "PDF_DIRECTORY_SELECTED directory=%S\n", selected_path);
    return true;
}

bool SelectionUiCheck(ProError status, const char* operation, FILE* log)
{
    if (status == PRO_TK_NO_ERROR) return true;
    Log(log, "SELECTION_ERROR operation=%s status=%d\n", operation, status);
    ShowSelectionError(status, log);
    return false;
}

ProUIGridopts SelectionGrid(int row, int column, bool stretch_vertically)
{
    ProUIGridopts grid;
    PRO_UI_GRIDOPTS_DEFAULT(grid);
    grid.row = row;
    grid.column = column;
    grid.vert_resize = stretch_vertically ? PRO_B_TRUE : PRO_B_FALSE;
    grid.top_offset = 6;
    grid.bottom_offset = 6;
    grid.left_offset = 8;
    grid.right_offset = 8;
    return grid;
}

bool BuildInstanceDialog(FILE* log)
{
    // Build the grid and widgets directly. No resource file search or parsing is
    // required; resource-backed creation failed in the user's Creo 8 session.
    ProUIGridopts grid = SelectionGrid(0, 0, false);
    if (!SelectionUiCheck(ProUIDialogLabelAdd(kSelectionDialog, "instruction", &grid), "add instruction", log)) return false;
    grid = SelectionGrid(1, 0, true);
    if (!SelectionUiCheck(ProUIDialogListAdd(kSelectionDialog, kInstanceList, &grid), "add instance list", log)) return false;
    grid = SelectionGrid(2, 0, false);
    if (!SelectionUiCheck(ProUIDialogLabelAdd(kSelectionDialog, kSelectionCount, &grid), "add selection count", log)) return false;
    grid = SelectionGrid(3, 0, false);
    if (!SelectionUiCheck(ProUIDialogLayoutAdd(kSelectionDialog, kSelectionButtons, &grid), "add buttons layout", log)) return false;
    int column = 0;
    for (const char* name : {"select_all", "select_none", "create", "cancel"})
    {
        grid = SelectionGrid(0, column++, false);
        if (!SelectionUiCheck(ProUILayoutPushbuttonAdd(kSelectionDialog, kSelectionButtons,
                const_cast<char*>(name), &grid), name, log)) return false;
    }
    return SelectionUiCheck(ProUIListMincolumnsSet(kSelectionDialog, kInstanceList, 42), "list width", log) &&
        SelectionUiCheck(ProUIListMinrowsSet(kSelectionDialog, kInstanceList, 6), "list minimum rows", log) &&
        SelectionUiCheck(ProUIListVisiblerowsSet(kSelectionDialog, kInstanceList, 12), "list visible rows", log);
}

ProError ReadInstanceSelection(InstanceSelection& state)
{
    state.selected.clear();
    // A check-list's checked state is separate from row highlighting/selection.
    // Read the checkboxes, keeping family-table order regardless of click order.
    for (size_t i = 0; i < state.id_pointers.size(); ++i)
    {
        ProUIMixedState checked = PROUI_UNSET;
        const ProError err = ProUIListStateGet(kSelectionDialog, kInstanceList, state.id_pointers[i], &checked);
        if (err != PRO_TK_NO_ERROR) return err;
        if (checked == PROUI_SET) state.selected.push_back((*state.candidates)[i]);
        else if (checked != PROUI_UNSET) return PRO_TK_GENERAL_ERROR;
    }
    return PRO_TK_NO_ERROR;
}

ProError SetAllInstanceChecks(InstanceSelection& state, ProUIMixedState value)
{
    for (char* id : state.id_pointers)
    {
        const ProError err = ProUIListStateSet(kSelectionDialog, kInstanceList, id, value);
        if (err != PRO_TK_NO_ERROR) return err;
    }
    return PRO_TK_NO_ERROR;
}

ProError UpdateSelectionDisplay(InstanceSelection& state)
{
    const ProError err = ReadInstanceSelection(state);
    if (err != PRO_TK_NO_ERROR) return err;
    std::wstring count = state.count_prefix + L" " + std::to_wstring(state.selected.size()) +
        L" / " + std::to_wstring(state.candidates->size());
    const ProError label_err = ProUILabelTextSet(kSelectionDialog, kSelectionCount, count.data());
    if (label_err != PRO_TK_NO_ERROR) return label_err;
    return state.selected.empty() ? ProUIPushbuttonDisable(kSelectionDialog, kCreateButton) :
        ProUIPushbuttonEnable(kSelectionDialog, kCreateButton);
}

void ExitInstanceSelection(bool accept);

void RefreshInstanceSelection(char*, char*, ProAppData)
{
    if (g_active_selection == nullptr) return;
    InstanceSelection& state = *g_active_selection;
    state.refresh_pending = false;
    if (state.closing || state.updating) return;
    try
    {
        const ProError err = UpdateSelectionDisplay(state);
        if (err != PRO_TK_NO_ERROR)
        {
            state.failed = true;
            Log(state.log, "SELECTION_ERROR deferred refresh status=%d\n", err);
            ExitInstanceSelection(false);
        }
    }
    catch (...)
    {
        state.failed = true;
        Log(state.log, "SELECTION_ERROR deferred refresh C++ exception\n");
        ExitInstanceSelection(false);
    }
}

void InstanceSelectionChanged(char*, char*, ProAppData)
{
    if (g_active_selection == nullptr) return;
    InstanceSelection& state = *g_active_selection;
    if (state.closing || state.updating || state.refresh_pending) return;
    // Creo 8 invokes the list select callback before the new check state is
    // observable through ProUIListStateGet. Read it after returning to the UI
    // event loop so the counter and Create button reflect the user's click.
    const ProError err = ProUIDialogAppActionSet(kSelectionDialog,
        RefreshInstanceSelection, nullptr);
    if (err == PRO_TK_NO_ERROR)
    {
        state.refresh_pending = true;
        return;
    }
    state.failed = true;
    Log(state.log, "SELECTION_ERROR schedule deferred refresh status=%d\n", err);
    ExitInstanceSelection(false);
}

void ExitInstanceSelection(bool accept)
{
    if (g_active_selection == nullptr || g_active_selection->closing) return;
    InstanceSelection& state = *g_active_selection;
    state.closing = true; // ProUIDialogExit can also invoke the close callback.
    const ProError err = ProUIDialogExit(kSelectionDialog, accept ? 1 : 0);
    state.accepted = accept && err == PRO_TK_NO_ERROR && !state.failed;
    if (err != PRO_TK_NO_ERROR)
    {
        state.closing = false;
        state.failed = true;
        Log(state.log, "SELECTION_ERROR exit status=%d\n", err);
    }
}

void CancelInstanceSelection(char*, char*, ProAppData)
{
    ExitInstanceSelection(false);
}

void InstanceSelectionAction(char*, char* component, ProAppData)
{
    if (g_active_selection == nullptr || component == nullptr) return;
    InstanceSelection& state = *g_active_selection;
    if (state.closing || state.updating) return;
    state.updating = true;
    try
    {
        ProError err = PRO_TK_NO_ERROR;
        if (std::strcmp(component, "select_all") == 0)
            err = SetAllInstanceChecks(state, PROUI_SET);
        else if (std::strcmp(component, "select_none") == 0)
            err = SetAllInstanceChecks(state, PROUI_UNSET);
        if (err == PRO_TK_NO_ERROR) err = UpdateSelectionDisplay(state);
        if (err != PRO_TK_NO_ERROR)
        {
            state.failed = true;
            Log(state.log, "SELECTION_ERROR component=%s status=%d\n", component, err);
            ExitInstanceSelection(false);
        }
        else if (std::strcmp(component, kCreateButton) == 0 && !state.selected.empty())
            ExitInstanceSelection(true);
    }
    catch (...)
    {
        state.failed = true;
        Log(state.log, "SELECTION_ERROR C++ exception\n");
        ExitInstanceSelection(false);
    }
    state.updating = false;
}

bool ChooseInstances(const std::vector<std::wstring>& candidates, std::vector<std::wstring>* chosen, FILE* log)
{
    if (candidates.empty() || candidates.size() > INT_MAX || chosen == nullptr) return false;
    InstanceSelection state;
    state.candidates = &candidates;
    state.log = log;
    state.count_prefix = SelectionText("PanelDrawingsSelected", L"Selected:");
    state.ids.reserve(candidates.size());
    state.id_pointers.reserve(candidates.size());
    std::vector<wchar_t*> labels;
    labels.reserve(candidates.size());
    for (size_t i = 0; i < candidates.size(); ++i)
    {
        state.ids.push_back("instance_" + std::to_string(i));
        labels.push_back(const_cast<wchar_t*>(candidates[i].c_str()));
    }
    for (std::string& id : state.ids) state.id_pointers.push_back(id.data());

    const ProError create_err = ProUIDialogCreate(kSelectionDialog, nullptr);
    if (create_err != PRO_TK_NO_ERROR)
    {
        Log(log, "SELECTION_ERROR create dialog status=%d\n", create_err);
        ShowSelectionError(create_err, log);
        return false;
    }
    struct DialogScope
    {
        bool created = true;
        ~DialogScope()
        {
            g_active_selection = nullptr;
            if (created) ProUIDialogDestroy(kSelectionDialog);
        }
    } dialog_scope;
    g_active_selection = &state;
    const auto check = [log](ProError err, const char* operation) {
        return SelectionUiCheck(err, operation, log);
    };
    if (!BuildInstanceDialog(log)) return false;
    std::wstring title = SelectionText("PanelDrawingsSelectTitle", L"Select instances");
    std::wstring hint = SelectionText("PanelDrawingsSelectHint", L"Check the instances to draw. Matching flat models are included automatically.");
    if (!check(ProUIDialogTitleSet(kSelectionDialog, title.data()), "set title") ||
        !check(ProUILabelTextSet(kSelectionDialog, "instruction", hint.data()), "set instruction") ||
        !check(ProUIDialogDialogstyleSet(kSelectionDialog, PROUIDIALOGSTYLE_APPLICATION_MODAL), "set modality") ||
        !check(ProUIListListtypeSet(kSelectionDialog, kInstanceList, PROUILISTTYPE_CHECk), "set check list type") ||
        !check(ProUIListSelectionpolicySet(kSelectionDialog, kInstanceList, PROUISELPOLICY_MULTIPLE), "set selection policy") ||
        !check(ProUIListNamesSet(kSelectionDialog, kInstanceList, static_cast<int>(candidates.size()), state.id_pointers.data()), "set names") ||
        !check(ProUIListLabelsSet(kSelectionDialog, kInstanceList, static_cast<int>(candidates.size()), labels.data()), "set labels") ||
        !check(SetAllInstanceChecks(state, PROUI_UNSET), "clear checks")) return false;

    struct Button { const char* name; const char* key; const wchar_t* fallback; };
    for (const Button& button : {
        Button{"select_all", "PanelDrawingsSelectAll", L"Select all"},
        Button{"select_none", "PanelDrawingsSelectNone", L"Clear selection"},
        Button{"create", "PanelDrawingsStartSelected", L"Create drawings"},
        Button{"cancel", "PanelDrawingsCancel", L"Cancel"}})
    {
        std::wstring label = SelectionText(button.key, button.fallback);
        if (!check(ProUIPushbuttonTextSet(kSelectionDialog, const_cast<char*>(button.name), label.data()), "set button label") ||
            !check(ProUIPushbuttonActivateActionSet(kSelectionDialog, const_cast<char*>(button.name),
                std::strcmp(button.name, "cancel") == 0 ? CancelInstanceSelection : InstanceSelectionAction, nullptr), "set button callback")) return false;
    }
    if (!check(ProUIListSelectActionSet(kSelectionDialog, kInstanceList, InstanceSelectionChanged, nullptr), "set list callback") ||
        !check(ProUIListActivateActionSet(kSelectionDialog, kInstanceList, InstanceSelectionChanged, nullptr), "set list activation callback") ||
        !check(ProUIDialogCloseActionSet(kSelectionDialog, CancelInstanceSelection, nullptr), "set close callback") ||
        !check(ProUIDialogDefaultbuttonSet(kSelectionDialog, kCreateButton), "set default button") ||
        !check(UpdateSelectionDisplay(state), "initialize checked count")) return false;

    Log(log, "SELECTION_OPEN ui=programmatic_checklist_v2 available=%zu\n", candidates.size());
    int choice = 0;
    const ProError activate_err = ProUIDialogActivate(kSelectionDialog, &choice);
    g_active_selection = nullptr;
    const ProError destroy_err = ProUIDialogDestroy(kSelectionDialog);
    dialog_scope.created = false;
    if (state.failed) ShowSelectionError(PRO_TK_GENERAL_ERROR, log);
    if (!check(activate_err, "activate dialog") || !check(destroy_err, "destroy dialog") || choice != 1 || !state.accepted || state.failed || state.selected.empty())
    {
        Log(log, "SELECTION_CANCELLED\n");
        return false;
    }
    *chosen = std::move(state.selected);
    Log(log, "SELECTION_CONFIRMED selected=%zu available=%zu\n", chosen->size(), candidates.size());
    return true;
}

int RunPanelDrawings(uiCmdCmdId, uiCmdValue*, void*)
{
    if (g_batch || g_command_running) return 0;
    struct CommandScope
    {
        CommandScope() { g_command_running = true; }
        ~CommandScope() { g_command_running = false; }
    } command_scope;
    try
    {
        auto batch = std::make_unique<DrawingBatch>();
        batch->log = OpenLog();
        if (batch->log == nullptr)
        {
            ShowStartupError(nullptr, "open_log", PRO_TK_CANT_WRITE,
                "PanelDrawingsLogError", L"Cannot write panel_drawings.log. Check write access to the plugin folder.");
            return 0;
        }
        if (!LoadConfig(&batch->config, batch->log))
        {
            ShowStartupError(batch->log, "read_config", PRO_TK_BAD_INPUTS,
                "PanelDrawingsConfigError", L"Check the template names in config/panel_drawings.cfg.");
            return 0;
        }
        ProPath directory = {};
        ProFamtable table = {};
        ProError status = ProMdlCurrentGet(&batch->generic_model);
        if (status != PRO_TK_NO_ERROR || batch->generic_model == nullptr)
        {
            ShowStartupError(batch->log, "current_model", status != PRO_TK_NO_ERROR ? status : PRO_TK_E_NOT_FOUND,
                "PanelDrawingsNeedModel", L"Activate the generic part or assembly with a family table, then run this command from its model window.");
            return 0;
        }
        status = ProMdlTypeGet(batch->generic_model, &batch->generic_type);
        if (status != PRO_TK_NO_ERROR ||
            (batch->generic_type != PRO_MDL_PART && batch->generic_type != PRO_MDL_ASSEMBLY))
        {
            ShowStartupError(batch->log, "model_type", status != PRO_TK_NO_ERROR ? status : PRO_TK_INVALID_TYPE,
                "PanelDrawingsNeedModel", L"Activate the generic part or assembly with a family table, then run this command from its model window.");
            return 0;
        }
        auto check = [&](ProError err, const char* operation, const char* key, const wchar_t* fallback)
        {
            if (err == PRO_TK_NO_ERROR) return true;
            ShowStartupError(batch->log, operation, err, key, fallback);
            return false;
        };
        if (!check(ProMdlWindowGet(batch->generic_model, &batch->source_window), "model_window",
                "PanelDrawingsNeedModel", L"Activate the generic part or assembly with a family table, then run this command from its model window.") ||
            !check(ProDirectoryCurrentGet(directory), "working_directory",
                "PanelDrawingsDirectoryError", L"Cannot read the working directory. Select the folder with the model and drawing template in Creo.") ||
            !check(ProFamtableInit(batch->generic_model, &table), "family_init",
                "PanelDrawingsNeedFamily", L"Open the generic model with a nonempty family table. The active model has no available family table.") ||
            !check(ProFamtableCheck(&table), "family_check",
                "PanelDrawingsNeedFamily", L"Open the generic model with a nonempty family table. The active model has no available family table.")) return 0;
        batch->generic_name = ModelName(batch->generic_model);
        batch->working_directory = directory;
        Log(batch->log, "STARTUP_MODEL name=%S type=%d directory=%S\n",
            batch->generic_name.c_str(), batch->generic_type, directory);
        const ProError err = ProFamtableInstanceVisit(&table, CollectInstanceName, nullptr, batch.get());
        if (err != PRO_TK_NO_ERROR || batch->generic_name.empty())
        {
            ShowStartupError(batch->log, "collect_instances", err != PRO_TK_NO_ERROR ? err : PRO_TK_INVALID_NAME,
                "PanelDrawingsFamilyReadError", L"Cannot read the family table. See panel_drawings.log.");
            return 0;
        }
        Log(batch->log, "INSTANCE_CANDIDATES count=%zu flat_suffix=%S classification=name_suffix\n",
            batch->names.size(), batch->config.flat_suffix.c_str());
        if (batch->names.empty())
        {
            ShowStartupError(batch->log, "no_instances", PRO_TK_EMPTY,
                "PanelDrawingsNoInstances", L"No main instances were found. Check the family table and FLAT_SUFFIX in config/panel_drawings.cfg.");
            return 0;
        }
        std::vector<std::wstring> chosen;
        if (!ChooseInstances(batch->names, &chosen, batch->log)) return 0;
        batch->names = std::move(chosen);
        if (!ChooseExportDirectory(batch->working_directory, &batch->export_directory,
                batch->log)) return 0;
        if (!ConfigurePdfExport(batch.get()))
        {
            ProTKPrintf("Panel drawings: cannot initialize PDF export; see panel_drawings.log\n");
            return 0;
        }
        batch->started = Clock::now(); // Exclude time spent choosing instances.
        Log(batch->log, "\nBATCH_BEGIN algorithm=%s generic=%S count=%zu directory=%S export_directory=%S\n",
            kLayoutVersion, batch->generic_name.c_str(), batch->names.size(), directory,
            batch->export_directory.c_str());
        LogMemory(batch->log);
        g_batch = std::move(batch);
        ScheduleBatch(BatchPhase::Create);
    }
    catch (...)
    {
        if (g_batch) FinishBatch("cannot start batch");
        else ProTKPrintf("Panel drawings: cannot start batch\n");
    }
    return 0;
}

uiCmdAccessState AccessAvailable(uiCmdAccessMode)
{
    return g_batch || g_command_running ? ACCESS_UNAVAILABLE : ACCESS_AVAILABLE;
}
}

static int InitializePlugin(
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

    ProPath text_path = {};
    if (ProToolkitApplTextPathGet(text_path) != PRO_TK_NO_ERROR || text_path[0] == L'\0')
    {
        if (errbuf != nullptr) wcsncpy_s(errbuf, 80, L"panel_drawings: invalid TEXT_DIR", _TRUNCATE);
        return -1;
    }
    g_application_path = text_path;
    FILE* log = OpenLog();
    Log(log, "\n--- panel drawings initialize ---\n");
    Log(log, "layout_algorithm=%s\n", kLayoutVersion);
    Log(log, "instance_selection=programmatic_checklist_v2\n");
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
        RunPanelDrawings,
        uiProe2ndImmediate,
        AccessAvailable,
        PRO_B_TRUE,
        PRO_B_TRUE,
        &command_id);

    if (status == PRO_TK_E_FOUND)
    {
        Log(log, "ProCmdActionAdd status=%d command already registered\n", status);
        status = ProCmdCmdIdFind("PanelDrawingsCreate", &command_id);
        Log(log, "ProCmdCmdIdFind status=%d command_id=%p\n", status, command_id);
    }

    if (status == PRO_TK_NO_ERROR && command_id != nullptr)
    {
        Log(log, "ProCmdActionAdd status=%d command_id=%p\n", status, command_id);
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

#ifndef PANEL_DRAWINGS_NATIVE_PROBE
extern "C" __declspec(dllexport) int user_initialize(
    int argc, char* argv[], char* version, char* build, wchar_t errbuf[80])
{
    try { return InitializePlugin(argc, argv, version, build, errbuf); }
    catch (...)
    {
        if (errbuf != nullptr) wcsncpy_s(errbuf, 80, L"panel_drawings: initialization exception", _TRUNCATE);
        return -1;
    }
}

extern "C" __declspec(dllexport) void user_terminate()
{
    FILE* log = OpenLog();
    if (g_batch && g_batch->callback_pending)
    {
        const ProError remove_err = ProUIDialogAppActionRemove(
            nullptr,
            DrawingBatchAction,
            nullptr);
        Log(log, "deferred layout callback remove status=%d\n", remove_err);
    }
    // Do not erase models on unload: an unsaved drawing may need recovery.
    g_batch.reset();
    Log(log, "--- panel drawings terminate ---\n");
    if (log != nullptr)
    {
        fclose(log);
    }
}
#endif
