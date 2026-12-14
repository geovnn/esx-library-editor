#include "global_panel.hpp"
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool v,const char* why) {++checks;if(!v) throw std::runtime_error(why);}
class TestApp final : public wxApp {
    int result_=0,changed_=0,errors_=0;
    std::unique_ptr<esx::Document> doc_;
    std::filesystem::path destination_;
    wxFrame* frame_=nullptr;GlobalPanel* panel_=nullptr;
    template<class T> T* find(const wxString& name) {auto* w=dynamic_cast<T*>(wxWindow::FindWindowByName(name,panel_));if(!w) throw std::runtime_error("Missing widget: "+name.utf8_string());return w;}
    void choose(wxChoice* choice,int value) {choice->SetSelection(value);wxCommandEvent e(wxEVT_CHOICE,choice->GetId());choice->GetEventHandler()->ProcessEvent(e);}
    void tick(wxCheckBox* box,bool value) {box->SetValue(value);wxCommandEvent e(wxEVT_CHECKBOX,box->GetId());e.SetInt(value);box->GetEventHandler()->ProcessEvent(e);}
    bool only(const std::vector<std::uint8_t>& before,std::size_t offset,std::uint8_t value) {
        const auto now=doc_->serialize();std::size_t diffs=0;for(std::size_t i=0;i<now.size();++i) if(now[i]!=before[i]) ++diffs;
        return diffs==1 && now[offset]==value;
    }
    void run() {
        const auto original=doc_->serialize();const std::size_t g=0x20;
        auto* protect=find<wxCheckBox>("Memory Protect");auto* audio=find<wxChoice>("Audio In");auto* clock=find<wxChoice>("Clock");auto* bend=find<wxChoice>("Pitch Bend");
        auto* drum=find<wxChoice>("Drum channel");auto* sysex=find<wxCheckBox>("System Exclusive");auto* note=find<wxChoice>("Note Drum 1");auto* cc=find<wxChoice>("CC Mod Speed");
        auto* group=find<wxChoice>("Pattern Set group");auto* key1=find<wxChoice>("Pattern Set key 1");auto* key2=find<wxChoice>("Pattern Set key 2");
        check(protect->GetValue() && audio->GetStringSelection()=="Stereo" && clock->GetStringSelection()=="Internal" && bend->GetStringSelection()=="+2","Factory general and MIDI settings shown");
        check(find<wxChoice>("Keyboard 1 channel")->GetStringSelection()=="1" && find<wxChoice>("Keyboard 2 channel")->GetStringSelection()=="2" && drum->GetStringSelection()=="10" && sysex->GetValue(),"Factory MIDI channels and flags");
        check(note->GetStringSelection()=="C2 (36)" && find<wxChoice>("Note Audio In")->GetStringSelection()=="C0 (12)" && cc->GetStringSelection()=="CC 89" && find<wxChoice>("CC FX Chain")->GetStringSelection()=="CC 23","Factory note and CC maps (TABLE27/28 defaults)");
        check(cc->GetCount()==92 && note->GetCount()==128 && bend->GetCount()==25,"Choice ranges");
        check(key1->GetStringSelection().StartsWith("A.01") && key2->GetStringSelection().StartsWith("A.14") && key1->GetCount()==256,"Pattern set group 1");
        tick(protect,false);check(only(original,g,0),"Memory protect writes byte 0");doc_->undo();panel_->refresh(doc_.get());
        check(protect->GetValue(),"Undo shows the switch again");
        choose(clock,2);check(only(original,g+4,2),"Clock Auto");doc_->undo();
        choose(bend,0);check(only(original,g+6,0),"Bend −12 stored as 0");doc_->undo();
        choose(drum,0);check(only(original,g+9,0),"Drum channel 1 stored as 0");doc_->undo();
        tick(sysex,false);check(only(original,g+5,std::uint8_t(original[g+5]&~2)),"SysEx clears only bit 1");doc_->undo();
        choose(note,60);check(only(original,g+10,60),"Drum 1 note C4");doc_->undo();
        choose(cc,0);check(only(original,g+23,1),"Mod Speed on CC 1");doc_->undo();
        choose(group,1);{wxCommandEvent e(wxEVT_CHOICE,group->GetId());group->GetEventHandler()->ProcessEvent(e);}
        check(panel_->group()==1 && key1->GetStringSelection().StartsWith(wxString::FromUTF8(doc_->patterns()[original[g+64+16]].slot())),"Group 2 shows positions 17–32");
        choose(key1,255);check(only(original,g+64+16,255) && key1->GetStringSelection().StartsWith("D.64"),"Group 2 key 1 writes position 17");
        panel_->refresh(doc_.get());check(errors_==0 && changed_==8,"Every change notified once");
        // Small window: the panel scrolls.
        frame_->SetClientSize(720,370);wxYield();check(panel_->GetVirtualSize().y>panel_->GetClientSize().y,"The settings scroll in a small window");
        // Scrolling moves one content view, not each control, and many small wheel deltas add up to one scroll.
        bool inside=panel_->content()->GetParent()==panel_;for(wxWindow* w:{static_cast<wxWindow*>(protect),static_cast<wxWindow*>(key1),static_cast<wxWindow*>(cc)}) inside=inside && w->GetParent()==panel_->content();
        check(inside,"Settings live in a single scrolled content view");
        {
            panel_->Scroll(0,0);auto wheel=[this](int rotation){wxMouseEvent e(wxEVT_MOUSEWHEEL);e.SetEventObject(panel_);e.m_wheelRotation=rotation;e.m_wheelDelta=10;e.m_linesPerAction=1;e.m_wheelAxis=wxMOUSE_WHEEL_VERTICAL;panel_->GetEventHandler()->ProcessEvent(e);};
            for(int i=0;i<20;++i) wheel(-3);
            int x=0,y=0;panel_->GetViewStart(&x,&y);const int expected=int(60*panel_->FromDIP(10)/10);
            check(std::abs(y-expected)<=1,"Wheel deltas accumulate into one pixel-accurate scroll");
            for(int i=0;i<20;++i) wheel(3);panel_->GetViewStart(&x,&y);check(y==0,"Scrolling back returns to the top");
        }
        frame_->SetClientSize(1100,760);
        doc_->saveCopy(destination_,true);doc_->markSaved();auto reopened=esx::Document::load(destination_);
        check(reopened.patternSetPattern(16)==255 && reopened.globalParameter(esx::GlobalParameter::MemoryProtect)==1,"Saved settings reopen");
        while(doc_->canUndo()) doc_->undo();panel_->refresh(doc_.get());
        check(doc_->serialize()==original && key1->GetStringSelection().StartsWith(wxString::FromUTF8(doc_->patterns()[original[g+64+16]].slot())),"All edits undo to the original");
        panel_->refresh(nullptr);check(!protect->IsEnabled() && !key1->IsEnabled(),"Unloading disables the settings");
        std::cout<<checks<<" native global settings checks passed; saved "<<destination_.string()<<'\n';
    }
public:
    bool OnInit() override {
        if(argc!=3) {std::cerr<<"Usage: test factory.esx output.esx\n";return false;}
        try {
            doc_=std::make_unique<esx::Document>(esx::Document::load(std::filesystem::u8path(argv[1].utf8_string())));destination_=std::filesystem::u8path(argv[2].utf8_string());
            frame_=new wxFrame(nullptr,wxID_ANY,"Global panel tests",wxDefaultPosition,wxSize(1100,760));panel_=new GlobalPanel(frame_);
            auto* box=new wxBoxSizer(wxVERTICAL);box->Add(panel_,1,wxEXPAND);frame_->SetSizer(box);
            panel_->callbacks([this]{++changed_;},[this](const std::string&){++errors_;});
            panel_->refresh(doc_.get());frame_->Show();
            CallAfter([this]{try{run();}catch(const std::exception& e){std::cerr<<"After "<<checks<<" checks: "<<e.what()<<'\n';result_=1;}frame_->Destroy();});return true;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return false;}
    }
    int OnRun() override {wxApp::OnRun();return result_;}
};
}
wxIMPLEMENT_APP(TestApp);
