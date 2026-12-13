// Native wx event coverage. Only reads the supplied factory fixture; optional
// output is a newly named save copy, never the input file.
#include "slice_panel.hpp"
#include <iostream>
namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
class TestApp final : public wxApp {
    int result_=0,plays_=0,stops_=0,changes_=0;
    std::unique_ptr<esx::Document> doc_;
    wxFrame* frame_=nullptr;
    SlicePanel* panel_=nullptr;
    std::vector<std::uint8_t> heard_;
    double seconds_=0;
    template<class T> T* find(const char* name) {
        auto* item=dynamic_cast<T*>(wxWindow::FindWindowByName(wxString::FromUTF8(name),panel_));
        if(!item) throw std::runtime_error(std::string("Missing widget: ")+name);return item;
    }
    void button(const char* name) {auto* control=find<wxButton>(name);check(control->IsEnabled(),name);wxCommandEvent event(wxEVT_BUTTON,control->GetId());control->GetEventHandler()->ProcessEvent(event);}
    void key(WaveView* wave,int code,bool shift=false) {wxKeyEvent e(wxEVT_KEY_DOWN);e.m_keyCode=code;e.SetShiftDown(shift);wave->GetEventHandler()->ProcessEvent(e);}
    void mouse(WaveView* wave,wxEventType type,int x,int y) {wxMouseEvent e(type);e.SetPosition(wxPoint(x,y));wave->GetEventHandler()->ProcessEvent(e);}
    const esx::Sample& sample(int number=102) {for(const auto& s:doc_->samples()) if(s.number==number) return s;throw std::runtime_error("Sample missing");}
    void confirm(int answer,int expectedRows) {
        CallAfter([this,answer,expectedRows]{
            wxDialog* dialog=nullptr;
            for(auto* window:wxTopLevelWindows) if(auto* candidate=dynamic_cast<wxDialog*>(window);candidate && candidate->GetTitle()=="Riferimenti alle slice") dialog=candidate;
            if(!dialog) {std::cerr<<"Missing remap dialog\n";std::exit(2);}
            wxListCtrl* refs=nullptr;for(auto* child:dialog->GetChildren()) if(auto* list=dynamic_cast<wxListCtrl*>(child)) refs=list;
            if(!refs || refs->GetItemCount()!=expectedRows) {dialog->EndModal(wxID_CANCEL);result_=1;return;}
            ++checks;dialog->EndModal(answer);
        });
    }
    void run() {
        const auto initial=doc_->serialize(),pcm=doc_->wav(sample());const auto floor=doc_->undoDepth();
        auto* list=find<wxListCtrl>("Slice del campione");auto* wave=find<WaveView>("Forma d'onda delle slice");
        check(list->GetItemCount()==2 && list->GetNextItem(-1,wxLIST_NEXT_ALL,wxLIST_STATE_SELECTED)==0,"Existing slices listed and first selected");
        check(!find<wxButton>("Crea prima slice")->IsEnabled() && !find<wxButton>("Annulla modifica slice")->IsEnabled(),"Sliced input and local undo floor");
        check(!find<wxButton>("Ripristina modifica slice")->IsEnabled(),"No session redo at open");
        check(doc_->serialize()==initial,"Opening slice editor makes no edits");
        button("Ascolta slice");const auto first=doc_->sampleSlices(sample())[0];auto audio=esx::WavAudio::parse(heard_);
        check(plays_==1 && audio.frames()==first.length && audio.channels==1 && audio.rate==sample().rate,"Audition receives only selected slice");
        esx::WavAudio expected{sample().rate,1,{}};
        for(std::uint32_t i=0;i<first.length;++i) expected.pcm.push_back(doc_->amplitude(sample(),first.start+i,0));
        check(heard_==expected.encodePreview(sample().level) && std::abs(seconds_-double(first.length)/sample().rate)<1e-10,"Audition preserves ESX level processing and duration");
        button("Ferma slice");check(stops_>0,"Stop callback routed");
        auto regions=doc_->sampleSlices(sample());const auto frame=regions[1].start+regions[1].length/2;
        const int x=12+int(std::lround(double(frame)/(sample().frames-1)*(wave->GetClientSize().x-24)));
        mouse(wave,wxEVT_LEFT_DOWN,x,110);mouse(wave,wxEVT_LEFT_UP,x,110);
        check(list->GetNextItem(-1,wxLIST_NEXT_ALL,wxLIST_STATE_SELECTED)==1 && plays_==1,"Waveform click selects slice without starting audio");
        check(std::abs(find<wxSpinCtrl>("Punto di divisione slice")->GetValue()-int(frame))<sample().frames/200,"Waveform click positions split cursor");
        check(doc_->serialize()==initial,"Region selection and split cursor do not edit the file");
        key(wave,WXK_SPACE);check(plays_==2,"Space auditions selected region");
        wxListEvent select(wxEVT_LIST_ITEM_SELECTED,list->GetId());select.m_itemIndex=0;list->GetEventHandler()->ProcessEvent(select);
        check(find<wxSpinCtrl>("Inizio slice")->GetValue()==int(first.start),"Native list selection changes markers");
        key(wave,WXK_RIGHT,true);
        check(doc_->sampleSlices(sample())[0].start==first.start+10 && changes_==1,"Shift-arrow edits slice marker once");
        button("Annulla modifica slice");check(doc_->serialize()==initial && doc_->undoDepth()==floor,"Local undo restores bytes without crossing pre-dialog history");
        panel_->undo(false);check(doc_->undoDepth()==floor,"Undo cannot remove the sample or alter pre-dialog pattern edits");
        button("Ripristina modifica slice");check(doc_->sampleSlices(sample())[0].start==first.start+10,"Redo slice boundary");
        button("Annulla modifica slice");
        auto* start=find<wxSpinCtrl>("Inizio slice");start->SetValue(int(first.start+5));button("Applica confini slice");
        check(doc_->sampleSlices(sample())[0].start==first.start+5,"Numeric inclusive boundaries applied");
        button("Annulla modifica slice");
        const auto beforeDrag=doc_->serialize();
        mouse(wave,wxEVT_LEFT_DOWN,40,10);mouse(wave,wxEVT_MOTION,55,10);
        check(doc_->serialize()==beforeDrag,"Marker drag is transient until release");key(wave,WXK_ESCAPE);
        check(doc_->serialize()==beforeDrag && !wave->HasCapture(),"Escape cancels slice boundary drag");
        const auto refs=doc_->previewSliceRemap(102,0,true);
        check(!refs.empty(),"Structural test has affected references");
        confirm(wxID_CANCEL,int(refs.size()));button("Dividi slice");check(doc_->serialize()==initial,"Cancelling reference preview leaves table and patterns unchanged");
        confirm(wxID_OK,int(refs.size()));button("Dividi slice");
        check(list->GetItemCount()==3 && sample().slices==3 && doc_->patternPartSlice(0,0)==2,"Confirmed split refreshes table, markers and pattern references");
        const auto split=doc_->serialize();
        const auto mergeRefs=doc_->previewSliceRemap(102,0,false);confirm(wxID_OK,int(mergeRefs.size()));button("Unisci slice");
        check(sample().slices==2 && doc_->patternPartSlice(0,0)==1,"Merge remaps numbered references");
        button("Annulla modifica slice");check(doc_->serialize()==split,"Undo merger restores complete split state");
        find<wxSpinCtrl>("Durata Slice in step")->SetValue(32);button("Applica durata slice");
        check(doc_->sampleSliceSteps(sample())==32 && list->GetItemText(1,4)==wxString::Format(wxS("%d"),doc_->sampleSlices(sample())[1].step+1),"Duration changes playback step labels");
        check(doc_->wav(sample())==pcm,"All native slice edits preserve exported PCM");
        frame_->SetClientSize(760,520);frame_->Layout();panel_->Layout();panel_->FitInside();
        check(panel_->GetVirtualSize().x<=panel_->GetClientSize().x+2,"Editor fits minimum width without horizontal clipping");
        int scrollX=0,scrollY=0;panel_->GetScrollPixelsPerUnit(&scrollX,&scrollY);
        check(panel_->GetVirtualSize().y>panel_->GetClientSize().y && scrollY>0,"Short window exposes vertical scrolling");
        if(argc>2) {doc_->saveCopy(std::filesystem::u8path(argv[2].utf8_string()));auto loaded=esx::Document::load(std::filesystem::u8path(argv[2].utf8_string()));check(loaded.serialize()==doc_->serialize(),"UI-edited save copy reloads byte-identically");}
        panel_->Destroy();panel_=nullptr;
        panel_=new SlicePanel(frame_,*doc_,0,{},[this](const auto& bytes,double duration){heard_=bytes;seconds_=duration;++plays_;},[this]{++stops_;});
        frame_->GetSizer()->Add(panel_,1,wxEXPAND|wxALL,12);frame_->Layout();
        check(!find<wxButton>("Ascolta slice")->IsEnabled() && find<wxButton>("Crea prima slice")->IsEnabled(),"Unsliced mono exposes creation and disables audition");
        wave=find<WaveView>("Forma d'onda delle slice");const auto emptySnapshot=doc_->serialize();key(wave,WXK_RIGHT);key(wave,WXK_SPACE);
        check(doc_->serialize()==emptySnapshot,"Empty slice editor cannot edit sample markers or play nonexistent slices");
        button("Crea prima slice");check(sample(0).slices==1 && find<wxListCtrl>("Slice del campione")->GetItemCount()==1,"Native creation refreshes empty editor");
        button("Annulla modifica slice");check(!sample(0).slice && doc_->serialize()==emptySnapshot,"Undo creation restores unsliced sample exactly");
        if(result_) throw std::runtime_error("Reference preview table mismatch");
        std::cout<<checks<<" native slice editor checks passed; fixture was never written\n";
    }
public:
    bool OnInit() override {
        if(argc<2) return false;
        try {
            doc_=std::make_unique<esx::Document>(esx::Document::load(std::filesystem::u8path(argv[1].utf8_string())));
            doc_->setPatternSample(0,0,102);doc_->setPatternPartSlice(0,0,1);
            frame_=new wxFrame(nullptr,wxID_ANY,"Slice editor event tests",wxDefaultPosition,wxSize(850,740));
            panel_=new SlicePanel(frame_,*doc_,102,[this]{++changes_;},[this](const auto& bytes,double duration){heard_=bytes;seconds_=duration;++plays_;},[this]{++stops_;});
            auto* box=new wxBoxSizer(wxVERTICAL);box->Add(panel_,1,wxEXPAND|wxALL,12);frame_->SetSizer(box);frame_->Show();
            CallAfter([this]{try {run();} catch(const std::exception& e){std::cerr<<e.what()<<'\n';result_=1;}frame_->Destroy();ExitMainLoop();});return true;
        } catch(const std::exception& e){std::cerr<<e.what()<<'\n';result_=1;return false;}
    }
    int OnExit() override {return result_;}
};
}
wxIMPLEMENT_APP(TestApp);
