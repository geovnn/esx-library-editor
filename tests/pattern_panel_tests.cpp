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
    wxSearchCtrl* search_;wxChoice *bank_,*sample_{};wxDataViewListCtrl* list_;wxPanel* parts_{};wxTextCtrl *name_,*tempo_;wxButton *listen_{},*show_{};int part_=0;
    template<class T> T* find(const char* name) {auto* w=dynamic_cast<T*>(wxWindow::FindWindowByName(name,panel_));if(!w) throw std::runtime_error(std::string("Missing widget: ")+name);return w;}
    void enter(wxTextCtrl* field,const wxString& value) {field->SetValue(value);wxCommandEvent e(wxEVT_TEXT_ENTER,field->GetId());field->GetEventHandler()->ProcessEvent(e);}
    void choose(wxChoice* choice,int value) {choice->SetSelection(value);wxCommandEvent e(wxEVT_CHOICE,choice->GetId());choice->GetEventHandler()->ProcessEvent(e);}
    void select(wxDataViewListCtrl* list,int row) {list->SelectRow(row);wxDataViewEvent e(wxEVT_DATAVIEW_SELECTION_CHANGED,list,list->RowToItem(row));list->GetEventHandler()->ProcessEvent(e);}
    // Selects a part row and points sample_/listen_/show_ at that row's controls.
    void part(int row) {
        part_=row;panel_->choosePart(row);const auto name=wxString::FromUTF8(esx::patternPartName(row));
        sample_=find<wxChoice>(("Campione "+name).utf8_string().c_str());listen_=find<wxButton>(("Ascolta "+name).utf8_string().c_str());show_=find<wxButton>(("Mostra in Campioni "+name).utf8_string().c_str());
    }
    void button(wxButton* b) {wxCommandEvent e(wxEVT_BUTTON,b->GetId());b->GetEventHandler()->ProcessEvent(e);}
    int choice(int sample) {const auto prefix=wxString::Format(wxS("%03d"),sample%256)+(sample>=256?"S":"");for(unsigned i=0;i<sample_->GetCount();++i) if(sample_->GetString(i).StartsWith(prefix)) return i;throw std::runtime_error("Missing sample choice");}
    void run() {
        const auto original=doc_->serialize();
        bool rows=true;for(int r=0;r<14;++r) rows&=wxWindow::FindWindowByName("Campione "+wxString::FromUTF8(esx::patternPartName(r)),panel_)!=nullptr;
        check(list_->GetItemCount()==256 && rows,"Pattern browser must list all slots and a sample row for each of the fourteen parts");
        check(parts_->GetChildren()[5]->GetName()=="Riga Drum 6A" && parts_->GetChildren()[13]->GetName()=="Riga Slice","Part rows must follow hardware order");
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
        part(0);choose(sample_,choice(1));check(doc_->patterns()[65].assignments[0]==1,"Sample chooser must edit only the selected part");
        check(std::find(doc_->samples()[1].patterns.begin(),doc_->samples()[1].patterns.end(),65)!=doc_->samples()[1].patterns.end(),"Sample usage must reflect a new pattern assignment");
        button(listen_);check(heard_==1 && playing_ && panel_->playingPart()==0,"Listen must audition the assigned sample");
        const auto stops=stops_;playing_=false;wxTimer source;wxTimerEvent finished(source);panel_->GetEventHandler()->ProcessEvent(finished);
        const bool finishedCleanly=stops_>stops && panel_->playingPart()==-1;
        button(listen_);button(listen_);check(finishedCleanly && !playing_ && panel_->playingPart()==-1,"Completion must clean up preview and second click must stop playback");
        {const int other=doc_->patterns()[65].assignments[2];
         if(other<384) {part(0);button(listen_);const auto before=stops_;part(2);button(listen_);
            check(heard_==other && panel_->playingPart()==2 && stops_>before && panel_->selectedPart()==2,"Listening on another row must stop the first preview and select that part");
            button(listen_);check(panel_->playingPart()==-1 && !playing_,"Second click on the playing row must stop it");}
         part(0);}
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
        search_->SetValue("B.02");choose(bank_,2);part(0);doc_->deleteSamples({1},true);panel_->refresh(doc_.get());
        check(panel_->partNote(0).Contains("mancante") && !listen_->IsEnabled() && sample_->GetStringSelection().StartsWith("Esistente:"),"Missing assigned sample must remain visible and preserved");
        check(doc_->undo(),"Temporary delete must be undoable");panel_->refresh(doc_.get());
        part(11);bool stretchOnly=true;
        for(unsigned i=1;i<sample_->GetCount();++i) {const auto label=sample_->GetString(i);if(label.StartsWith("Esistente:")) continue;long slot=0;label.Left(3).ToLong(&slot);const bool stereo=label.Length()>3 && label[3]=='S';const int n=int(slot)+(stereo?256:0);for(const auto& s:doc_->samples()) if(s.number==n && s.stretch>=128) stretchOnly=false;}
        check(stretchOnly,"Stretch chooser must offer only eligible stretch samples plus legacy current reference");
        esx::WavAudio stereo{32000,2,std::vector<std::int16_t>(64,1000)};doc_->importWav(stereo,"STTEST",256);panel_->refresh(doc_.get());part(0);choose(sample_,choice(256));
        check(doc_->patterns()[65].assignments[0]==256 && panel_->partNote(1).Contains("Non suona"),"Stereo Drum 1 must expose inactive paired Drum 2");
        part(9);choose(sample_,choice(256));check(panel_->partNote(9).Contains("solo L"),"Stereo on Keyboard must explain hardware left-only playback");
        frame_->SetClientSize(760,520);frame_->Layout();
        const int rightEdge=frame_->ClientToScreen(wxPoint(frame_->GetClientSize().x,0)).x;
        check(panel_->GetSize().x==760 && list_->GetSize().x>=150 && parts_->GetSize().x>=260 && parts_->GetScreenRect().GetRight()<=rightEdge && show_->GetScreenRect().GetRight()<=rightEdge,"Pattern inspector and actions must fit horizontally in a small window");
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
        part(0);check(panel_->copyPart() && panel_->canPastePart(),"Copying Drum 1 must enable compatible part paste");
        part(9);check(!panel_->canPastePart(),"Keyboard part must reject Drum clipboard compatibility");
        part(4);check(panel_->pastePart() && doc_->patterns()[255].assignments[4]==doc_->patterns()[255].assignments[0],"Drum 1 must paste into Drum 5");
        part(0);check(panel_->swapParts(1) && panel_->selectedPart()==1,"Swapping Drum 1 with Drum 2 must update part selection and assignments");
        check(panel_->cutPart() && doc_->patterns()[255].assignments[1]==65535,"Cutting part must reset part assignment to Off");
        check(panel_->resetPart()==false,"Re-resetting an already Init part must be a no-op");
        while(doc_->canUndo()) doc_->undo();doc_->markSaved();panel_->refresh(doc_.get());
        check(doc_->serialize()==original && !doc_->isModified(),"All pattern and part clipboard edits must undo cleanly to original");
        // Per-part status flags in the sequencer: A.02 House2 has mute 0x0010, swing/output 0x7fff, accent 0x51ec.
        auto* grid=dynamic_cast<StepGrid*>(wxWindow::FindWindowByName("Griglia step del pattern",panel_));
        check(grid!=nullptr,"Step grid must exist");
        choose(bank_,0);search_->SetValue("A.02");select(list_,0);
        auto changedBytes=[&](const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b){std::vector<std::size_t> d;for(std::size_t i=0;i<a.size();++i) if(a[i]!=b[i]) d.push_back(i);return d;};
        const auto beforeStatus=doc_->serialize();const auto changesBefore=changed_;
        grid->clickStatus(0,2);
        auto statusDiff=changedBytes(beforeStatus,doc_->serialize());
        check(statusDiff.size()==1 && statusDiff[0]==0x200+4280+23 && doc_->serialize()[statusDiff[0]]==0xed && changed_==changesBefore+1 && panel_->selectedPart()==0,"Accent flag on Drum 1 must change only the low accent byte of A.02 and select the part");
        check(doc_->undo() && doc_->serialize()==beforeStatus,"Status flag must be one undoable step");panel_->refresh(doc_.get());
        grid->clickStatus(4,3);statusDiff=changedBytes(beforeStatus,doc_->serialize());
        check(statusDiff.size()==1 && statusDiff[0]==0x200+4280+21 && doc_->serialize()[statusDiff[0]]==0xef,"Output flag on Drum 5 must switch it to 3/4 with one bit");
        doc_->undo();panel_->refresh(doc_.get());
        grid->clickStatus(14,1);statusDiff=changedBytes(beforeStatus,doc_->serialize());
        check(statusDiff.size()==1 && statusDiff[0]==0x200+4280+18 && doc_->serialize()[statusDiff[0]]==0x3f,"Audio In swing flag must be editable from its sequencer row");
        doc_->undo();panel_->refresh(doc_.get());
        grid->clickStatus(15,0);check(doc_->serialize()==beforeStatus,"The Accent row has no status flags");
        doc_->markSaved();
        // Step grid on A.01 House1: Drum 2 page 1 is empty, Drum 1 byte 0 = 0x09 (steps 1 and 4).
        frame_->SetClientSize(760,520);frame_->Layout();
        search_->SetValue("A.01");select(list_,0);
        {auto* sequencer=find<wxScrolledWindow>("Sequencer del pattern");
         check(grid->page()==0 && grid->IsShownOnScreen() && sequencer->GetScreenRect().GetRight()<=frame_->ClientToScreen(wxPoint(frame_->GetClientSize().x,0)).x && grid->GetSize().x>=grid->GetMinSize().x,"Step grid must start on page 1 and stay reachable by scrolling at 760x520");}
        const auto beforeSteps=doc_->serialize();
        grid->toggleCell(1,0);
        auto diff=changedBytes(beforeSteps,doc_->serialize());
        check(diff.size()==1 && diff[0]==0x200+58+18 && doc_->serialize()[diff[0]]==0x01 && doc_->patternSteps(0,1)[0],"Clicking Drum 2 step 1 must set exactly bit 0 of its first step byte");
        const auto afterToggle=doc_->serialize();
        grid->paintCells(2,1,5);
        diff=changedBytes(afterToggle,doc_->serialize());
        check(diff.size()==1 && doc_->serialize()[0x200+92+18]==(afterToggle[0x200+92+18]|0x3e),"Dragging Drum 3 over steps 2-6 must paint five steps in one byte");
        check(doc_->undo() && doc_->serialize()==afterToggle,"A painted drag must be a single undo step");panel_->refresh(doc_.get());
        // Keyboard 1 of A.01: step 1 = A#1 (0x22) with gate 0x0c, step 2 off keeping C4 (0xbc), gate 0x02.
        {const std::size_t k1=0x200+330,ai=0x200+974;
         auto* note=find<wxChoice>("Nota dello step");auto* gate=find<wxChoice>("Gate dello step");auto* info=find<wxStaticText>("Step selezionato");
         auto only=[&](std::size_t offset,std::uint8_t value){const auto now=doc_->serialize();const auto d=changedBytes(afterToggle,now);return d.size()==1 && d[0]==offset && now[offset]==value;};
         grid->toggleCell(9,1);check(only(k1+18+1,0x3c),"Switching on a Keyboard step must clear only the MSB and restore the kept C4");
         check(doc_->undo() && doc_->serialize()==afterToggle,"Keyboard step toggle must be undoable");panel_->refresh(doc_.get());
         grid->focusCell(0,0);grid->paintCells(9,0,0);check(doc_->serialize()==afterToggle && grid->focusRow()==9 && grid->focusStep()==0,"A first click on an active Keyboard step must only select it");
         grid->paintCells(9,0,0);check(only(k1+18,0xa2),"A second click on the selected Keyboard step must switch it off, keeping A#1");
         doc_->undo();panel_->refresh(doc_.get());
         grid->focusCell(9,0);
         check(note->IsEnabled() && gate->IsEnabled() && note->GetSelection()==0x22 && gate->GetSelection()==0x0c && info->GetLabel().StartsWith("Keyboard 1"),"Note editor must show the focused Keyboard step");
         choose(note,46);check(only(k1+18,46) && grid->focusRow()==9,"Choosing a note must change only that step's note byte");
         doc_->undo();panel_->refresh(doc_.get());
         choose(gate,3);check(only(k1+146,3),"Choosing a gate must change only that step's gate byte");
         doc_->undo();panel_->refresh(doc_.get());
         grid->focusCell(9,1);check(info->GetLabel().Contains("spento") && note->GetSelection()==60,"An off step must show its kept pitch");
         choose(note,62);check(only(k1+18+1,62),"Choosing a note on an off step must switch it on");
         grid->pressKey(WXK_UP,true);grid->pressKey(WXK_UP,true,true);check(doc_->serialize()[k1+18+1]==75 && note->GetSelection()==75,"Alt+Up must add a semitone and Alt+Shift+Up an octave");
         grid->pressKey(WXK_RIGHT,true);check(doc_->serialize()[k1+146+1]==3 && gate->GetSelection()==3,"Alt+Right must lengthen the gate");
         grid->pressKey(WXK_LEFT,true,true);check(doc_->serialize()[k1+146+1]==3,"A gate below 0,25 must be refused");
         for(int i=0;i<4;++i) doc_->undo();panel_->refresh(doc_.get());check(doc_->serialize()==afterToggle,"Note editor edits must be single undo steps");
         grid->focusCell(14,0);check(!note->IsEnabled() && gate->IsEnabled() && note->GetSelection()==wxNOT_FOUND,"Audio In must offer the gate only");
         choose(gate,7);check(only(ai+28,7),"Audio In gate edit must change only its gate byte");
         doc_->undo();panel_->refresh(doc_.get());
         grid->focusCell(0,0);check(!note->IsEnabled() && !gate->IsEnabled(),"Drum steps have neither note nor gate");
         grid->pressKey(WXK_UP,true);check(doc_->serialize()==afterToggle,"Alt+Up must do nothing on a Drum row");}
        grid->setPage(1);grid->toggleCell(0,15);check(grid->page()==1 && doc_->patternSteps(0,0)[31]!=esx::Document::parse(beforeSteps).patternSteps(0,0)[31],"Page 2 must edit steps 17-32");
        doc_->undo();panel_->refresh(doc_.get());
        check(grid->page()==1,"Refreshing the same pattern must keep the current page");
        doc_->setPatternParameter(0,esx::PatternParameter::Length,2);doc_->setPatternParameter(0,esx::PatternParameter::LastStep,12);panel_->refresh(doc_.get());
        const auto masked=doc_->serialize();
        grid->setPage(3);grid->toggleCell(0,0);grid->setPage(0);grid->toggleCell(0,13);
        check(doc_->serialize()==masked,"Steps past Length or Last step must not be editable");
        grid->setPage(0);grid->focusCell(9,13);check(!find<wxChoice>("Nota dello step")->IsEnabled() && !find<wxChoice>("Gate dello step")->IsEnabled(),"Masked Keyboard steps must not be editable from the note editor");
        grid->pressKey(WXK_UP,true);check(doc_->serialize()==masked,"Alt+Up must not edit a masked step");
        while(doc_->canUndo()) doc_->undo();doc_->markSaved();panel_->refresh(doc_.get());
        check(doc_->serialize()==original,"Step grid edits must undo to the original fixture");
        // Part parameters in the inspector, on A.01 House1.
        {search_->SetValue("A.01");choose(bank_,0);select(list_,0);
         const std::size_t drum3=0x200+92;auto* title=find<wxStaticText>("Titolo parametri parte");
         part(2);check(title->GetLabel().EndsWith("Drum 3"),"Selecting a part must show its parameters");
         auto* cutoff=find<wxSlider>("Parte Cutoff");auto* filter=find<wxChoice>("Parte Tipo");auto* reverse=find<wxCheckBox>("Parte Reverse");auto* dest=find<wxChoice>("Parte Destinazione");auto* motion=find<wxChoice>("Parte Motion");
         const auto base=doc_->serialize();
         check(cutoff->GetValue()==base[drum3+5] && filter->GetSelection()==base[drum3+4] && reverse->GetValue()==bool(base[drum3+13]&0x20),"Controls must show the stored Drum 3 values");
         auto slide=[&](wxSlider* s,int v){s->SetValue(v);wxCommandEvent e(wxEVT_SLIDER,s->GetId());e.SetEventObject(s);e.SetInt(v);s->GetEventHandler()->ProcessEvent(e);};
         auto release=[&](wxSlider* s){wxScrollEvent e(wxEVT_SCROLL_THUMBRELEASE,s->GetId(),s->GetValue());e.SetEventObject(s);s->GetEventHandler()->ProcessEvent(e);};
         auto onlyByte=[&](std::size_t offset,std::uint8_t value){const auto now=doc_->serialize();const auto d=changedBytes(base,now);return d.size()==1 && d[0]==offset && now[offset]==value;};
         slide(cutoff,100);slide(cutoff,80);slide(cutoff,61);check(doc_->serialize()==base,"A slider must not write while it is being dragged");
         release(cutoff);check(onlyByte(drum3+5,61),"Releasing the slider must write only the Drum 3 cutoff byte");
         check(doc_->undo() && doc_->serialize()==base,"A whole slider drag must be one undo step");panel_->refresh(doc_.get());
         check(cutoff->GetValue()==base[drum3+5],"Undo must move the slider back");
         slide(cutoff,12);check(panel_->commit() && onlyByte(drum3+5,12),"Saving or undoing must flush a pending slider value");doc_->undo();panel_->refresh(doc_.get());
         choose(filter,1);check(onlyByte(drum3+4,1),"Filter type choice must write its byte");doc_->undo();panel_->refresh(doc_.get());
         reverse->SetValue(!reverse->GetValue());{wxCommandEvent e(wxEVT_CHECKBOX,reverse->GetId());e.SetInt(reverse->GetValue());reverse->GetEventHandler()->ProcessEvent(e);}
         check(onlyByte(drum3+13,std::uint8_t(base[drum3+13]^0x20)),"Reverse must flip only bit 5 of the flags byte");doc_->undo();panel_->refresh(doc_.get());
         check(dest->GetCount()==4 && motion->GetCount()==3 && find<wxSlider>("Parte Pitch")->IsShown() && !find<wxSlider>("Parte Glide")->IsShown(),"Drum parameters: pitch, four destinations, three motion modes");
         part(9);check(title->GetLabel().EndsWith("Keyboard 1") && find<wxSlider>("Parte Glide")->IsShown() && !find<wxSlider>("Parte Pitch")->IsShown(),"Keyboard has glide instead of pitch");
         grid->paintCells(14,0,0);doc_->undo();panel_->refresh(doc_.get());
         check(title->GetLabel().EndsWith("Audio In") && !reverse->IsShown() && !find<wxSlider>("Parte Start point")->IsShown() && dest->GetCount()==3,"Clicking Audio In must show its parameters, with three destinations and no reverse");
         slide(find<wxSlider>("Parte Livello"),90);release(find<wxSlider>("Parte Livello"));check(onlyByte(0x200+974+4,90),"Audio In level byte");doc_->undo();panel_->refresh(doc_.get());
         grid->focusCell(14,0);grid->pressKey(WXK_DOWN,false);
         check(title->GetLabel().EndsWith("Accent") && motion->GetCount()==2 && !cutoff->IsShown() && find<wxSlider>("Parte Livello")->IsShown(),"Accent shows level and Off/TrigHold motion only");
         choose(motion,1);check(onlyByte(0x200+1130+1,2),"Accent TrigHold must store 2");doc_->undo();panel_->refresh(doc_.get());
         check(doc_->serialize()==base && panel_->selectedPart()==9,"Parameter edits undo exactly; Audio In and Accent leave the sample part selection");}
        // Slice number on A.03 House3: Drum 5 plays slice 10 of GtrLP-1 (14 slices).
        {search_->SetValue("A.03");choose(bank_,0);select(list_,0);
         const auto base=doc_->serialize();const std::size_t byte=0x200+2*4280+24+4*34+2;
         auto* slice=find<wxChoice>("Parte Slice");
         part(4);check(slice->IsShown() && slice->IsEnabled() && slice->GetCount()==15 && slice->GetSelection()==10 && slice->GetString(10)=="10","Drum 5 must offer All and 14 slices, showing slice 10");
         choose(slice,0);{const auto now=doc_->serialize();check(changedBytes(base,now).size()==1 && now[byte]==0x89,"All must set only the MSB of the slice byte");}
         choose(slice,1);check(doc_->serialize()[byte]==0,"Slice 1 must store 0");
         doc_->undo();doc_->undo();panel_->refresh(doc_.get());check(doc_->serialize()==base && slice->GetSelection()==10,"Slice edits are single undo steps");
         part(0);check(slice->IsShown() && !slice->IsEnabled(),"A part without a slice sample shows the slice disabled");
         part(11);check(!slice->IsShown(),"Stretch parts have no slice number");
         part(9);check(slice->IsShown(),"Keyboard parts have a slice number");
         search_->SetValue("A.01");choose(bank_,0);select(list_,0);}
        // Pattern effects on A.01 House1.
        {const auto base=doc_->serialize();const std::size_t fx=0x200+1148;
         auto* type=find<wxChoice>("Tipo FX2");auto* edit1=find<wxSlider>("FX2 Edit 1");auto* motion=find<wxCheckBox>("FX2 Motion");
         auto slide=[&](wxSlider* s,int v){s->SetValue(v);wxCommandEvent e(wxEVT_SLIDER,s->GetId());e.SetEventObject(s);e.SetInt(v);s->GetEventHandler()->ProcessEvent(e);};
         auto release=[&](wxSlider* s){wxScrollEvent e(wxEVT_SCROLL_THUMBRELEASE,s->GetId(),s->GetValue());e.SetEventObject(s);s->GetEventHandler()->ProcessEvent(e);};
         auto onlyByte=[&](std::size_t offset,std::uint8_t value){const auto now=doc_->serialize();const auto d=changedBytes(base,now);return d.size()==1 && d[0]==offset && now[offset]==value;};
         check(type->GetSelection()==base[fx+4] && edit1->GetValue()==base[fx+5] && motion->GetValue()==bool(base[fx+7]),"Effect controls must show FX2 of A.01");
         choose(type,13);check(onlyByte(fx+4,13),"Choosing EQ must write only the FX2 type byte");
         slide(edit1,100);slide(edit1,127);check(doc_->serialize()[fx+5]==base[fx+5],"An effect slider must not write while dragged");
         release(edit1);{const auto now=doc_->serialize();check(changedBytes(base,now).size()==2 && now[fx+5]==127,"Releasing must write only the FX2 Edit 1 byte");}
         check(doc_->undo() && doc_->undo() && doc_->serialize()==base,"Effect type and drag are one undo step each");panel_->refresh(doc_.get());
         check(type->GetSelection()==base[fx+4],"Undo must restore the effect type");
         motion->SetValue(!motion->GetValue());{wxCommandEvent e(wxEVT_CHECKBOX,motion->GetId());e.SetInt(motion->GetValue());motion->GetEventHandler()->ProcessEvent(e);}
         check(onlyByte(fx+7,std::uint8_t(!base[fx+7])),"Motion switch must write its byte");doc_->undo();panel_->refresh(doc_.get());
         slide(find<wxSlider>("FX3 Edit 2"),3);check(panel_->commit() && onlyByte(fx+8+2,3),"A pending effect value must be flushed by commit");doc_->undo();panel_->refresh(doc_.get());
         check(doc_->serialize()==base,"Effect edits must undo exactly");}
        // Motion sequences. A.01: slot 0 Drum 2 Level, slot 1 Drum 2 Roll; A.02: Drum 1 EG Time, Drum 5 Pitch; A.03: none.
        {auto* motion=find<wxChoice>("Motion sequence mostrata");const std::size_t lane=0x200+1160+2;
         search_->SetValue("");choose(bank_,0);select(list_,0);part(0);
         check(motion->IsEnabled() && motion->GetCount()==2 && motion->GetString(0)==wxString::FromUTF8("Drum 2 · Level") && grid->motionSlot()==0,"A.01 must list its two motion sequences and show the first");
         const auto base=doc_->serialize();
         grid->setPage(0);grid->drawMotion(0,3,127,0);
         {const auto now=doc_->serialize();const auto d=changedBytes(base,now);bool inLane=!d.empty();for(auto o:d) inLane&=o>=lane && o<lane+4;
          check(inLane && now[lane]==127 && now[lane+3]==0 && now[lane+1]<now[lane] && now[lane+2]<now[lane+1],"Drawing must write a ramp on steps 1-4 of the Drum 2 Level motion only");}
         check(doc_->undo() && doc_->serialize()==base,"A drawn stroke must be one undo step");panel_->refresh(doc_.get());
         grid->drawMotion(1,2,64,64,true);
         {const auto now=doc_->serialize();check(changedBytes(base,now).size()==2 && now[lane+1]==(base[lane+1]|0x80) && now[lane+2]==(base[lane+2]|0x80),"Alt+drawing must clear values, keeping their low bits");}
         doc_->undo();panel_->refresh(doc_.get());
         grid->focusCell(15,4);grid->pressKey(WXK_DOWN,false);check(grid->laneFocused(),"Down from the Accent row must reach the motion lane");
         grid->pressKey(WXK_UP,true);check(doc_->serialize()[lane+4]==base[lane+4]+1 && changedBytes(base,doc_->serialize()).size()==1,"Alt+Up must raise the focused motion value by one");
         grid->pressKey(WXK_DELETE,false);check(doc_->serialize()[lane+4]&0x80,"Delete must clear the focused motion value");
         doc_->undo();doc_->undo();panel_->refresh(doc_.get());check(doc_->serialize()==base,"Motion keyboard edits must undo");
         grid->pressKey(WXK_UP,false);check(!grid->laneFocused() && grid->focusRow()==15,"Up from the lane must return to Accent");
         choose(motion,1);check(grid->motionSlot()==1,"The chooser must switch the lane to Drum 2 Roll");
         search_->SetValue("A.02");select(list_,0);check(grid->motionSlot()==0 && motion->GetString(1)==wxString::FromUTF8("Drum 5 · Pitch"),"A new pattern must start from its first motion");
         part(4);check(grid->motionSlot()==1 && motion->GetSelection()==1,"Selecting Drum 5 must show its Pitch motion");
         search_->SetValue("A.03");select(list_,0);check(grid->motionSlot()==-1 && !motion->IsEnabled(),"A pattern without motion must disable the chooser");
         const auto none=doc_->serialize();grid->drawMotion(0,3,0,127);check(doc_->serialize()==none,"Drawing without a motion must not write");
         // Adding and removing recordings (A.03 has none; Drum 3 Motion is Off there).
         auto* add=find<wxButton>("Aggiungi motion sequence");auto* remove=find<wxButton>("Elimina motion sequence");
         check(add->IsEnabled() && !remove->IsEnabled(),"Without recordings only + is available");
         const std::size_t a03=0x200+2*4280,slots=a03+1160;
         const auto before=doc_->serialize();const int motionBefore=before[a03+24+2*34+17];
         check(panel_->addMotionSequence(0x46) && grid->motionSlot()==0 && motion->IsEnabled() && motion->GetString(0)==wxString::FromUTF8("Drum 3 · Cutoff") && remove->IsEnabled(),"Adding Drum 3 Cutoff must show it in the lane");
         {const auto now=doc_->serialize();check(now[slots]==0x00 && now[slots+1]==0x46 && (now[slots+2]&0x80) && now[a03+24+2*34+17]==(motionBefore?motionBefore:1),"The new slot starts without values and Drum 3 Motion is on");}
         grid->drawMotion(0,0,100,100);check(doc_->patternMotions(2)[0].values[0]>=99,"The new recording can be drawn");
         check(panel_->addMotionSequence(0x1e5) && grid->motionSlot()==1 && motion->GetCount()==2,"Adding FX1 Edit 1 after Drum 3 Cutoff");
         check(!panel_->addMotionSequence(0x46) && errors_>0,"A duplicate recording must be refused with a message");
         choose(motion,0);check(panel_->removeMotionSequence() && motion->GetCount()==1 && grid->motionSlot()==0 && motion->GetString(0).StartsWith("FX1"),"Removing Drum 3 Cutoff must move FX1 Edit 1 to the first slot");
         while(doc_->serialize()!=before && doc_->canUndo()) doc_->undo();panel_->refresh(doc_.get());
         check(doc_->serialize()==before && grid->motionSlot()==-1,"Motion additions and removals must undo exactly");
         search_->SetValue("");}
        // The sequencer keeps its height when the window shrinks and grows again.
        {auto* sequencer=find<wxScrolledWindow>("Sequencer del pattern");
         auto settle=[&]{frame_->Layout();for(int i=0;i<3;++i) {wxTheApp->ProcessPendingEvents();frame_->Layout();}};
         frame_->SetClientSize(1100,760);settle();const int tall=sequencer->GetSize().y;
         frame_->SetClientSize(760,520);settle();const int small=sequencer->GetSize().y;
         frame_->SetClientSize(1100,760);settle();
         check(small<tall && sequencer->GetSize().y==tall,"Enlarging the window again must give the sequencer back its height");}
        search_->SetValue("B.02");choose(bank_,2);part(0);choose(sample_,choice(1));
        name_->SetValue("PATUI07");tempo_->SetValue("128.7");check(panel_->commit(),"Save flush must confirm pending title and tempo");
        doc_->saveCopy(destination_,true);doc_->markSaved();auto reopened=esx::Document::load(destination_);
        check(reopened.patterns()[65].name=="PATUI07" && reopened.patterns()[65].tempo==128.7 && reopened.patterns()[65].assignments[0]==1,"Saved UI copy must reopen with all pattern fields intact");
        check(!doc_->isModified() && doc_->canUndo(),"Saving must retain unified undo history");
        check(doc_->undo() && doc_->isModified() && doc_->redo() && !doc_->isModified(),"Undo and redo across UI save point must restore dirty state");panel_->refresh(doc_.get());
        {
        // Transport uses a fake audio clock so widget tests don't depend on a device.
        int starts=0,stops=0,clock=0,played=-1,updates=0,updated=-1;bool repeat=false;
        auto start=[&](int n,bool loop){++starts;played=n;repeat=loop;};
        panel_->playbackCallbacks(start,[&]{++stops;},[&]{return clock;},[&](int n){++updates;updated=n;});
        auto* play=find<wxButton>("Play del pattern");auto* loop=find<wxCheckBox>("Loop del pattern");
        const auto stored=doc_->serialize();const auto dirty=doc_->isModified();
        button(play);check(starts==1 && played==*panel_->selectedPattern() && repeat && panel_->patternPlaying() && !loop->IsEnabled(),"Play must start the selected pattern with a frozen loop choice");
        clock=18;wxTimer source;auto tick=[&]{wxTimerEvent event(source);panel_->GetEventHandler()->ProcessEvent(event);};tick();
        auto* grid=find<StepGrid>("Griglia step del pattern");
        check(grid->playbackStep()==18 && grid->page()==1,"Audio clock must drive the cursor and follow the current bar");
        auto* position=find<wxStaticText>("Posizione del playback");
        check(position->GetSize().x>=position->GetTextExtent("Battuta 8 · step 16").x,"Transport must reserve enough width for the moving position label");
        // The grid follows the playhead only while it shows the playhead's page.
        grid->setPage(3);clock=20;tick();check(grid->page()==3 && grid->playbackStep()==20,"A page turned by the user must stay while the playhead is elsewhere");
        clock=50;tick();clock=66;tick();check(grid->page()==4,"Following must resume once the playhead reaches the page shown");
        // Edits, undo and pattern changes are swapped into the running playback.
        const int stopsBefore=stops;const int first=*panel_->selectedPattern();
        panel_->refresh(doc_.get());
        check(panel_->patternPlaying() && updates==1 && updated==first && stops==stopsBefore && !loop->IsEnabled(),"A refresh must update the playing pattern without stopping it");
        enter(tempo_,"131");check(doc_->patterns()[std::size_t(first)].tempo==131 && panel_->patternPlaying() && updates>=2 && updated==first,"An edit must be heard without stopping playback");
        check(doc_->undo(),"Undo the tempo edit");panel_->refresh(doc_.get());
        check(panel_->patternPlaying() && updated==first && stops==stopsBefore,"Undo must be heard without stopping playback");
        // The list is filtered down to one pattern here: clear the search first.
        auto* search=find<wxSearchCtrl>("Ricerca pattern");const auto query=search->GetValue();search->ChangeValue("");panel_->refresh(doc_.get());
        select(list_,first==0?1:0);
        check(panel_->patternPlaying() && updated==*panel_->selectedPattern() && updated!=first && starts==1,"Selecting another pattern while playing must switch to it");
        // Valve Force: the tube gain is heard at once and is not a document edit.
        auto* tube=find<wxSlider>("Tube gain (Valve Force)");
        check(tube->GetValue()==0 && panel_->tubeGain()==0,"Tube gain starts at 0, the ESX-1's usual position");
        {const int before=updates;tube->SetValue(7);wxCommandEvent e(wxEVT_SLIDER,tube->GetId());e.SetEventObject(tube);e.SetInt(7);tube->GetEventHandler()->ProcessEvent(e);
         check(updates==before+1 && std::abs(panel_->tubeGain()-0.7)<1e-12 && panel_->patternPlaying(),"Moving the tube gain must update the playing pattern");}
        tube->SetValue(0);
        check(doc_->serialize()==stored && doc_->isModified()==dirty,"Play, clock, updates and Stop must not create document edits");
        const auto stopCount=stops;button(play);
        check(!panel_->patternPlaying() && loop->IsEnabled() && grid->playbackStep()==-1 && stops>stopCount,"Stop must stop audio, clear the cursor and restore controls");
        const int afterStop=updates;panel_->refresh(doc_.get());check(updates==afterStop,"Nothing is updated once stopped");
        loop->SetValue(false);clock=0;button(play);check(starts==2 && !repeat,"Loop off must request finite playback");
        clock=-1;tick();
        check(!panel_->patternPlaying() && play->GetLabel()=="Play pattern","Playback completion must restore the transport");
        // A failed update stops playback and reports it.
        panel_->playbackCallbacks(start,[&]{++stops;},[&]{return clock;},[](int){throw std::runtime_error("test update failed");});
        clock=0;button(play);int oldErrors=errors_;panel_->refresh(doc_.get());
        check(!panel_->patternPlaying() && errors_==oldErrors+1 && loop->IsEnabled(),"A failed update must stop playback and report the error");
        // Another document (or none) stops playback.
        button(play);const int stopsBeforeUnload=stops;panel_->refresh(nullptr);
        check(!panel_->patternPlaying() && stops>stopsBeforeUnload,"Unloading the document must stop playback");
        panel_->refresh(doc_.get());search->ChangeValue(query);panel_->refresh(doc_.get());
        panel_->playbackCallbacks([](int,bool){throw std::runtime_error("test device unavailable");},[]{},[]{return -1;});
        oldErrors=errors_;button(play);
        check(!panel_->patternPlaying() && loop->IsEnabled() && errors_==oldErrors+1,"Audio startup failure must reset controls and report an error");
        panel_->playbackCallbacks({}, {}, {});
        }
        // An external process can be booting/playing without a sequencer cursor.
        {
            std::optional<std::string> status="Avvio emulatore";
            panel_->externalPlaybackStatus([&]{return status;});
            panel_->playbackCallbacks([](int,bool){},[]{},[]{return -1;});
            auto* externalPlay=find<wxButton>("Play del pattern");button(externalPlay);
            check(panel_->patternPlaying(),"External loading must keep transport active without a playhead");
            wxTimer externalTimer;wxTimerEvent loading(externalTimer);panel_->GetEventHandler()->ProcessEvent(loading);
            check(panel_->patternPlaying(),"External status must prevent premature completion");
            status="Emulatore in ascolto";panel_->GetEventHandler()->ProcessEvent(loading);
            check(panel_->patternPlaying(),"External playback must stay active without an invented step");
            status.reset();panel_->GetEventHandler()->ProcessEvent(loading);
            check(!panel_->patternPlaying(),"External completion must restore transport");
            panel_->externalPlaybackStatus();panel_->playbackCallbacks({}, {}, {});
        }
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
            search_=find<wxSearchCtrl>("Ricerca pattern");bank_=find<wxChoice>("Filtro banco pattern");
            list_=find<wxDataViewListCtrl>("Elenco pattern");parts_=find<wxPanel>("Parti del pattern");name_=find<wxTextCtrl>("Nome pattern");tempo_=find<wxTextCtrl>("Tempo pattern");
            panel_->refresh(doc_.get());frame_->Show();CallAfter([this]{try{run();}catch(const std::exception& e){std::cerr<<"After "<<checks<<" checks: "<<e.what()<<'\n';result_=1;}frame_->Destroy();});return true;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return false;}
    }
    int OnRun() override {wxApp::OnRun();return result_;}
};
}
wxIMPLEMENT_APP(TestApp);
