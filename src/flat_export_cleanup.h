#pragma once
#include <ProAnnotation.h>
#include <ProArray.h>
#include <ProDrawing.h>
#include <ProDtlnote.h>
#include <ProDtlsyminst.h>
#include <ProSolid.h>
#include <cstdio>
#include <vector>

namespace flat_export_cleanup
{
struct Array
{
    ProArray value = nullptr;
    ~Array() { if (value) ProArrayFree(&value); }
};

inline ProError CollectDimension(ProDimension* dimension, ProError status, ProAppData data)
{
    if (status != PRO_TK_NO_ERROR) return status;
    static_cast<std::vector<ProDimension>*>(data)->push_back(*dimension);
    return PRO_TK_NO_ERROR;
}

inline ProError Check(ProError status, const char* operation, FILE* log)
{
    if (status != PRO_TK_NO_ERROR && log)
        fprintf(log, "DXF_CLEANUP_ERROR operation=%s status=%d\n", operation, status);
    return status;
}

// Only call on the active, disposable flat-pattern drawing. These operations
// change its display database, so annotations stay hidden after regeneration.
// Neither model annotations nor the normal DRW/PDF drawing are deleted/edited.
inline ProError Clean(ProDrawing drawing, int sheet, FILE* log)
{
    int notes_removed = 0, symbols_removed = 0, dimensions_removed = 0;
    Array notes;
    ProError err = ProDrawingDtlnotesCollect(drawing, nullptr, sheet,
        reinterpret_cast<ProDtlnote**>(&notes.value));
    if (err != PRO_TK_E_NOT_FOUND)
    {
        if (err != PRO_TK_NO_ERROR) return Check(err, "collect_notes", log);
        int count = 0;
        err = ProArraySizeGet(notes.value, &count);
        if (err != PRO_TK_NO_ERROR) return Check(err, "count_notes", log);
        auto items = static_cast<ProDtlnote*>(notes.value);
        for (int i = 0; i < count; ++i)
        {
            ProDtlnotedata data = nullptr;
            err = ProDtlnoteDataGet(&items[i], nullptr, PRODISPMODE_SYMBOLIC, &data);
            ProBoolean displayed = PRO_B_FALSE;
            if (err == PRO_TK_NO_ERROR) err = ProDtlnotedataIsDisplayed(data, &displayed);
            if (data) ProDtlnotedataFree(data);
            if (err != PRO_TK_NO_ERROR) return Check(err, "read_note", log);
            if (displayed != PRO_B_TRUE) continue;
            // ProDtlnoteErase is temporary and would reappear at regeneration.
            err = ProDtlnoteRemove(&items[i]);
            if (err != PRO_TK_NO_ERROR) return Check(err, "remove_note", log);
            ++notes_removed;
        }
    }

    Array symbols;
    err = ProDrawingDtlsyminstsCollect(drawing, sheet,
        reinterpret_cast<ProDtlsyminst**>(&symbols.value));
    if (err != PRO_TK_E_NOT_FOUND)
    {
        if (err != PRO_TK_NO_ERROR) return Check(err, "collect_symbols", log);
        int count = 0;
        err = ProArraySizeGet(symbols.value, &count);
        if (err != PRO_TK_NO_ERROR) return Check(err, "count_symbols", log);
        auto items = static_cast<ProDtlsyminst*>(symbols.value);
        for (int i = 0; i < count; ++i)
        {
            ProBoolean shown = PRO_B_FALSE;
            err = ProAnnotationIsShown(&items[i], drawing, &shown);
            if (err != PRO_TK_NO_ERROR) return Check(err, "read_symbol", log);
            if (shown != PRO_B_TRUE) continue;
            err = ProDtlsyminstRemove(&items[i]);
            if (err != PRO_TK_NO_ERROR) return Check(err, "remove_symbol", log);
            ++symbols_removed;
        }
    }

    // Drawing dimensions and shown model dimensions have different owners.
    // Gather first, then change display state outside the visit callbacks.
    std::vector<ProDimension> dimensions;
    for (ProType type : {PRO_DIMENSION, PRO_REF_DIMENSION})
    {
        err = ProDrawingDimensionVisit(drawing, type, CollectDimension, nullptr, &dimensions);
        if (err != PRO_TK_NO_ERROR && err != PRO_TK_E_NOT_FOUND)
            return Check(err, "collect_drawing_dimensions", log);
    }
    Array solids;
    err = ProDrawingSolidsCollect(drawing, reinterpret_cast<ProSolid**>(&solids.value));
    if (err != PRO_TK_E_NOT_FOUND)
    {
        if (err != PRO_TK_NO_ERROR) return Check(err, "collect_solids", log);
        int count = 0;
        err = ProArraySizeGet(solids.value, &count);
        if (err != PRO_TK_NO_ERROR) return Check(err, "count_solids", log);
        auto items = static_cast<ProSolid*>(solids.value);
        for (int i = 0; i < count; ++i)
            for (ProBoolean reference : {PRO_B_FALSE, PRO_B_TRUE})
            {
                err = ProSolidDimensionVisit(items[i], reference, CollectDimension, nullptr, &dimensions);
                if (err != PRO_TK_NO_ERROR && err != PRO_TK_E_NOT_FOUND)
                    return Check(err, "collect_model_dimensions", log);
            }
    }
    for (auto& dimension : dimensions)
    {
        ProBoolean shown = PRO_B_FALSE;
        err = ProAnnotationIsShown(&dimension, drawing, &shown);
        if (err != PRO_TK_NO_ERROR) return Check(err, "read_dimension", log);
        if (shown != PRO_B_TRUE) continue;
        err = ProDrawingAnnotationErase(drawing, &dimension);
        if (err != PRO_TK_NO_ERROR && err != PRO_TK_NO_CHANGE)
            return Check(err, "erase_dimension", log);
        ++dimensions_removed;
    }
    if (log) fprintf(log, "DXF_CLEANUP sheet=%d notes=%d symbols=%d dimensions=%d\n",
        sheet, notes_removed, symbols_removed, dimensions_removed);
    return PRO_TK_NO_ERROR;
}
}
