#pragma once
#include "esx.hpp"
#include <wx/wx.h>
#include "scroll_panel.hpp"
#include <array>
#include <functional>
#include <string>
#include <vector>

// Global settings of the ESX-1 (TABLE13): general switches, MIDI, the drum
// note numbers, the control change map and the Pattern Set. Every change is
// one undo step in the document history.
class GlobalPanel final : public ScrollPanel {
    esx::Document* doc_=nullptr;
    bool updating_=false;
    int group_=0;
    // A choice listing values; a trailing "Existing value" item shows raw out-of-range values.
    struct Choice {wxChoice* control{};std::vector<int> values;};
    std::array<Choice,esx::globalParameterCount> parameters_{};
    std::array<wxCheckBox*,esx::globalParameterCount> checks_{};
    std::array<Choice,esx::globalDrumNotes> notes_{};
    std::array<Choice,esx::globalControls> controls_{};
    std::array<Choice,16> keys_{};
    wxChoice* group_choice_{};
    std::vector<wxString> patternLabels_;
    std::function<void()> changed_;
    std::function<void(const std::string&)> error_,activity_;
    static wxString noteName(int note) {
        static const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        return wxString::Format(wxS("%s%d (%d)"),names[note%12],note/12-1,note);
    }
    static bool isCheck(esx::GlobalParameter p) {
        using G=esx::GlobalParameter;
        return p==G::MemoryProtect || p==G::NoteEnable || p==G::SysExEnable || p==G::ControlChangeEnable || p==G::ProgramChangeEnable;
    }
    static wxString parameterLabel(esx::GlobalParameter p,int value) {
        using G=esx::GlobalParameter;
        switch(p) {
            case G::ArpControl: return value?"Reverse":"Normal";
            case G::AudioInMode: return value?"Stereo":"L/Mono";
            case G::MidiClock: {static const char* clocks[]={"Internal","External","Auto"};return clocks[value];}
            case G::PitchBendRange: return value>0?wxString::Format(wxS("+%d"),value):value<0?wxString::FromUTF8("−")+wxString::Format(wxS("%d"),-value):wxString("0");
            default: return wxString::Format(wxS("%d"),value);
        }
    }
    wxString patternLabel(int number) const {
        const auto& p=doc_->patterns()[std::size_t(number)];
        return wxString::From8BitData(p.slot().data(),p.slot().size())+wxString::FromUTF8(" · ")+wxString::From8BitData(p.name.data(),p.name.size());
    }
    static void show(Choice& c,const std::vector<int>& values,const wxArrayString& labels,int value) {
        std::vector<int> all=values;wxArrayString items=labels;
        if(std::find(all.begin(),all.end(),value)==all.end()) {all.push_back(value);items.Add(wxString::Format(wxS("Existing value (%d)"),value));}
        // Labels are fixed for given values; pattern names force a rebuild by clearing values.
        if(all!=c.values || c.control->GetCount()!=items.size()) {c.control->Set(items);c.values=all;}
        c.control->SetSelection(int(std::find(all.begin(),all.end(),value)-all.begin()));
    }
    void report(const std::string& message) {
        if(error_) {error_(message);return;}
        const auto value=wxString::FromUTF8(message);
        CallAfter([this,value]{if(!IsBeingDeleted()) wxMessageBox(value,"Global settings",wxOK|wxICON_ERROR,this);});
    }
    template<class Edit> void apply(Edit edit,const wxString& message) {
        if(!doc_ || updating_) return;
        try {
            if(edit()) {update();if(changed_) changed_();if(activity_) activity_((message+wxString::FromUTF8(". Save an ESX copy to keep the change.")).utf8_string());}
            else update();
        } catch(const std::exception& e) {report(e.what());update();}
    }
    // Value of a choice, or nothing for the "Existing value" item (kept as is).
    static std::optional<int> chosen(const Choice& c,bool valid) {
        const int item=c.control->GetSelection();
        if(item<0 || std::size_t(item)>=c.values.size() || !valid) return std::nullopt;
        return c.values[std::size_t(item)];
    }
    wxStaticText* heading(wxSizer* sizer,const char* title) {
        auto* h=new wxStaticText(content(),wxID_ANY,wxString::FromUTF8(title));h->SetFont(h->GetFont().Bold());
        sizer->Add(h,0,wxTOP|wxBOTTOM,8);return h;
    }
    wxFlexGridSizer* grid(wxSizer* sizer) {
        auto* g=new wxFlexGridSizer(4,6,12);g->AddGrowableCol(1);g->AddGrowableCol(3);sizer->Add(g,0,wxEXPAND|wxBOTTOM,6);return g;
    }
    void add(wxFlexGridSizer* g,const wxString& caption,wxWindow* control,const wxString& tip) {
        auto* l=new wxStaticText(content(),wxID_ANY,caption);l->SetToolTip(tip);control->SetToolTip(tip);control->SetName(caption);
        g->Add(l,0,wxALIGN_CENTER_VERTICAL);g->Add(control,1,(dynamic_cast<wxCheckBox*>(control)?0:wxEXPAND)|wxALIGN_CENTER_VERTICAL);
    }
    wxChoice* choice() {auto* c=new wxChoice(content(),wxID_ANY);c->SetMinSize(wxSize(FromDIP(90),-1));return c;}
public:
    explicit GlobalPanel(wxWindow* parent):ScrollPanel(parent) {
        using G=esx::GlobalParameter;
        SetName("Global settings");auto* body=content();
        auto* outer=new wxBoxSizer(wxVERTICAL);auto* s=new wxBoxSizer(wxVERTICAL);
        auto* intro=new wxStaticText(content(),wxID_ANY,wxString::FromUTF8("Instrument settings stored in the ESX file (ESX-1 Global mode)."));
        intro->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));s->Add(intro,0,wxBOTTOM,4);
        struct Item {G parameter;const char* caption;const char* tip;};
        const std::vector<std::pair<const char*,std::vector<Item>>> sections{
            {"General",{{G::MemoryProtect,"Memory Protect","Memory protection: prevents writing patterns and songs on the instrument."},
                         {G::ArpControl,"Arpeggiator","Ribbon controller direction for the arpeggiator: Normal or Reverse."},
                         {G::AudioInMode,"Audio In","Audio input: L channel only (mono) or stereo."}}},
            {"MIDI",{{G::MidiClock,"Clock","Synchronization: internal, external or automatic clock."},
                     {G::PitchBendRange,"Pitch Bend","Pitch bend range in semitones, from −12 to +12."},
                     {G::Keyboard1Channel,"Keyboard 1 channel","MIDI channel of the Keyboard 1 part (also the global channel)."},
                     {G::Keyboard2Channel,"Keyboard 2 channel","MIDI channel of the Keyboard 2 part."},
                     {G::DrumChannel,"Drum channel","MIDI channel of Drum, Stretch, Slice and Audio In."},
                     {G::NoteEnable,"Notes","Receives and transmits note messages."},
                     {G::SysExEnable,"System Exclusive","Receives and transmits System Exclusive messages."},
                     {G::ControlChangeEnable,"Control Change","Receives and transmits control changes."},
                     {G::ProgramChangeEnable,"Program Change","Receives and transmits program changes."}}}};
        for(const auto& [title,items]:sections) {
            heading(s,title);auto* g=grid(s);
            for(const auto& item:items) {
                const auto i=std::size_t(item.parameter);const auto parameter=item.parameter;
                if(isCheck(parameter)) {
                    checks_[i]=new wxCheckBox(content(),wxID_ANY,"");add(g,wxString::FromUTF8(item.caption),checks_[i],wxString::FromUTF8(item.tip));
                    checks_[i]->Bind(wxEVT_CHECKBOX,[this,parameter,i](wxCommandEvent&){
                        const bool on=checks_[i]->GetValue();
                        apply([&]{return doc_->setGlobalParameter(parameter,on?1:0);},checks_[i]->GetName()+(on?" on":" off"));
                    });
                } else {
                    parameters_[i].control=choice();add(g,wxString::FromUTF8(item.caption),parameters_[i].control,wxString::FromUTF8(item.tip));
                    parameters_[i].control->Bind(wxEVT_CHOICE,[this,parameter,i](wxCommandEvent&){
                        const auto range=esx::globalParameterRange(parameter);const auto value=chosen(parameters_[i],true);
                        if(!value || *value<range.first || *value>range.second) {update();return;}
                        apply([&]{return doc_->setGlobalParameter(parameter,*value);},parameters_[i].control->GetName()+": "+parameterLabel(parameter,*value));
                    });
                }
            }
        }
        heading(s,"Part MIDI notes");
        {auto* g=grid(s);
         for(int i=0;i<esx::globalDrumNotes;++i) {
             notes_[std::size_t(i)].control=choice();
             const auto part=wxString::FromUTF8(esx::globalDrumNotePart(i));
             add(g,part,notes_[std::size_t(i)].control,wxString::FromUTF8("MIDI note that plays and records the part ")+part+".");
             notes_[std::size_t(i)].control->SetName("Note "+part);
             notes_[std::size_t(i)].control->Bind(wxEVT_CHOICE,[this,i,part](wxCommandEvent&){
                 const auto value=chosen(notes_[std::size_t(i)],true);if(!value || *value>127) {update();return;}
                 apply([&]{return doc_->setGlobalDrumNote(i,*value);},"Note for "+part+": "+noteName(*value));
             });
         }}
        heading(s,"Control Change");
        {auto* g=grid(s);
         for(int i=0;i<esx::globalControls;++i) {
             controls_[std::size_t(i)].control=choice();
             const auto name=wxString::FromUTF8(esx::globalControlName(i));
             add(g,name,controls_[std::size_t(i)].control,wxString::FromUTF8("Control change number of ")+name+wxString::FromUTF8(" (1–5, 7–31, 33–37, 39–95)."));
             controls_[std::size_t(i)].control->SetName("CC "+name);
             controls_[std::size_t(i)].control->Bind(wxEVT_CHOICE,[this,i,name](wxCommandEvent&){
                 const auto value=chosen(controls_[std::size_t(i)],true);if(!value || !esx::globalControlNumberValid(*value)) {update();return;}
                 apply([&]{return doc_->setGlobalControlNumber(i,*value);},name+wxString::Format(wxS(": CC %d"),*value));
             });
         }}
        heading(s,"Pattern Set");
        {auto* row=new wxBoxSizer(wxHORIZONTAL);
         row->Add(new wxStaticText(content(),wxID_ANY,"Group"),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);
         group_choice_=new wxChoice(content(),wxID_ANY);group_choice_->SetName("Pattern Set group");
         for(int i=1;i<=8;++i) group_choice_->Append(wxString::Format(wxS("%d (positions %d–%d)"),i,(i-1)*16+1,i*16));
         group_choice_->SetSelection(0);
         group_choice_->SetToolTip(wxString::FromUTF8("The 8 groups of 16 keys of the Pattern Set: holding Pattern Set, each step key recalls its assigned pattern."));
         group_choice_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){group_=std::max(0,group_choice_->GetSelection());update();});
         row->Add(group_choice_,0);s->Add(row,0,wxBOTTOM,6);
         auto* g=grid(s);
         for(int k=0;k<16;++k) {
             keys_[std::size_t(k)].control=choice();
             add(g,wxString::Format(wxS("Key %d"),k+1),keys_[std::size_t(k)].control,wxString::Format(wxS("Pattern recalled by step key %d in the chosen group."),k+1));
             keys_[std::size_t(k)].control->SetName(wxString::Format(wxS("Pattern Set key %d"),k+1));
             keys_[std::size_t(k)].control->Bind(wxEVT_CHOICE,[this,k](wxCommandEvent&){
                 const int slot=group_*16+k;const auto value=chosen(keys_[std::size_t(k)],true);if(!value || *value>255) {update();return;}
                 apply([&]{return doc_->setPatternSetPattern(slot,*value);},wxString::Format(wxS("Pattern Set %d, key %d: "),group_+1,k+1)+patternLabel(*value));
             });
         }}
        outer->Add(s,1,wxEXPAND|wxALL,16);body->SetSizer(outer);refit();
        update();
    }
    void callbacks(std::function<void()> changed,std::function<void(const std::string&)> error={},std::function<void(const std::string&)> activity={}) {
        changed_=std::move(changed);error_=std::move(error);activity_=std::move(activity);
    }
    void refresh(esx::Document* doc) {
        if(doc_!=doc) {doc_=doc;patternLabels_.clear();}
        update();
    }
    int group() const {return group_;}
    void update() {
        updating_=true;
        const bool valid=doc_!=nullptr;
        for(auto* child:content()->GetChildren()) if(dynamic_cast<wxControl*>(child) && !dynamic_cast<wxStaticText*>(child)) child->Enable(valid);
        if(!valid) {updating_=false;return;}
        for(int i=0;i<esx::globalParameterCount;++i) {
            const auto parameter=static_cast<esx::GlobalParameter>(i);const int value=doc_->globalParameter(parameter);
            if(checks_[std::size_t(i)]) {checks_[std::size_t(i)]->SetValue(value!=0);continue;}
            const auto range=esx::globalParameterRange(parameter);std::vector<int> values;wxArrayString labels;
            for(int v=range.first;v<=range.second;++v) {values.push_back(v);labels.Add(parameterLabel(parameter,v));}
            show(parameters_[std::size_t(i)],values,labels,value);
        }
        std::vector<int> notes;wxArrayString noteLabels;for(int n=0;n<128;++n) {notes.push_back(n);noteLabels.Add(noteName(n));}
        for(int i=0;i<esx::globalDrumNotes;++i) show(notes_[std::size_t(i)],notes,noteLabels,doc_->globalDrumNote(i));
        std::vector<int> ccs;wxArrayString ccLabels;for(int c=0;c<128;++c) if(esx::globalControlNumberValid(c)) {ccs.push_back(c);ccLabels.Add(wxString::Format(wxS("CC %d"),c));}
        for(int i=0;i<esx::globalControls;++i) show(controls_[std::size_t(i)],ccs,ccLabels,doc_->globalControlNumber(i));
        std::vector<wxString> patterns;for(int p=0;p<int(doc_->patterns().size());++p) patterns.push_back(patternLabel(p));
        std::vector<int> numbers;wxArrayString patternItems;for(int p=0;p<int(patterns.size());++p) {numbers.push_back(p);patternItems.Add(patterns[std::size_t(p)]);}
        if(patterns!=patternLabels_) {for(auto& k:keys_) k.values.clear();patternLabels_=patterns;}
        group_choice_->SetSelection(group_);
        for(int k=0;k<16;++k) show(keys_[std::size_t(k)],numbers,patternItems,doc_->patternSetPattern(group_*16+k));
        updating_=false;
    }
};
