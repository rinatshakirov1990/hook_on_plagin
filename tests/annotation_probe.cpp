// Run in an isolated working directory containing copies of the drawing/models.
#include <ProToolkit.h>
#include <ProCore.h>
#include <ProMdl.h>
#include <ProDrawing.h>
#include <ProDtlnote.h>
#include <ProArray.h>
#include <ProWindows.h>
#include <cstdio>
#include <thread>
#include <chrono>
#include <ProPDF.h>
#include <ProUtil.h>
#include "../src/drawing_annotations.h"

int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    FILE* report = nullptr;
    freopen_s(&report, "annotations.log", "w", stdout);
    char text[] = "";
    ProError err = ProEngineerStart(argv[1], text);
    printf("START %d\n", err); fflush(stdout);
    if (err != PRO_TK_NO_ERROR) return 2;
    ProFamilyMdlName name = L"hook_on_2000_3000";
    ProMdl mdl = nullptr;
    err = ProMdlnameRetrieve(name, PRO_MDLFILE_DRAWING, &mdl);
    printf("RETRIEVE %d\n", err); fflush(stdout);
    if (err == PRO_TK_NO_ERROR) {
        int win = -1;
        ProMdlName shortname = L"hook_on_2000_3000";
        printf("WINDOW %d\n", ProObjectwindowMdlnameCreate(shortname, PRO_DRAWING, &win));
        printf("DISPLAY %d\n", ProMdlDisplay(mdl));
        printf("ACTIVATE %d\n", ProWindowActivate(win)); fflush(stdout);
        std::this_thread::sleep_for(std::chrono::seconds(1));
        ProDrawing drawing = reinterpret_cast<ProDrawing>(mdl);
        ProMatrix trf; ProName size; double w=0,h=0; ProPlotPaperSize paper;
        printf("SIZE %d ", ProDrawingSheetSizeGet(drawing,1,&paper,&w,&h)); printf("%.3f %.3f\n",w,h);
        printf("TRF %d\n",ProDrawingSheetTrfGet(drawing,1,size,trf));
        for(auto& row:trf) printf("%.3f %.3f %.3f %.3f\n",row[0],row[1],row[2],row[3]);
        ProDtlnote* notes=nullptr;
        printf("COLLECT %d\n",ProDrawingDtlnotesCollect(drawing,nullptr,1,&notes));
        int count=0; if(notes) ProArraySizeGet((ProArray)notes,&count);
        for(int i=0;i<count;++i) {
            ProDtlnotedata data=nullptr;
            err=ProDtlnoteDataGet(&notes[i],nullptr,PRODISPMODE_SYMBOLIC,&data);
            printf("NOTE %d DATA %d\n",notes[i].id,err);
            if(err!=PRO_TK_NO_ERROR) continue;
            ProBoolean ro,displayed; ProDtlnotedataReadonlyGet(data,&ro);ProDtlnotedataIsDisplayed(data,&displayed);
            printf("RO %d DISPLAYED %d\n",ro,displayed);
            ProDtlattach att=nullptr; ProDtlnotedataAttachmentGet(data,&att);
            if(att) { ProDtlattachType type;ProView view=nullptr;ProVector p={};ProSelection sel=nullptr;
                err=ProDtlattachGet(att,&type,&view,p,&sel);
                printf("ATT %d TYPE %d VIEW %p LOC %.3f %.3f\n",err,type,view,p[0],p[1]);
                ProDtlattachFree(att);
            }
            ProDtlnoteline* lines=nullptr; ProDtlnotedataLinesCollect(data,&lines);
            int n=0; if(lines) ProArraySizeGet((ProArray)lines,&n);
            for(int j=0;j<n;++j){
                ProVector env[4]={};err=ProDtlnoteLineEnvelopeGet(&notes[i],j,env);
                printf("LINE %d ENV %d",j,err);for(auto& p:env)printf(" (%.3f %.3f)",p[0],p[1]);printf("\n");
                ProDtlnotetext* texts=nullptr;ProDtlnotelineTextsCollect(lines[j],&texts);
                int nt=0;if(texts)ProArraySizeGet((ProArray)texts,&nt);
                for(int k=0;k<nt;++k){ProLine s={};ProDtlnotetextStringGet(texts[k],s);printf("TEXT %ls\n",s);}
                if(texts)ProArrayFree((ProArray*)&texts);
            }
            if(lines)ProArrayFree((ProArray*)&lines);
            ProDtlnotedataFree(data);fflush(stdout);
        }
        if(notes)ProArrayFree((ProArray*)&notes);
        ProView* views=nullptr; std::vector<int> ids;
        ProDrawingViewsCollect(drawing,&views);
        int nviews=0;if(views)ProArraySizeGet((ProArray)views,&nviews);
        for(int i=0;i<nviews;++i){int id=0;ProDrawingViewIdGet(drawing,views[i],&id);ids.push_back(id);}
        if(views)ProArrayFree((ProArray*)&views);
        bool fitted=drawing_annotations::Fit(drawing,1,ids,stdout);
        printf("FIT %d\n",fitted);fflush(stdout);
        if(fitted) {
            printf("SAVE %d\n",ProMdlSave(mdl));
            ProPath directory={},output={};ProDirectoryCurrentGet(directory);
            swprintf_s(output,L"%ls\\annotations_fixed.pdf",directory);
            ProPDFOptions options=nullptr;ProPDFoptionsAlloc(&options);
            printf("PDF %d\n",ProPDFExport(mdl,output,options));ProPDFoptionsFree(options);
        }
        err=fitted?PRO_TK_NO_ERROR:PRO_TK_GENERAL_ERROR;
    }
    printf("END %d\n",ProEngineerEnd());
    return err == PRO_TK_NO_ERROR ? 0 : 3;
}
