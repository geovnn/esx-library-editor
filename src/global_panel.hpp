#pragma once
#include "esx.hpp"
#include <wx/wx.h>
#include <wx/scrolwin.h>
#include <array>
#include <functional>
#include <string>
#include <vector>

// Global settings of the ESX-1 (TABLE13): general switches, MIDI, the drum
// note numbers, the control change map and the Pattern Set. Every change is
// one undo step in the document history.
class GlobalPanel final : public wxScrolledWindow {
    esx::Document* doc_=nullptr;
    bool updating_=false;
    int group_=0;
    // A choice listing values; a trailing "Valore esistente" item shows raw out-of-range values.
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
            case G::MidiClock: {static const char* clocks[]={"Interno","Esterno","Auto"};return clocks[value];}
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
        if(std::find(all.begin(),all.end(),value)==all.end()) {all.push_back(value);items.Add(wxString::Format(wxS("Valore esistente (%d)"),value));}
        // Labels are fixed for given values; pattern names force a rebuild by clearing values.
        if(all!=c.values || c.control->GetCount()!=items.size()) {c.control->Set(items);c.values=all;}
        c.control->SetSelection(int(std::find(all.begin(),all.end(),value)-all.begin()));
    }
    void report(const std::string& message) {
        if(error_) {error_(message);return;}
        const auto value=wxString::FromUTF8(message);
        CallAfter([this,value]{if(!IsBeingDeleted()) wxMessageBox(value,"Impostazioni globali",wxOK|wxICON_ERROR,this);});
    }
    template<class Edit> void apply(Edit edit,const wxString& message) {
        if(!doc_ || updating_) return;
        try {
            if(edit()) {update();if(changed_) changed_();if(activity_) activity_((message+wxString::FromUTF8(". Salva una copia ESX per conservare la modifica.")).utf8_string());}
            else update();
        } catch(const std::exception& e) {report(e.what());update();}
    }
    // Value of a choice, or nothing for the "Valore esistente" item (kept as is).
    static std::optional<int> chosen(const Choice& c,bool valid) {
        const int item=c.control->GetSelection();
        if(item<0 || std::size_t(item)>=c.values.size() || !valid) return std::nullopt;
        return c.values[std::size_t(item)];
    }
    wxStaticText* heading(wxSizer* sizer,const char* title) {
        auto* h=new wxStaticText(this,wxID_ANY,wxString::FromUTF8(title));h->SetFont(h->GetFont().Bold());
        sizer->Add(h,0,wxTOP|wxBOTTOM,8);return h;
    }
    wxFlexGridSizer* grid(wxSizer* sizer) {
        auto* g=new wxFlexGridSizer(4,6,12);g->AddGrowableCol(1);g->AddGrowableCol(3);sizer->Add(g,0,wxEXPAND|wxBOTTOM,6);return g;
    }
    void add(wxFlexGridSizer* g,const wxString& caption,wxWindow* control,const wxString& tip) {
        auto* l=new wxStaticText(this,wxID_ANY,caption);l->SetToolTip(tip);control->SetToolTip(tip);control->SetName(caption);
        g->Add(l,0,wxALIGN_CENTER_VERTICAL);g->Add(control,1,(dynamic_cast<wxCheckBox*>(control)?0:wxEXPAND)|wxALIGN_CENTER_VERTICAL);
    }
    wxChoice* choice() {auto* c=new wxChoice(this,wxID_ANY);c->SetMinSize(wxSize(FromDIP(90),-1));return c;}
