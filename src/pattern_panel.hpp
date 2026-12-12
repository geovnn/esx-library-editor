#pragma once
#include "esx.hpp"
#include <wx/wx.h>
#include <wx/dataview.h>
#include <wx/scrolwin.h>
#include <wx/srchctrl.h>
#include <functional>
#include <cmath>

class PatternPanel final : public wxPanel {
    esx::Document* doc_=nullptr;
    std::optional<int> selected_;
    int part_=0;
    bool updating_=false,committing_=false,nameDirty_=false,tempoDirty_=false;
    wxSearchCtrl* search_;
    wxChoice *bank_,*sample_;
    wxDataViewListCtrl *list_,*parts_;
    wxTextCtrl *name_,*tempo_;
    wxStaticText *slot_,*length_,*partLabel_,*detail_;
    wxButton *listen_,*show_;
    wxTimer timer_;
    std::vector<int> visible_,choices_;
    std::function<void()> changed_,stopPreview_;
    std::function<void(int)> audition_,showSample_;
    std::function<bool()> playing_;
    std::function<void(const std::string&)> error_;
    static wxString text(const std::string& value) {return wxString::From8BitData(value.data(),value.size());}
    static wxString bpm(double value) {auto s=wxString::Format(wxS("%.1f"),value);s.Replace(".",",");return s;}
    static wxStaticText* label(wxWindow* parent,const wxString& value) {return new wxStaticText(parent,wxID_ANY,value);}
    const esx::Sample* findSample(int number) const {
        if(doc_) for(const auto& s:doc_->samples()) if(s.number==number) return &s;
        return nullptr;
    }
    static wxString slot(int number) {esx::Sample s;s.number=number;s.channels=number>=256?2:1;return text(s.slot());}
    wxString assigned(int number) const {
        if(number==65535) return "Off";
        if(number>=384) return wxString::Format(wxS("Valore esistente (%d)"),number);
        const auto* s=findSample(number);return slot(number)+wxString::FromUTF8(" · ")+(s?text(s->name):"Slot vuoto");
    }
    wxString status(int part) const {
        const auto& pattern=doc_->patterns()[*selected_];const int n=pattern.assignments[part];
        const int master=esx::patternStereoMaster(pattern,part);
        if(master>=0) return "Non suona: stereo su "+text(esx::patternPartName(master));
        if(n==65535) return "Off";
        const auto* sample=findSample(n);
        if(!sample) return n<384?"Campione mancante":"Riferimento non riconosciuto";
        if(!esx::patternSampleCompatible(part,*sample)) return "Campione esistente non compatibile";
        if(sample->channels==2 && part!=0 && part!=2 && part!=11) return "Stereo: la parte usa solo L";
        return sample->channels==2?"Stereo":"Mono";
    }
    void halt() {timer_.Stop();if(stopPreview_) stopPreview_();listen_->SetLabel("Ascolta campione");}
    void updatePart() {
        halt();updating_=true;sample_->Clear();choices_.clear();
        const bool valid=doc_ && selected_.has_value();const esx::Sample* current=nullptr;
        if(valid) {
            const auto& pattern=doc_->patterns()[*selected_];const int raw=pattern.assignments[part_];
            current=findSample(raw);partLabel_->SetLabel("Campione per "+text(esx::patternPartName(part_)));
            auto add=[&](int number,const wxString& title){choices_.push_back(number);return sample_->Append(title);};
            int selected=add(-1,"Off");
            for(const auto& s:doc_->samples()) if(esx::patternSampleCompatible(part_,s)) {
                const int item=add(s.number,assigned(s.number));if(s.number==raw) selected=item;
            }
            if(raw!=65535 && (raw>=384 || !current || !esx::patternSampleCompatible(part_,*current))) selected=add(raw,"Esistente: "+assigned(raw));
            sample_->SetSelection(selected);
            wxString help=status(part_);
            if(part_==11 || part_==12) help+=". Scegli un campione con Stretch step attivo.";
            if(part_==13) help+=". Scegli un campione mono Slice.";
            detail_->SetLabel(help);detail_->SetToolTip(help);
        } else {partLabel_->SetLabel("Campione della parte");detail_->SetLabel(wxString::FromUTF8("—"));}
        sample_->Enable(valid);listen_->Enable(current!=nullptr);show_->Enable(current!=nullptr);updating_=false;
    }
    void updateInspector() {
        halt();updating_=true;parts_->DeleteAllItems();nameDirty_=tempoDirty_=false;
        const bool valid=doc_ && selected_.has_value();name_->Enable(valid);tempo_->Enable(valid);
        if(valid) {
            const auto& p=doc_->patterns()[*selected_];slot_->SetLabel(text(p.slot()));name_->ChangeValue(text(p.name));tempo_->ChangeValue(bpm(p.tempo));
            length_->SetLabel(wxString::Format(wxS("%d battute"),p.bars));
            for(int part=0;part<14;++part) {
                const int n=p.assignments[part];const auto* s=findSample(n);wxVector<wxVariant> row;
                row.push_back(text(esx::patternPartName(part)));row.push_back(n<384?slot(n):n==65535?"Off":wxString::Format(wxS("%d"),n));
                row.push_back(s?text(s->name):n==65535?wxString::FromUTF8("—"):"Mancante");row.push_back(status(part));parts_->AppendItem(row);
            }
            parts_->SelectRow(part_);
        } else {slot_->SetLabel("");name_->ChangeValue("Nessun pattern selezionato");tempo_->ChangeValue("");length_->SetLabel(wxString::FromUTF8("—"));}
        updating_=false;updatePart();GetSizer()->Layout();
    }
    void filter() {
        updating_=true;list_->DeleteAllItems();visible_.clear();
        const int bank=bank_->GetSelection();const auto query=search_->GetValue().Lower();
        if(doc_) for(const auto& p:doc_->patterns()) {
            if(bank>0 && p.number/64!=bank-1) continue;
            if(!query.empty() && !text(p.slot()).Lower().Contains(query) && !text(p.name).Lower().Contains(query)) continue;
            visible_.push_back(p.number);wxVector<wxVariant> row;
            row.push_back(text(p.slot()));row.push_back(text(p.name));row.push_back(bpm(p.tempo));row.push_back(wxString::Format(wxS("%d"),p.bars));
            list_->AppendItem(row);
        }
        if(!selected_ || std::find(visible_.begin(),visible_.end(),*selected_)==visible_.end()) selected_=visible_.empty()?std::optional<int>{}:std::optional<int>{visible_.front()};
        if(selected_) {
            const auto row=static_cast<unsigned>(std::find(visible_.begin(),visible_.end(),*selected_)-visible_.begin());
            list_->SelectRow(row);list_->EnsureVisible(list_->RowToItem(row));
        }
        updating_=false;updateInspector();
    }
public:
    explicit PatternPanel(wxWindow* parent):wxPanel(parent),timer_(this) {
        auto* main=new wxBoxSizer(wxHORIZONTAL);auto* browser=new wxPanel(this);auto* left=new wxBoxSizer(wxVERTICAL);auto* filters=new wxBoxSizer(wxHORIZONTAL);
        search_=new wxSearchCtrl(browser,wxID_ANY);search_->SetName("Ricerca pattern");search_->SetDescriptiveText("Cerca nome o slot pattern");search_->ShowCancelButton(true);
        wxArrayString banks;for(const char* b:{"Tutti i banchi","Banco A","Banco B","Banco C","Banco D"}) banks.Add(b);
        bank_=new wxChoice(browser,wxID_ANY,wxDefaultPosition,wxDefaultSize,banks);bank_->SetSelection(0);bank_->SetName("Filtro banco pattern");
        filters->Add(search_,1,wxRIGHT,8);filters->Add(bank_);left->Add(filters,0,wxEXPAND|wxBOTTOM,10);
        list_=new wxDataViewListCtrl(browser,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxDV_ROW_LINES|wxBORDER_THEME);list_->SetName("Elenco pattern");list_->SetMinSize(wxSize(0,0));
        for(const auto& c:std::vector<std::pair<wxString,int>>{{"Slot",65},{"Nome",170},{"BPM",75},{"Battute",65}}) list_->AppendTextColumn(c.first,wxDATAVIEW_CELL_INERT,c.second);
        left->Add(list_,1,wxEXPAND);browser->SetSizer(left);browser->SetMinSize(wxSize(0,0));main->Add(browser,1,wxEXPAND|wxRIGHT,14);
        auto* inspector=new wxScrolledWindow(this,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxVSCROLL);inspector->SetMinSize(FromDIP(wxSize(320,0)));inspector->SetScrollRate(0,12);
        auto* right=new wxBoxSizer(wxVERTICAL);auto* title=new wxBoxSizer(wxHORIZONTAL);
        slot_=label(inspector,"");slot_->SetFont(slot_->GetFont().Bold());title->Add(slot_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);
        name_=new wxTextCtrl(inspector,wxID_ANY,"",wxDefaultPosition,wxDefaultSize,wxTE_PROCESS_ENTER|wxBORDER_NONE);name_->SetMaxLength(8);name_->SetName("Nome pattern");name_->SetFont(name_->GetFont().Bold().MakeLarger());name_->SetMinSize(wxSize(0,-1));title->Add(name_,1,wxALIGN_CENTER_VERTICAL);right->Add(title,0,wxEXPAND|wxBOTTOM,12);
        auto* properties=new wxBoxSizer(wxHORIZONTAL);properties->Add(label(inspector,"BPM"),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);
        tempo_=new wxTextCtrl(inspector,wxID_ANY,"",wxDefaultPosition,FromDIP(wxSize(80,-1)),wxTE_PROCESS_ENTER);tempo_->SetName("Tempo pattern");tempo_->SetToolTip(wxString::FromUTF8("20,0–300,0 BPM, un decimale. Invio o cambio focus confermano; Esc annulla."));
        properties->Add(tempo_,0,wxRIGHT,15);length_=label(inspector,"");properties->Add(length_,0,wxALIGN_CENTER_VERTICAL);right->Add(properties,0,wxBOTTOM,14);
        parts_=new wxDataViewListCtrl(inspector,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxDV_ROW_LINES|wxBORDER_THEME);parts_->SetName("Parti del pattern");parts_->SetMinSize(wxSize(0,320));
        for(const auto& c:std::vector<std::pair<wxString,int>>{{"Parte",95},{"Slot",60},{"Campione",110},{"Stato",220}}) parts_->AppendTextColumn(c.first,wxDATAVIEW_CELL_INERT,c.second);
        right->Add(parts_,0,wxEXPAND|wxBOTTOM,10);partLabel_=label(inspector,"Campione della parte");right->Add(partLabel_,0,wxBOTTOM,5);
        sample_=new wxChoice(inspector,wxID_ANY);sample_->SetName("Campione assegnato alla parte");sample_->SetMinSize(wxSize(0,-1));right->Add(sample_,0,wxEXPAND|wxBOTTOM,8);
        detail_=new wxStaticText(inspector,wxID_ANY,"",wxDefaultPosition,wxDefaultSize,wxST_ELLIPSIZE_END);detail_->SetMinSize(wxSize(0,-1));right->Add(detail_,0,wxEXPAND|wxBOTTOM,10);
        auto* actions=new wxBoxSizer(wxHORIZONTAL);listen_=new wxButton(inspector,wxID_ANY,"Ascolta campione",wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);show_=new wxButton(inspector,wxID_ANY,"Mostra in Campioni",wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);
        listen_->SetName("Ascolto campione della parte");show_->SetName("Apri campione della parte");
        listen_->SetToolTip("Ascolta il campione con i suoi marker, loop e Play level; senza parametri della parte o effetti del pattern.");
        actions->Add(listen_,0,wxRIGHT,8);actions->Add(show_);right->Add(actions,0,wxEXPAND);inspector->SetSizer(right);main->Add(inspector,0,wxEXPAND);
        auto* outer=new wxBoxSizer(wxVERTICAL);outer->Add(main,1,wxEXPAND|wxALL,16);SetSizer(outer);
        browser->Bind(wxEVT_SIZE,[browser,filters](wxSizeEvent& e){const bool narrow=e.GetSize().x<browser->FromDIP(340);filters->SetOrientation(narrow?wxVERTICAL:wxHORIZONTAL);auto* item=filters->GetItem(std::size_t(0));item->SetFlag(narrow?wxEXPAND|wxBOTTOM:wxRIGHT);item->SetProportion(narrow?0:1);browser->Layout();e.Skip();});
        search_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!updating_ && commit()) filter();});
        search_->Bind(wxEVT_SEARCH_CANCEL,[this](wxCommandEvent&){search_->SetValue("");});
        bank_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){if(commit()) filter();});
        list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[this](wxDataViewEvent&){if(updating_) return;const int row=list_->GetSelectedRow();if(row<0 || row>=int(visible_.size())) return;const int target=visible_[row];if(commit()) {selected_=target;part_=0;filter();}});
        list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,[this](wxDataViewEvent&){name_->SetFocus();name_->SelectAll();});
        parts_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[this](wxDataViewEvent&){if(updating_) return;const int row=parts_->GetSelectedRow();if(row>=0 && row<14) {part_=row;updatePart();}});
        name_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!updating_) nameDirty_=true;});tempo_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!updating_) tempoDirty_=true;});
        for(auto* field:{name_,tempo_}) {
            field->Bind(wxEVT_TEXT_ENTER,[this](wxCommandEvent&){commit();});
            field->Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){commit();e.Skip();});
            field->Bind(wxEVT_KEY_DOWN,[this,field](wxKeyEvent& e){if(e.GetKeyCode()==WXK_ESCAPE && doc_ && selected_) {if(field==name_) {nameDirty_=false;field->ChangeValue(text(doc_->patterns()[*selected_].name));}else {tempoDirty_=false;field->ChangeValue(bpm(doc_->patterns()[*selected_].tempo));}}else e.Skip();});
        }
        sample_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){
            if(updating_ || !doc_ || !selected_) return;const int index=sample_->GetSelection();if(index<0 || index>=int(choices_.size())) return;
            const int number=choices_[index],target=*selected_,part=part_;if(number==doc_->patterns()[target].assignments[part] || !commit()) return;
            try {halt();if(doc_->setPatternSample(target,part,number)) {updateInspector();if(changed_) changed_();}}
            catch(const std::exception& e){report(e.what());updateInspector();}
        });
        listen_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){if(!doc_ || !selected_) return;const int n=doc_->patterns()[*selected_].assignments[part_];if(!commit()) return;if(playing_ && playing_()) {halt();return;}if(!findSample(n)) return;try {if(audition_) audition_(n);if(playing_ && playing_()) {listen_->SetLabel("Ferma");timer_.Start(100);}}catch(const std::exception& e){halt();report(e.what());}});
        show_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){if(!selected_ || !doc_) return;const int n=doc_->patterns()[*selected_].assignments[part_];if(commit() && findSample(n) && showSample_) {halt();showSample_(n);}});
        Bind(wxEVT_TIMER,[this](wxTimerEvent&){if(!playing_ || !playing_()) {timer_.Stop();listen_->SetLabel("Ascolta campione");}});
        updateInspector();
    }
    void callbacks(std::function<void()> changed,std::function<void(int)> audition,std::function<void()> stop,std::function<bool()> playing,std::function<void(int)> show,std::function<void(const std::string&)> error={}) {
        changed_=std::move(changed);audition_=std::move(audition);stopPreview_=std::move(stop);playing_=std::move(playing);showSample_=std::move(show);
        error_=std::move(error);
    }
    void refresh(esx::Document* doc) {
        if(doc_!=doc) {doc_=doc;selected_.reset();part_=0;nameDirty_=tempoDirty_=false;updating_=true;search_->ChangeValue("");bank_->SetSelection(0);updating_=false;}
        filter();
    }
    bool commit() {
        if(committing_ || updating_ || !doc_ || !selected_ || (!nameDirty_ && !tempoDirty_)) return true;
        const auto previous=doc_->patterns()[*selected_];committing_=true;
        try {
            int tenths=0;
            if(nameDirty_) {const auto v=name_->GetValue().utf8_string();if(v.empty() || v.size()>8 || v.find_first_not_of(' ')==std::string::npos || std::any_of(v.begin(),v.end(),[](unsigned char c){return c<32 || c>126;})) throw std::runtime_error("Nome pattern: da 1 a 8 caratteri stampabili senza accenti.");}
            if(tempoDirty_) {
                auto input=tempo_->GetValue();input.Trim(true).Trim(false);input.Replace(",",".");double value=0;
                if(!input.ToCDouble(&value) || !std::isfinite(value) || value<20 || value>300 || std::abs(value*10-std::round(value*10))>.00001) throw std::runtime_error("Tempo: da 20,0 a 300,0 BPM, con un solo decimale.");
                tenths=static_cast<int>(std::lround(value*10));
            }
            bool changed=false;if(nameDirty_) changed=doc_->renamePattern(*selected_,name_->GetValue().utf8_string());if(tempoDirty_) changed=doc_->setPatternTempo(*selected_,tenths)||changed;
            nameDirty_=tempoDirty_=false;if(changed) {filter();if(changed_) changed_();}committing_=false;return true;
        } catch(const std::exception& e) {nameDirty_=tempoDirty_=false;name_->ChangeValue(text(previous.name));tempo_->ChangeValue(bpm(previous.tempo));committing_=false;report(e.what());return false;}
    }
    void report(const std::string& message) {if(error_) {error_(message);return;}const auto value=wxString::FromUTF8(message);CallAfter([this,value]{if(!IsBeingDeleted()) wxMessageBox(value,"Pattern",wxOK|wxICON_ERROR,this);});}
};
