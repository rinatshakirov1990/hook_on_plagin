#pragma once
#include <ProDrawing.h>
#include <ProDrawingView.h>
#include <ProDtlnote.h>
#include <ProArray.h>
#include <ProMdlUnits.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace drawing_annotations
{
// GOST frame: 20 mm binding margin, 5 mm other edges. Keep 2 mm clearance
// and reserve the top 20 mm for the inverted drawing designation.
struct Margins { double left = 22, right = 7, bottom = 7, top = 20; };
struct Box
{
    double low[2] = { INFINITY, INFINITY };
    double high[2] = { -INFINITY, -INFINITY };
    bool Add(double x, double y)
    {
        if (!std::isfinite(x) || !std::isfinite(y)) return false;
        low[0] = std::min(low[0], x); high[0] = std::max(high[0], x);
        low[1] = std::min(low[1], y); high[1] = std::max(high[1], y);
        return true;
    }
};
struct Array
{
    ProArray value = nullptr;
    ~Array() { if (value) ProArrayFree(&value); }
};
struct NoteData
{
    ProDtlnotedata value = nullptr;
    ~NoteData() { if (value) ProDtlnotedataFree(value); }
};
struct Attachment
{
    ProDtlattach value = nullptr;
    ~Attachment() { if (value) ProDtlattachFree(value); }
};

// Matrix returned by SheetTrfGet maps logical screen coordinates to sheet units.
struct Sheet
{
    ProMatrix transform = {};
    double mm_per_unit = 1;
    Box allowed;
    bool AddPoint(Box& box, const ProVector p) const
    {
        return box.Add((p[0]*transform[0][0] + p[1]*transform[1][0] + transform[3][0])*mm_per_unit,
            (p[0]*transform[0][1] + p[1]*transform[1][1] + transform[3][1])*mm_per_unit);
    }
    bool ScreenDelta(const double mm[2], ProVector delta) const
    {
        const double a=transform[0][0], b=transform[1][0], c=transform[0][1], d=transform[1][1];
        const double det=a*d-b*c;
        if (!std::isfinite(det) || std::abs(det)<1e-12) return false;
        delta[0]=(d*mm[0]-b*mm[1])/(det*mm_per_unit);
        delta[1]=(a*mm[1]-c*mm[0])/(det*mm_per_unit);
        delta[2]=0;
        return std::isfinite(delta[0]) && std::isfinite(delta[1]);
    }
};

inline bool ReadSheet(ProDrawing drawing, int number, const Margins& margins, Sheet& sheet)
{
    ProPlotPaperSize paper; double width=0, height=0; ProName size = {}, mm_name = L"mm";
    ProUnititem units = {}, mm = {}; ProUnitConversion conversion = {};
    if (ProDrawingSheetSizeGet(drawing, number, &paper, &width, &height) != PRO_TK_NO_ERROR ||
        ProDrawingSheetTrfGet(drawing, number, size, sheet.transform) != PRO_TK_NO_ERROR ||
        ProDrawingSheetUnitsGet(drawing, number, &units) != PRO_TK_NO_ERROR ||
        ProUnitInit(reinterpret_cast<ProMdl>(drawing), mm_name, &mm) != PRO_TK_NO_ERROR ||
        ProUnitConversionCalculate(&units, &mm, &conversion) != PRO_TK_NO_ERROR) return false;
    sheet.mm_per_unit = conversion.scale;
    if (!std::isfinite(conversion.scale) || conversion.scale <= 0 ||
        !std::isfinite(width) || !std::isfinite(height)) return false;
    for (const auto& row : sheet.transform)
        for (double value : row) if (!std::isfinite(value)) return false;
    sheet.allowed.low[0]=margins.left; sheet.allowed.low[1]=margins.bottom;
    sheet.allowed.high[0]=width*conversion.scale-margins.right;
    sheet.allowed.high[1]=height*conversion.scale-margins.top;
    return sheet.allowed.high[0]>sheet.allowed.low[0] && sheet.allowed.high[1]>sheet.allowed.low[1];
}

inline bool Translation(const Box& box, const Box& allowed, double delta[2])
{
    for (int axis=0; axis<2; ++axis)
    {
        if (!std::isfinite(box.low[axis]) || !std::isfinite(box.high[axis]) ||
            box.high[axis]-box.low[axis] > allowed.high[axis]-allowed.low[axis]) return false;
        delta[axis]=std::clamp(0.0, allowed.low[axis]-box.low[axis], allowed.high[axis]-box.high[axis]);
    }
    return true;
}

inline bool Envelope(ProDtlnote& note, ProDtlnotedata data, const Sheet& sheet, Box& box, bool& visible_text)
{
    Array lines;
    ProError err=ProDtlnotedataLinesCollect(data, reinterpret_cast<ProDtlnoteline**>(&lines.value));
    if (err==PRO_TK_E_NOT_FOUND) return true;
    int count=0;
    if (err!=PRO_TK_NO_ERROR || ProArraySizeGet(lines.value,&count)!=PRO_TK_NO_ERROR) return false;
    for(int line=0;line<count;++line)
    {
        ProVector points[4]={};
        err=ProDtlnoteLineEnvelopeGet(&note,line,points);
        if(err==PRO_TK_EMPTY) continue;
        if(err!=PRO_TK_NO_ERROR) return false;
        visible_text=true;
        for(auto& point:points) if(!sheet.AddPoint(box,point)) return false;
    }
    return true;
}

// Only notes attached to actual model views: this includes detail callouts and
// view labels. Background/format/table notes and off-sheet drafting notes are
// deliberately excluded. Built-in detail callouts cannot be modified using
// ProDtlnoteModify in Creo 8. Read them, then translate their owning view.
inline bool MeasureNotes(ProDrawing drawing, int number, const std::vector<int>& view_ids,
    const Sheet& sheet, Box& box)
{
    Array notes;
    ProError err=ProDrawingDtlnotesCollect(drawing,nullptr,number,reinterpret_cast<ProDtlnote**>(&notes.value));
    if(err==PRO_TK_E_NOT_FOUND) return true;
    int count=0;
    if(err!=PRO_TK_NO_ERROR || ProArraySizeGet(notes.value,&count)!=PRO_TK_NO_ERROR) return false;
    if(count==0) return true;
    for(int i=0;i<count;++i)
    {
        ProDtlnote& note=reinterpret_cast<ProDtlnote*>(notes.value)[i];
            NoteData data; Attachment attachment;
            if(ProDtlnoteDataGet(&note,nullptr,PRODISPMODE_SYMBOLIC,&data.value)!=PRO_TK_NO_ERROR) return false;
            ProBoolean displayed=PRO_B_FALSE;
            if(ProDtlnotedataIsDisplayed(data.value,&displayed)!=PRO_TK_NO_ERROR) return false;
            if(!displayed) continue;
            if(ProDtlnotedataAttachmentGet(data.value,&attachment.value)!=PRO_TK_NO_ERROR) return false;
            ProDtlattachType type; ProView view=nullptr; ProVector position={}; ProSelection reference=nullptr;
            if(ProDtlattachGet(attachment.value,&type,&view,position,&reference)!=PRO_TK_NO_ERROR) return false;
            int view_id=0;
            if(!view || ProDrawingViewIdGet(drawing,view,&view_id)!=PRO_TK_NO_ERROR ||
                std::find(view_ids.begin(),view_ids.end(),view_id)==view_ids.end()) continue;
            bool visible_text=false;
            if(!Envelope(note,data.value,sheet,box,visible_text)) return false;
            if(!visible_text) continue;
            // Include the shelf origin as well as every corner of rotated text.
            if((type==PRO_DTLATTACHTYPE_FREE || type==PRO_DTLATTACHTYPE_OFFSET) && !sheet.AddPoint(box,position)) return false;
    }
    return true;
}

struct ViewPosition
{
    ProView view=nullptr;
    int id=0, parent_id=0, depth=0;
    ProViewType type=PRO_VIEW_GENERAL;
    double center[2]={};
    ProVector delta={};
    ProPoint3d outline[2]={};
};
inline bool Fit(ProDrawing drawing, int number, const std::vector<int>& view_ids, FILE* log,
    const Margins& margins = {})
{
    if(view_ids.empty()) return true;
    Sheet sheet;
    if(!ReadSheet(drawing,number,margins,sheet)) return false;
    // One correction and one independent measurement. Never export a known overflow.
    for(int pass=0;pass<2;++pass)
    {
        Box box; std::vector<ViewPosition> views;
        bool needs_move=false;
        for(int id:view_ids)
        {
            ViewPosition item; item.id=id;
            auto& outline=item.outline;
            if(ProDrawingViewInit(drawing,id,&item.view)!=PRO_TK_NO_ERROR ||
                ProDrawingViewOutlineGet(drawing,item.view,outline)!=PRO_TK_NO_ERROR ||
                !sheet.AddPoint(box,outline[0]) || !sheet.AddPoint(box,outline[1])) return false;
            if(ProDrawingViewTypeGet(drawing,item.view,&item.type)!=PRO_TK_NO_ERROR) return false;
            for(int axis=0;axis<2;++axis) item.center[axis]=(outline[0][axis]+outline[1][axis])/2;
            ProView parent=item.view;
            for(;;)
            {
                ProView next=nullptr;
                ProError err=ProDrawingViewParentGet(drawing,parent,&next);
                if(err==PRO_TK_E_NOT_FOUND) break;
                if(err!=PRO_TK_NO_ERROR || !next || next==parent || ++item.depth>32) return false;
                if(item.depth==1 && ProDrawingViewIdGet(drawing,next,&item.parent_id)!=PRO_TK_NO_ERROR) return false;
                parent=next;
            }
            Box annotated;
            if(!sheet.AddPoint(annotated,outline[0]) || !sheet.AddPoint(annotated,outline[1]) ||
                !MeasureNotes(drawing,number,{id},sheet,annotated)) return false;
            double mm[2]={};
            if(!Translation(annotated,sheet.allowed,mm) || !sheet.ScreenDelta(mm,item.delta)) {
                if(log) fprintf(log,"ANNOTATION_ERROR sheet=%d view=%d reason=view_and_notes_do_not_fit\n",number,id);
                return false;
            }
            needs_move=needs_move || std::abs(mm[0])>=0.01 || std::abs(mm[1])>=0.01;
            box.Add(annotated.low[0],annotated.low[1]);box.Add(annotated.high[0],annotated.high[1]);
            views.push_back(item);
        }
        // A correction must not introduce a collision between model views.
        for(size_t i=0;i<views.size();++i) for(size_t j=0;j<i;++j) {
            const auto& a=views[i].outline;const auto& b=views[j].outline;
            if(a[0][0]<b[1][0]-.1 && a[1][0]>b[0][0]+.1 &&
                a[0][1]<b[1][1]-.1 && a[1][1]>b[0][1]+.1) return false;
        }
        if(!needs_move) {
            if(log) fprintf(log,"ANNOTATION_CHECK sheet=%d result=PASS box_mm=(%.3f,%.3f)-(%.3f,%.3f)\n",
                number,box.low[0],box.low[1],box.high[0],box.high[1]);
            return true;
        }
        if(pass!=0) return false;
        std::stable_sort(views.begin(),views.end(),[](const ViewPosition& a,const ViewPosition& b){return a.depth<b.depth;});
        for(auto& item:views)
        {
            // Keep projection alignment; other descendants return to their
            // original positions unless their own annotations need correction.
            if(item.type==PRO_VIEW_PROJECTION || item.type==PRO_VIEW_AUXILIARY)
                for(const auto& parent:views) if(parent.id==item.parent_id)
                    for(int axis=0;axis<2;++axis)
                        if(std::abs(item.center[axis]-parent.center[axis])<.1) item.delta[axis]=parent.delta[axis];
            ProPoint3d now[2]={}; ProVector move={};
            if(ProDrawingViewOutlineGet(drawing,item.view,now)!=PRO_TK_NO_ERROR) return false;
            for(int axis=0;axis<2;++axis) move[axis]=item.center[axis]+item.delta[axis]-(now[0][axis]+now[1][axis])/2;
            if(!std::isfinite(move[0]) || !std::isfinite(move[1])) return false;
            if(std::abs(move[0])<0.001 && std::abs(move[1])<0.001) continue;
            if(ProDrawingViewMove(drawing,item.view,move)!=PRO_TK_NO_ERROR) return false;
            if(log) fprintf(log,"ANNOTATION_VIEW_MOVE sheet=%d view=%d screen=(%.3f,%.3f)\n",number,item.id,move[0],move[1]);
        }
        if(ProDwgSheetRegenerate(drawing,number)!=PRO_TK_NO_ERROR) return false;
    }
    return false;
}
}
