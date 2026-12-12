#include "pattern_panel.hpp"
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool v,const char* why) {++checks;if(!v) throw std::runtime_error(why);}
class TestApp final : public wxApp {
    int result_=0,changed_=0,errors_=0,heard_=-1,shown_=-1,stops_=0;
    bool playing_=false;
    std::unique_ptr<esx::Document> doc_;
    std::filesystem::path destination_;
    wxFrame* frame_=nullptr;PatternPanel* panel_=nullptr;
    wxSearchCtrl* search_;wxChoice *bank_,*sample_;wxDataViewListCtrl *list_,*parts_;wxTextCtrl *name_,*tempo_;wxButton *listen_,*show_;
    template<class T> T* find(const char* name) {auto* w=dynamic_cast<T*>(wxWindow::FindWindowByName(name,panel_));if(!w) throw std::runtime_error(std::string("Missing widget: ")+name);return w;}
    void enter(wxTextCtrl* field,const wxString& value) {field->SetValue(value);wxCommandEvent e(wxEVT_TEXT_ENTER,field->GetId());field->GetEventHandler()->ProcessEvent(e);}
    void choose(wxChoice* choice,int value) {choice->SetSelection(value);wxCommandEvent e(wxEVT_CHOICE,choice->GetId());choice->GetEventHandler()->ProcessEvent(e);}
    void select(wxDataViewListCtrl* list,int row) {list->SelectRow(row);wxDataViewEvent e(wxEVT_DATAVIEW_SELECTION_CHANGED,list,list->RowToItem(row));list->GetEventHandler()->ProcessEvent(e);}
    void button(wxButton* b) {wxCommandEvent e(wxEVT_BUTTON,b->GetId());b->GetEventHandler()->ProcessEvent(e);}
    int choice(int sample) {const auto prefix=wxString::Format(wxS("%03d"),sample%256)+(sample>=256?"S":"");for(unsigned i=0;i<sample_->GetCount();++i) if(sample_->GetString(i).StartsWith(prefix)) return i;throw std::runtime_error("Missing sample choice");}
    void run() {
        const auto original=doc_->serialize();
        check(list_->GetItemCount()==256 && parts_->GetItemCount()==14,"Pattern browser must list all slots and fourteen sample parts");
        check(parts_->GetTextValue(5,0)=="Drum 6A" && parts_->GetTextValue(13,0)=="Slice","Part rows must follow hardware order");
        choose(bank_,2);check(list_->GetItemCount()==64 && list_->GetTextValue(0,0)=="B.01","Bank B filter must list 64 correct slots");
        search_->SetValue("b.02");check(list_->GetItemCount()==1 && list_->GetTextValue(0,0)=="B.02","Slot search must be case insensitive within selected bank");
        enter(name_,"PATUI07");check(doc_->patterns()[65].name=="PATUI07" && list_->GetTextValue(0,1)=="PATUI07","Pattern title edit must reach the intended hardware slot");
        enter(tempo_,"128,7");check(doc_->patterns()[65].tempo==128.7 && tempo_->GetValue()=="128,7","Italian decimal tempo must commit exactly");
        check(doc_->canUndo() && doc_->isModified() && changed_==2,"Name and BPM must create separate document history entries");
        check(doc_->undo() && doc_->patterns()[65].tempo!=128.7,"BPM edit must be undoable");panel_->refresh(doc_.get());
        check(doc_->redo() && doc_->patterns()[65].tempo==128.7,"BPM edit must be redoable");panel_->refresh(doc_.get());
        const auto safe=doc_->serialize();
        name_->SetValue("   ");check(!panel_->commit() && errors_==1 && doc_->serialize()==safe,"Invalid title must restore field without touching ESX");
        tempo_->SetValue("128,75");check(!panel_->commit() && errors_==2 && doc_->serialize()==safe,"Two-decimal BPM must be rejected atomically");
        tempo_->SetValue("301");check(!panel_->commit() && errors_==3 && doc_->serialize()==safe,"Out-of-range BPM must be rejected");
        tempo_->SetValue("nan");check(!panel_->commit() && errors_==4 && doc_->serialize()==safe,"Non-finite BPM must be rejected");
        name_->SetValue("DISCARD");wxKeyEvent esc(wxEVT_KEY_DOWN);esc.m_keyCode=WXK_ESCAPE;name_->GetEventHandler()->ProcessEvent(esc);
        check(name_->GetValue()=="PATUI07" && panel_->commit() && doc_->serialize()==safe,"Escape must discard uncommitted title text");
        select(parts_,0);choose(sample_,choice(1));check(doc_->patterns()[65].assignments[0]==1,"Sample chooser must edit only the selected part");
        check(std::find(doc_->samples()[1].patterns.begin(),doc_->samples()[1].patterns.end(),65)!=doc_->samples()[1].patterns.end(),"Sample usage must reflect a new pattern assignment");
        button(listen_);check(heard_==1 && playing_ && listen_->GetLabel()=="Ferma","Listen must audition the assigned sample");
        const auto stops=stops_;playing_=false;wxTimer source;wxTimerEvent finished(source);panel_->GetEventHandler()->ProcessEvent(finished);
        const bool finishedCleanly=stops_>stops && listen_->GetLabel()=="Ascolta campione";
        button(listen_);button(listen_);check(finishedCleanly && !playing_ && listen_->GetLabel()=="Ascolta campione","Completion must clean up preview and second click must stop playback");
        button(show_);check(shown_==1,"Show in Samples must dispatch the actual assigned hardware slot");
        choose(sample_,0);check(doc_->patterns()[65].assignments[0]==65535 && !listen_->IsEnabled() && !show_->IsEnabled(),"Off must clear assignment and disable sample actions");
        check(doc_->undo(),"Assignment must be undoable");panel_->refresh(doc_.get());check(doc_->patterns()[65].assignments[0]==1 && listen_->IsEnabled(),"Undo must restore assignment and enabled actions");
        choose(bank_,4);check(list_->GetItemCount()==0 && !name_->IsEnabled() && !sample_->IsEnabled(),"Search with no matching bank must clear inspector safely");
        search_->SetValue("");check(list_->GetItemCount()==64 && list_->GetTextValue(0,0)=="D.01","Clearing search must preserve bank filter");
        choose(bank_,2);select(list_,1);name_->SetValue("PENDING");select(list_,3);
        check(doc_->patterns()[65].name=="PENDING" && name_->GetValue()==wxString::From8BitData(doc_->patterns()[67].name.c_str()),"Changing selection must commit old title and keep intended new target");
        const auto current=doc_->serialize();search_->SetValue("NO-MATCH");search_->SetValue("");choose(bank_,0);
        check(doc_->serialize()==current,"Search and bank changes must not alter stored ESX");
        // Inspect a real missing reference, using a deleted sample in memory.
        search_->SetValue("B.02");choose(bank_,2);select(parts_,0);doc_->deleteSamples({1},true);panel_->refresh(doc_.get());
        check(parts_->GetTextValue(0,2)=="Mancante" && !listen_->IsEnabled() && sample_->GetStringSelection().StartsWith("Esistente:"),"Missing assigned sample must remain visible and preserved");
        check(doc_->undo(),"Temporary delete must be undoable");panel_->refresh(doc_.get());
        select(parts_,11);bool stretchOnly=true;
        for(unsigned i=1;i<sample_->GetCount();++i) {const auto label=sample_->GetString(i);if(label.StartsWith("Esistente:")) continue;long slot=0;label.Left(3).ToLong(&slot);const bool stereo=label.Length()>3 && label[3]=='S';const int n=int(slot)+(stereo?256:0);for(const auto& s:doc_->samples()) if(s.number==n && s.stretch>=128) stretchOnly=false;}
        check(stretchOnly,"Stretch chooser must offer only eligible stretch samples plus legacy current reference");
        esx::WavAudio stereo{32000,2,std::vector<std::int16_t>(64,1000)};doc_->importWav(stereo,"STTEST",256);panel_->refresh(doc_.get());select(parts_,0);choose(sample_,choice(256));
        check(doc_->patterns()[65].assignments[0]==256 && parts_->GetTextValue(1,3).Contains("Non suona"),"Stereo Drum 1 must expose inactive paired Drum 2");
        select(parts_,9);choose(sample_,choice(256));check(parts_->GetTextValue(9,3).Contains("solo L"),"Stereo on Keyboard must explain hardware left-only playback");
        frame_->SetClientSize(760,520);frame_->Layout();
        const int rightEdge=frame_->ClientToScreen(wxPoint(frame_->GetClientSize().x,0)).x;
        check(panel_->GetSize().x==760 && list_->GetSize().x>=150 && parts_->GetSize().x>=300 && parts_->GetScreenRect().GetRight()<=rightEdge && show_->GetScreenRect().GetRight()<=rightEdge,"Pattern inspector and actions must fit horizontally in a small window");
        while(doc_->canUndo()) doc_->undo();doc_->markSaved();panel_->refresh(doc_.get());
        check(doc_->serialize()==original && !doc_->isModified(),"All panel and sample operations must undo to the exact original fixture");
        // Pattern & Part clipboard and management checks in native panel
        choose(bank_,0);search_->SetValue("A.01");select(list_,0);
        check(panel_->copyPattern() && panel_->canPastePattern(),"Copying pattern A.01 must populate pattern clipboard");
        search_->SetValue("D.64");select(list_,0);
        check(panel_->pastePattern() && doc_->patterns()[255].name==doc_->patterns()[0].name && doc_->patterns()[255].bars==doc_->patterns()[0].bars,"Pasting pattern into D.64 must update list and inspector metadata");
        check(list_->GetTextValue(0,3)==wxString::Format(wxS("%d"),doc_->patterns()[0].bars),"Pattern list must show updated bars after paste");
        check(panel_->cutPattern() && doc_->isInitPattern(255) && doc_->patterns()[255].name=="Init","Cutting pattern must copy to clipboard and reset slot to Init");
        check(doc_->undo() && doc_->patterns()[255].name==doc_->patterns()[0].name,"Undo cut pattern must restore pasted pattern");panel_->refresh(doc_.get());
        select(parts_,0);check(panel_->copyPart() && panel_->canPastePart(),"Copying Drum 1 must enable compatible part paste");
        select(parts_,9);check(!panel_->canPastePart(),"Keyboard part must reject Drum clipboard compatibility");
        select(parts_,4);check(panel_->pastePart() && doc_->patterns()[255].assignments[4]==doc_->patterns()[255].assignments[0],"Drum 1 must paste into Drum 5");
        select(parts_,0);check(panel_->swapParts(1) && panel_->selectedPart()==1,"Swapping Drum 1 with Drum 2 must update part selection and assignments");
        check(panel_->cutPart() && doc_->patterns()[255].assignments[1]==65535,"Cutting part must reset part assignment to Off");
        check(panel_->resetPart()==false,"Re-resetting an already Init part must be a no-op");
        while(doc_->canUndo()) doc_->undo();doc_->markSaved();panel_->refresh(doc_.get());
        check(doc_->serialize()==original && !doc_->isModified(),"All pattern and part clipboard edits must undo cleanly to original");
        // Per-part status masks: A.02 House2 has mute 0x0010 and accent 0x51ec in the factory data.
        auto* status=find<wxDataViewListCtrl>("Stato delle parti del pattern");
        choose(bank_,0);search_->SetValue("A.02");select(list_,0);
        check(status->GetItemCount()==15 && status->GetTextValue(14,0)=="Audio In" && status->GetToggleValue(4,1) && !status->GetToggleValue(0,1) && status->GetToggleValue(2,3) && !status->GetToggleValue(0,3) && status->GetToggleValue(0,4),"Status table must show decoded A.02 masks in hardware part order");
        const auto beforeStatus=doc_->serialize();const auto changesBefore=changed_;
        status->SetToggleValue(true,0,3);{wxDataViewEvent e(wxEVT_DATAVIEW_ITEM_VALUE_CHANGED,status,status->GetColumn(3),status->RowToItem(0));status->GetEventHandler()->ProcessEvent(e);}
        const auto afterStatus=doc_->serialize();std::size_t differing=0,where=0;
        for(std::size_t i=0;i<afterStatus.size();++i) if(afterStatus[i]!=beforeStatus[i]) {++differing;where=i;}
        check(differing==1 && where==0x200+4280+23 && afterStatus[where]==0xed && changed_==changesBefore+1,"Accent toggle on Drum 1 must change only the low accent byte of A.02");
        check(doc_->undo() && doc_->serialize()==beforeStatus,"Status toggle must be one undoable step");panel_->refresh(doc_.get());
        check(!status->GetToggleValue(0,3),"Status table must reflect undo");
        frame_->SetClientSize(760,520);frame_->Layout();
        check(status->GetScreenRect().GetRight()<=frame_->ClientToScreen(wxPoint(frame_->GetClientSize().x,0)).x && status->GetSize().x>=200,"Status table must fit horizontally in a small window");
        doc_->markSaved();
        search_->SetValue("B.02");choose(bank_,2);select(parts_,0);choose(sample_,choice(1));
        name_->SetValue("PATUI07");tempo_->SetValue("128.7");check(panel_->commit(),"Save flush must confirm pending title and tempo");
        doc_->saveCopy(destination_,true);doc_->markSaved();auto reopened=esx::Document::load(destination_);
        check(reopened.patterns()[65].name=="PATUI07" && reopened.patterns()[65].tempo==128.7 && reopened.patterns()[65].assignments[0]==1,"Saved UI copy must reopen with all pattern fields intact");
        check(!doc_->isModified() && doc_->canUndo(),"Saving must retain unified undo history");
        check(doc_->undo() && doc_->isModified() && doc_->redo() && !doc_->isModified(),"Undo and redo across UI save point must restore dirty state");panel_->refresh(doc_.get());
        panel_->refresh(nullptr);check(list_->GetItemCount()==0 && !name_->IsEnabled() && !sample_->IsEnabled(),"Unloading document must clear pointers and disable inspector");
        std::cout<<checks<<" native pattern panel checks passed; saved "<<destination_.string()<<'\n';
    }
public:
    bool OnInit() override {
        if(argc!=3) {std::cerr<<"Usage: test factory.esx output.esx\n";return false;}
        try {
            doc_=std::make_unique<esx::Document>(esx::Document::load(std::filesystem::u8path(argv[1].utf8_string())));destination_=std::filesystem::u8path(argv[2].utf8_string());
            frame_=new wxFrame(nullptr,wxID_ANY,"Pattern panel tests",wxDefaultPosition,wxSize(1100,760));panel_=new PatternPanel(frame_);
            auto* box=new wxBoxSizer(wxVERTICAL);box->Add(panel_,1,wxEXPAND);frame_->SetSizer(box);
            panel_->callbacks([this]{++changed_;panel_->refresh(doc_.get());},[this](int n){heard_=n;playing_=true;},[this]{++stops_;playing_=false;},[this]{return playing_;},[this](int n){shown_=n;},[this](const std::string&){++errors_;});
            search_=find<wxSearchCtrl>("Ricerca pattern");bank_=find<wxChoice>("Filtro banco pattern");sample_=find<wxChoice>("Campione assegnato alla parte");
            list_=find<wxDataViewListCtrl>("Elenco pattern");parts_=find<wxDataViewListCtrl>("Parti del pattern");name_=find<wxTextCtrl>("Nome pattern");tempo_=find<wxTextCtrl>("Tempo pattern");listen_=find<wxButton>("Ascolto campione della parte");show_=find<wxButton>("Apri campione della parte");
            panel_->refresh(doc_.get());frame_->Show();CallAfter([this]{try{run();}catch(const std::exception& e){std::cerr<<"After "<<checks<<" checks: "<<e.what()<<'\n';result_=1;}frame_->Destroy();});return true;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return false;}
    }
    int OnRun() override {wxApp::OnRun();return result_;}
};
}
wxIMPLEMENT_APP(TestApp);