public:
    explicit GlobalPanel(wxWindow* parent):wxScrolledWindow(parent,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxVSCROLL) {
        using G=esx::GlobalParameter;
        SetName("Impostazioni globali");SetScrollRate(0,12);
        auto* outer=new wxBoxSizer(wxVERTICAL);auto* s=new wxBoxSizer(wxVERTICAL);
        auto* intro=new wxStaticText(this,wxID_ANY,wxString::FromUTF8("Impostazioni dello strumento salvate nel file ESX (Global mode della ESX-1)."));
        intro->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));s->Add(intro,0,wxBOTTOM,4);
        struct Item {G parameter;const char* caption;const char* tip;};
        const std::vector<std::pair<const char*,std::vector<Item>>> sections{
            {"Generale",{{G::MemoryProtect,"Memory protect","Protezione della memoria: impedisce di scrivere pattern e song sullo strumento."},
                         {G::ArpControl,"Arpeggiatore","Direzione del ribbon controller per l'arpeggiatore: Normal o Reverse."},
                         {G::AudioInMode,"Audio In","Ingresso audio: solo canale L (mono) o stereo."}}},
            {"MIDI",{{G::MidiClock,"Clock","Sincronizzazione: clock interno, esterno o automatico."},
                     {G::PitchBendRange,"Pitch bend","Estensione del pitch bend in semitoni, da −12 a +12."},
                     {G::Keyboard1Channel,"Canale Keyboard 1","Canale MIDI della parte Keyboard 1 (anche canale globale)."},
                     {G::Keyboard2Channel,"Canale Keyboard 2","Canale MIDI della parte Keyboard 2."},
                     {G::DrumChannel,"Canale Drum","Canale MIDI di Drum, Stretch, Slice e Audio In."},
                     {G::NoteEnable,"Note","Riceve e trasmette i messaggi di nota."},
                     {G::SysExEnable,"System exclusive","Riceve e trasmette i messaggi System Exclusive."},
                     {G::ControlChangeEnable,"Control change","Riceve e trasmette i control change."},
                     {G::ProgramChangeEnable,"Program change","Riceve e trasmette i program change."}}}};
        for(const auto& [title,items]:sections) {
            heading(s,title);auto* g=grid(s);
            for(const auto& item:items) {
                const auto i=std::size_t(item.parameter);const auto parameter=item.parameter;
                if(isCheck(parameter)) {
                    checks_[i]=new wxCheckBox(this,wxID_ANY,"");add(g,wxString::FromUTF8(item.caption),checks_[i],wxString::FromUTF8(item.tip));
                    checks_[i]->Bind(wxEVT_CHECKBOX,[this,parameter,i](wxCommandEvent&){
                        const bool on=checks_[i]->GetValue();
                        apply([&]{return doc_->setGlobalParameter(parameter,on?1:0);},checks_[i]->GetName()+(on?" attivo":" disattivato"));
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
        heading(s,"Note MIDI delle parti");
        {auto* g=grid(s);
         for(int i=0;i<esx::globalDrumNotes;++i) {
             notes_[std::size_t(i)].control=choice();
             const auto part=wxString::FromUTF8(esx::globalDrumNotePart(i));
             add(g,part,notes_[std::size_t(i)].control,wxString::FromUTF8("Nota MIDI che suona e registra la parte ")+part+".");
             notes_[std::size_t(i)].control->SetName("Nota "+part);
             notes_[std::size_t(i)].control->Bind(wxEVT_CHOICE,[this,i,part](wxCommandEvent&){
                 const auto value=chosen(notes_[std::size_t(i)],true);if(!value || *value>127) {update();return;}
                 apply([&]{return doc_->setGlobalDrumNote(i,*value);},"Nota di "+part+": "+noteName(*value));
             });
         }}
        heading(s,"Control change");
        {auto* g=grid(s);
         for(int i=0;i<esx::globalControls;++i) {
             controls_[std::size_t(i)].control=choice();
             const auto name=wxString::FromUTF8(esx::globalControlName(i));
             add(g,name,controls_[std::size_t(i)].control,wxString::FromUTF8("Numero di control change di ")+name+wxString::FromUTF8(" (1–5, 7–31, 33–37, 39–95)."));
             controls_[std::size_t(i)].control->SetName("CC "+name);
             controls_[std::size_t(i)].control->Bind(wxEVT_CHOICE,[this,i,name](wxCommandEvent&){
                 const auto value=chosen(controls_[std::size_t(i)],true);if(!value || !esx::globalControlNumberValid(*value)) {update();return;}
                 apply([&]{return doc_->setGlobalControlNumber(i,*value);},name+wxString::Format(wxS(": CC %d"),*value));
             });
         }}
        heading(s,"Pattern set");
        {auto* row=new wxBoxSizer(wxHORIZONTAL);
         row->Add(new wxStaticText(this,wxID_ANY,"Gruppo"),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);
         group_choice_=new wxChoice(this,wxID_ANY);group_choice_->SetName("Gruppo del pattern set");
         for(int i=1;i<=8;++i) group_choice_->Append(wxString::Format(wxS("%d (posizioni %d–%d)"),i,(i-1)*16+1,i*16));
         group_choice_->SetSelection(0);
         group_choice_->SetToolTip(wxString::FromUTF8("Gli 8 gruppi di 16 tasti del Pattern Set: tenendo premuto Pattern Set, ogni tasto step richiama il pattern assegnato."));
         group_choice_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){group_=std::max(0,group_choice_->GetSelection());update();});
         row->Add(group_choice_,0);s->Add(row,0,wxBOTTOM,6);
         auto* g=grid(s);
         for(int k=0;k<16;++k) {
             keys_[std::size_t(k)].control=choice();
             add(g,wxString::Format(wxS("Tasto %d"),k+1),keys_[std::size_t(k)].control,wxString::Format(wxS("Pattern richiamato dal tasto step %d nel gruppo scelto."),k+1));
             keys_[std::size_t(k)].control->SetName(wxString::Format(wxS("Pattern set tasto %d"),k+1));
             keys_[std::size_t(k)].control->Bind(wxEVT_CHOICE,[this,k](wxCommandEvent&){
                 const int slot=group_*16+k;const auto value=chosen(keys_[std::size_t(k)],true);if(!value || *value>255) {update();return;}
                 apply([&]{return doc_->setPatternSetPattern(slot,*value);},wxString::Format(wxS("Pattern set %d, tasto %d: "),group_+1,k+1)+patternLabel(*value));
             });
         }}
        outer->Add(s,1,wxEXPAND|wxALL,16);SetSizer(outer);FitInside();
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
        for(auto* child:GetChildren()) if(dynamic_cast<wxControl*>(child) && !dynamic_cast<wxStaticText*>(child)) child->Enable(valid);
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
