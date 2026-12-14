#include "song_panel.hpp"
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool v,const char* why) {++checks;if(!v) throw std::runtime_error(why);}
std::vector<std::size_t> changedBytes(const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b) {
    std::vector<std::size_t> d;for(std::size_t i=0;i<a.size() && i<b.size();++i) if(a[i]!=b[i]) d.push_back(i);return d;
}
class TestApp final : public wxApp {
    int result_=0,changed_=0,errors_=0,confirms_=0;
    bool answer_=false;
    std::unique_ptr<esx::Document> doc_;
    std::filesystem::path destination_;
    wxFrame* frame_=nullptr;SongPanel* panel_=nullptr;
    template<class T> T* find(const char* name) {auto* w=dynamic_cast<T*>(wxWindow::FindWindowByName(name,panel_));if(!w) throw std::runtime_error(std::string("Missing widget: ")+name);return w;}
    void enter(wxTextCtrl* field,const wxString& value) {field->SetValue(value);wxCommandEvent e(wxEVT_TEXT_ENTER,field->GetId());field->GetEventHandler()->ProcessEvent(e);}
    void choose(wxChoice* choice,int value) {choice->SetSelection(value);wxCommandEvent e(wxEVT_CHOICE,choice->GetId());choice->GetEventHandler()->ProcessEvent(e);}
    void tick(wxCheckBox* box,bool value) {box->SetValue(value);wxCommandEvent e(wxEVT_CHECKBOX,box->GetId());e.SetInt(value);box->GetEventHandler()->ProcessEvent(e);}
    void select(wxDataViewListCtrl* list,int row) {list->SelectRow(row);wxDataViewEvent e(wxEVT_DATAVIEW_SELECTION_CHANGED,list,list->RowToItem(row));list->GetEventHandler()->ProcessEvent(e);}
    void button(wxButton* b) {wxCommandEvent e(wxEVT_BUTTON,b->GetId());b->GetEventHandler()->ProcessEvent(e);}
    void settle() {for(int i=0;i<5;++i) {wxYield();frame_->Layout();}}
    // Release 0.1 edits Songs without playing them.
    void releaseChecks() {
        check(!wxWindow::FindWindowByName("Play Song",panel_) && !wxWindow::FindWindowByName("Loop Song",panel_) && !wxWindow::FindWindowByName("Posizione di ascolto Song",panel_),"Song tab has no playback transport");
    }
    void run() {
        const auto original=doc_->serialize();const std::size_t s0=0x130000,s1=s0+528,ev=0x138400;
        auto* list=find<wxDataViewListCtrl>("Elenco song");auto* positions=find<wxDataViewListCtrl>("Posizioni della song");
        auto* name=find<wxTextCtrl>("Nome song");auto* tempo=find<wxTextCtrl>("Tempo song");auto* lock=find<wxCheckBox>("Tempo lock");auto* hold=find<wxCheckBox>("Mute hold");
        auto* next=find<wxChoice>("Song successiva");auto* pattern=find<wxChoice>("Pattern della posizione");auto* offset=find<wxChoice>("Trasposizione della posizione");
        auto* insert=find<wxButton>("Inserisci posizione");auto* remove=find<wxButton>("Elimina posizione");auto* up=find<wxButton>("Sposta posizione su");auto* down=find<wxButton>("Sposta posizione giù");
        auto* note=find<wxStaticText>("Eventi della song");
        check(list->GetItemCount()==64 && list->GetTextValue(0,1)=="PartyOn!" && list->GetTextValue(0,4)=="293" && list->GetTextValue(4,4)=="","Song list: 64 slots with names and events");
        check(name->GetValue()=="PartyOn!" && tempo->GetValue()=="123,0" && lock->GetValue() && !hold->GetValue() && next->GetStringSelection().StartsWith("02"),"Song 01 header shown");
        check(positions->GetItemCount()==18 && pattern->GetCount()==256 && offset->GetCount()==49 && offset->GetSelection()==24 && note->GetLabel().Contains("293"),"Song 01 positions and events shown");
        check(positions->GetTextValue(0,1).StartsWith("C.01") && !up->IsEnabled() && down->IsEnabled() && insert->IsEnabled() && remove->IsEnabled(),"First position selected");
        const auto events=doc_->songPositionEvents(0);int total=0;for(int n:events) total+=n;
        check(total==293 && doc_->songEventProblem().empty(),"Factory events recognised on their positions");
        // Position edits.
        select(positions,1);choose(pattern,5);
        {const auto now=doc_->serialize();const auto d=changedBytes(original,now);check(d.size()==1 && d[0]==s0+16+1 && now[s0+17]==5 && positions->GetTextValue(1,1).StartsWith("A.06"),"Choosing a pattern writes only that position");}
        choose(offset,24-12);check(doc_->serialize()[s0+272+1]==0xf4 && positions->GetTextValue(1,2)==wxString::FromUTF8("−12"),"Transposition stored as a signed byte");
        doc_->undo();doc_->undo();panel_->refresh(doc_.get());check(doc_->serialize()==original && positions->GetTextValue(1,1).StartsWith("C.01"),"Position edits undo");
        // Insert, remove, move with events.
        select(positions,3);const int before=events[3],after=events[4];
        button(insert);check(doc_->songs()[0].length==19 && panel_->selectedPosition()==4 && doc_->songs()[0].positions[4]==doc_->songs()[0].positions[3],"Insert copies the selected position after it");
        {const auto counts=doc_->songPositionEvents(0);check(counts[3]==before && counts[4]==0 && counts[5]==after && doc_->songs()[0].events==293,"Inserted position has no events; later events renumbered");}
        doc_->undo();panel_->refresh(doc_.get());check(doc_->serialize()==original,"Insert undo");
        int busy=0;while(events[std::size_t(busy)]==0) ++busy;
        select(positions,busy);answer_=false;button(remove);check(confirms_==1 && doc_->serialize()==original,"Removing a position with events asks first; No keeps it");
        answer_=true;button(remove);
        check(confirms_==2 && doc_->songs()[0].length==17 && doc_->songs()[0].events==293-events[std::size_t(busy)] && doc_->songs()[1].events==140,"Yes removes the position with its events");
        {const auto now=doc_->serialize();const std::size_t moved=std::size_t(293-events[std::size_t(busy)]);
         check(std::equal(original.begin()+ev+293*8,original.begin()+ev+1380*8,now.begin()+ev+moved*8) && now[s1+15]==original[s1+15],"Following songs' events packed unchanged");}
        doc_->undo();panel_->refresh(doc_.get());check(doc_->serialize()==original,"Remove undo");
        select(positions,0);button(down);check(panel_->selectedPosition()==1 && doc_->songs()[0].positions[1].pattern==original[s0+16],"Move down");
        {const auto counts=doc_->songPositionEvents(0);check(counts[1]==events[0] && counts[0]==events[1],"Events follow the moved position");}
        button(up);check(doc_->serialize()==original && panel_->selectedPosition()==0,"Move up restores the bytes");
        while(doc_->canUndo()) doc_->undo();panel_->refresh(doc_.get());
        // Header fields.
        enter(name,"LIVE-1");check(doc_->songs()[0].name=="LIVE-1" && list->GetTextValue(0,1)=="LIVE-1","Rename from the title field");
        enter(tempo,"98,5");check(std::abs(doc_->songs()[0].tempo-98.5)<1e-9 && list->GetTextValue(0,2)=="98,5","Tempo from the field");
        enter(tempo,"301");check(errors_==1 && std::abs(doc_->songs()[0].tempo-98.5)<1e-9 && tempo->GetValue()=="98,5","Invalid tempo refused and restored");
        tick(lock,false);check(!doc_->songs()[0].tempoLock && doc_->serialize()[s0+10]==0,"Tempo lock off");
        tick(hold,true);check(doc_->songs()[0].muteHold,"Mute hold on");
        choose(next,0);check(doc_->songs()[0].nextSong==0,"Next song Off");
        choose(next,64);check(doc_->songs()[0].nextSong==64,"Next song 64");
        enter(name,"");check(doc_->songs()[0].name.empty() && list->GetTextValue(0,1)=="","An empty name clears the song name");
        // A blank song.
        select(list,10);check(panel_->selectedSong()==10 && positions->GetItemCount()==1 && !remove->IsEnabled() && note->GetLabel().Contains("Nessun"),"Blank song: one position, nothing to delete");
        button(insert);button(insert);choose(pattern,64);check(doc_->songs()[10].length==3 && doc_->songs()[10].positions[2].pattern==64 && list->GetTextValue(10,3)=="3","Building a new song");
        // The small window keeps every control reachable.
        frame_->SetClientSize(760-40,520-150);settle();
        for(wxWindow* w:{static_cast<wxWindow*>(down),static_cast<wxWindow*>(pattern),static_cast<wxWindow*>(offset)}) {
            const auto rect=w->GetScreenRect();check(panel_->GetScreenRect().Contains(rect.GetBottomRight()) && rect.GetWidth()>0,"Controls fit in a small window");}
        check(positions->GetSize().y>0 && list->GetSize().x>0,"Lists visible in a small window");
        select(list,0);check(note->GetBestSize().x<=note->GetParent()->GetClientSize().x,"The events note fits on one line in a small window");
        frame_->SetClientSize(1100,760);settle();
        // Save and reopen.
        check(panel_->commit(),"No pending edits");
        doc_->saveCopy(destination_,true);doc_->markSaved();auto reopened=esx::Document::load(destination_);
        check(reopened.songs()[0].name.empty() && std::abs(reopened.songs()[0].tempo-98.5)<1e-9 && !reopened.songs()[0].tempoLock && reopened.songs()[0].muteHold && reopened.songs()[0].nextSong==64,"Saved song header reopens");
        check(reopened.songs()[10].length==3 && reopened.songs()[10].positions[2].pattern==64 && reopened.songEventProblem().empty(),"Saved positions reopen");
        while(doc_->canUndo()) doc_->undo();panel_->refresh(doc_.get());
        check(doc_->serialize()==original && changed_>0,"Every song edit undoes to the original file");
        releaseChecks();
        panel_->refresh(nullptr);check(list->GetItemCount()==0 && !name->IsEnabled() && !insert->IsEnabled(),"Unloading clears the panel");
        std::cout<<checks<<" native song panel checks passed; saved "<<destination_.string()<<'\n';
    }
public:
    bool OnInit() override {
        if(argc!=3) {std::cerr<<"Usage: test factory.esx output.esx\n";return false;}
        try {
            doc_=std::make_unique<esx::Document>(esx::Document::load(std::filesystem::u8path(argv[1].utf8_string())));destination_=std::filesystem::u8path(argv[2].utf8_string());
            frame_=new wxFrame(nullptr,wxID_ANY,"Song panel tests",wxDefaultPosition,wxSize(1100,760));panel_=new SongPanel(frame_);
            auto* box=new wxBoxSizer(wxVERTICAL);box->Add(panel_,1,wxEXPAND);frame_->SetSizer(box);
            panel_->callbacks([this]{++changed_;},[this](const std::string&){++errors_;},{},[this](const wxString&){++confirms_;return answer_;});
            panel_->refresh(doc_.get());frame_->Show();
            CallAfter([this]{try{run();}catch(const std::exception& e){std::cerr<<"After "<<checks<<" checks: "<<e.what()<<'\n';result_=1;}frame_->Destroy();});return true;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return false;}
    }
    int OnRun() override {wxApp::OnRun();return result_;}
};
}
wxIMPLEMENT_APP(TestApp);
