#pragma once
#include "wave_view.hpp"
#include <wx/scrolwin.h>
#include <wx/listctrl.h>
#include <wx/spinctrl.h>

// Owns no audio backend or document: both have the containing editor's lifetime.
class SlicePanel final : public wxScrolledWindow {
    esx::Document& doc_;
    int number_,selected_=0;
    bool refreshing_=false;
    std::size_t floor_,limit_;
    WaveView* wave_;
    wxListCtrl* list_;
    wxSpinCtrl *start_,*end_,*point_,*steps_;
    wxButton *range_,*split_,*merge_,*create_,*play_,*stop_,*undo_,*redo_,*duration_;
    wxStaticText* info_;
    std::function<void()> changed_,stopAudio_;
    std::function<void(const std::vector<std::uint8_t>&,double)> playAudio_;
    const esx::Sample& sample() const {
        const auto& samples=doc_.samples();
        const auto it=std::find_if(samples.begin(),samples.end(),[this](const auto& s){return s.number==number_;});
        if(it==samples.end()) throw std::runtime_error("Campione non trovato.");
        return *it;
    }
    void mutate(const std::function<bool()>& action,bool record=true) {
        if(stopAudio_) stopAudio_();
        try {if(action()) {if(record) limit_=doc_.undoDepth();if(changed_) changed_();}}
        catch(const std::exception& e) {wxMessageBox(wxString::FromUTF8(e.what()),"Editor slice",wxOK|wxICON_ERROR,this);}
        refresh();
    }
    bool confirmRemap(bool split) {
        if(stopAudio_) stopAudio_();
        const auto refs=doc_.previewSliceRemap(number_,selected_,split);
        if(refs.empty()) return true;
        wxDialog dialog(this,wxID_ANY,"Riferimenti alle slice",wxDefaultPosition,wxSize(560,350),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
        auto* box=new wxBoxSizer(wxVERTICAL);
        auto* intro=new wxStaticText(&dialog,wxID_ANY,"Queste parti seguiranno la nuova numerazione:");box->Add(intro,0,wxALL,12);
        auto* refsList=new wxListCtrl(&dialog,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxLC_REPORT|wxLC_SINGLE_SEL);
        refsList->AppendColumn("Pattern",wxLIST_FORMAT_LEFT,190);refsList->AppendColumn("Parte",wxLIST_FORMAT_LEFT,120);
        refsList->AppendColumn("Prima",wxLIST_FORMAT_LEFT,70);refsList->AppendColumn("Dopo",wxLIST_FORMAT_LEFT,70);
        for(const auto& ref:refs) {
            const auto& pattern=doc_.patterns()[ref.pattern];
            const long row=refsList->InsertItem(refsList->GetItemCount(),wxString::FromUTF8(pattern.slot()+" "+pattern.name));
            refsList->SetItem(row,1,wxString::FromUTF8(esx::patternStepRowName(ref.row)));
            refsList->SetItem(row,2,wxString::Format(wxS("%d"),ref.before+1));refsList->SetItem(row,3,wxString::Format(wxS("%d"),ref.after+1));
        }
        box->Add(refsList,1,wxEXPAND|wxLEFT|wxRIGHT,12);
        box->Add(dialog.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,12);
        dialog.SetSizer(box);dialog.SetMinSize(wxSize(500,260));dialog.CentreOnParent();return dialog.ShowModal()==wxID_OK;
    }
    void audition() {
        if(stopAudio_) stopAudio_();
        try {
            const auto slices=doc_.sampleSlices(sample());
            if(selected_<0 || std::size_t(selected_)>=slices.size()) return;
            const auto region=slices[selected_];
            if(!region.length || std::uint64_t(region.start)+region.length>sample().frames) throw std::runtime_error("Confini della slice non validi.");
            esx::WavAudio audio{sample().rate,1,{}};audio.pcm.reserve(region.length);
            for(std::uint32_t i=0;i<region.length;++i) audio.pcm.push_back(doc_.amplitude(sample(),region.start+i,0));
            if(playAudio_) playAudio_(audio.encodePreview(sample().level),double(region.length)/sample().rate);
        } catch(const std::exception& e) {wxMessageBox(wxString::FromUTF8(e.what()),"Ascolto slice",wxOK|wxICON_ERROR,this);}
    }
public:
    SlicePanel(wxWindow* parent,esx::Document& doc,int number,std::function<void()> changed={},
               std::function<void(const std::vector<std::uint8_t>&,double)> play={},std::function<void()> stop={})
        :wxScrolledWindow(parent,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxVSCROLL),doc_(doc),number_(number),floor_(doc.undoDepth()),limit_(floor_),changed_(std::move(changed)),stopAudio_(std::move(stop)),playAudio_(std::move(play)) {
        if(sample().channels!=1) throw std::runtime_error("Le slice richiedono un campione mono.");
        SetScrollRate(0,12);auto* box=new wxBoxSizer(wxVERTICAL);
        info_=new wxStaticText(this,wxID_ANY,"");info_->SetName("Informazioni slice");box->Add(info_,0,wxEXPAND|wxBOTTOM,8);
        wave_=new WaveView(this);wave_->SetName("Forma d'onda delle slice");box->Add(wave_,0,wxEXPAND|wxBOTTOM,4);
        wave_->editMarkers([this]{if(stopAudio_) stopAudio_();},[this](std::uint32_t a,std::uint32_t z){mutate([&]{return doc_.setSampleSliceRange(number_,selected_,a,z);});},{},[this]{audition();});
        box->Add(wave_->navigation(this),0,wxEXPAND|wxBOTTOM,8);
        list_=new wxListCtrl(this,wxID_ANY,wxDefaultPosition,wxSize(-1,130),wxLC_REPORT|wxLC_SINGLE_SEL);list_->SetName("Slice del campione");
        list_->AppendColumn("Slice",wxLIST_FORMAT_LEFT,65);list_->AppendColumn("Inizio",wxLIST_FORMAT_RIGHT,100);list_->AppendColumn("Fine inclusa",wxLIST_FORMAT_RIGHT,110);list_->AppendColumn("Durata (ms)",wxLIST_FORMAT_RIGHT,115);list_->AppendColumn("Step",wxLIST_FORMAT_RIGHT,70);
        box->Add(list_,0,wxEXPAND|wxBOTTOM,8);
        list_->Bind(wxEVT_LIST_ITEM_SELECTED,[this](wxListEvent& e){if(!refreshing_) {if(stopAudio_) stopAudio_();selected_=int(e.GetIndex());refresh();}});
        list_->Bind(wxEVT_LIST_ITEM_ACTIVATED,[this](wxListEvent&){audition();});
        auto button=[&](wxSizer* row,const char* title,const char* name,auto action) {
            auto* control=new wxButton(this,wxID_ANY,wxString::FromUTF8(title));control->SetName(wxString::FromUTF8(name));
            control->Bind(wxEVT_BUTTON,[action](wxCommandEvent&){action();});row->Add(control,0,wxRIGHT,5);return control;
        };
        auto spin=[&](wxSizer* row,const char* title,const char* name) {
            row->Add(new wxStaticText(this,wxID_ANY,wxString::FromUTF8(title)),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,4);
            auto* control=new wxSpinCtrl(this,wxID_ANY,"",wxDefaultPosition,wxSize(115,-1),wxSP_ARROW_KEYS,0,int(sample().frames)-1,0);
            control->SetName(wxString::FromUTF8(name));row->Add(control,0,wxRIGHT,8);return control;
        };
        auto* rangeRow=new wxBoxSizer(wxHORIZONTAL);start_=spin(rangeRow,"Inizio","Inizio slice");end_=spin(rangeRow,"Fine","Fine slice");
        range_=button(rangeRow,"Applica confini","Applica confini slice",[this]{mutate([&]{return doc_.setSampleSliceRange(number_,selected_,start_->GetValue(),end_->GetValue());});});
        box->Add(rangeRow,0,wxBOTTOM,6);
        auto* splitRow=new wxBoxSizer(wxHORIZONTAL);point_=spin(splitRow,"Dividi al frame","Punto di divisione slice");
        point_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!refreshing_) wave_->position(double(point_->GetValue())/std::max<std::uint32_t>(1,sample().frames-1));});
        split_=button(splitRow,"Dividi","Dividi slice",[this]{if(confirmRemap(true)) mutate([&]{return doc_.splitSampleSlice(number_,selected_,point_->GetValue());});});
        merge_=button(splitRow,"Unisci successiva","Unisci slice",[this]{if(confirmRemap(false)) mutate([&]{return doc_.mergeSampleSlices(number_,selected_);});});
        box->Add(splitRow,0,wxBOTTOM,6);
        auto* durationRow=new wxBoxSizer(wxHORIZONTAL);steps_=spin(durationRow,"Durata in step","Durata Slice in step");steps_->SetRange(1,128);
        duration_=button(durationRow,"Applica durata","Applica durata slice",[this]{mutate([&]{return doc_.setSampleSliceSteps(number_,steps_->GetValue());});});
        create_=button(durationRow,"Crea prima slice","Crea prima slice",[this]{mutate([&]{return doc_.createSampleSlices(number_,steps_->GetValue());});});
        box->Add(durationRow,0,wxBOTTOM,8);
        auto* actions=new wxBoxSizer(wxHORIZONTAL);
        play_=button(actions,"Ascolta","Ascolta slice",[this]{audition();});stop_=button(actions,"Ferma","Ferma slice",[this]{if(stopAudio_) stopAudio_();});
        actions->AddStretchSpacer();
        undo_=button(actions,"Annulla","Annulla modifica slice",[this]{undo(false);});redo_=button(actions,"Ripristina","Ripristina modifica slice",[this]{undo(true);});
        box->Add(actions,0,wxEXPAND|wxBOTTOM,8);
        auto* hint=new wxStaticText(this,wxID_ANY,wxString::FromUTF8("Clic sull'onda: seleziona e posiziona il taglio. Spazio o doppio clic nella lista: ascolta.\nTrascina Inizio/Fine; frecce ±1 frame, Maiusc ±10. Unisci include l'eventuale intervallo tra le slice.\nLe modifiche sono immediate e annullabili. Salva una copia ESX dalla finestra principale."));
        hint->SetFont(hint->GetFont().Smaller());box->Add(hint,0,wxEXPAND);SetSizer(box);refresh();
    }
    bool canUndo() const {return doc_.canUndo() && doc_.undoDepth()>floor_;}
    bool canRedo() const {return doc_.canRedo() && doc_.undoDepth()<limit_;}
    void undo(bool redo) {if(redo?canRedo():canUndo()) mutate([&]{return redo?doc_.redo():doc_.undo();},false);}
    void refresh() {
        refreshing_=true;const auto& s=sample();const auto slices=doc_.sampleSlices(s);
        selected_=slices.empty()?-1:std::clamp(selected_,0,int(slices.size())-1);
        info_->SetLabel(wxString::FromUTF8(s.slot()+" "+s.name)+wxString::Format(wxS(" · %zu slice · %u Hz · %u frame"),slices.size(),s.rate,s.frames));
        list_->DeleteAllItems();bool valid=true;
        for(std::size_t i=0;i<slices.size();++i) {
            const auto& region=slices[i];const auto end=std::uint64_t(region.start)+region.length;
            const auto row=list_->InsertItem(long(i),wxString::Format(wxS("%zu"),i+1));list_->SetItem(row,1,wxString::Format(wxS("%u"),region.start));
            list_->SetItem(row,2,region.length?wxString::Format(wxS("%llu"),static_cast<unsigned long long>(end-1)):wxString::FromUTF8("—"));
            list_->SetItem(row,3,wxString::Format(wxS("%.3f"),1000.*region.length/s.rate));list_->SetItem(row,4,region.step>=0?wxString::Format(wxS("%d"),region.step+1):wxString::FromUTF8("—"));
            if(!region.length || end>s.frames || (i>0 && region.start<std::uint64_t(slices[i-1].start)+slices[i-1].length)) valid=false;
        }
        valid=valid && s.slices<=128;
        const bool selected=selected_>=0 && valid;
        wave_->set(doc_,s,true);
        if(selected) {
            const auto& region=slices[selected_];const auto end=region.start+region.length-1;
            start_->SetValue(int(region.start));end_->SetValue(int(end));point_->SetRange(int(region.start+(region.length>1?1:0)),int(end));point_->SetValue(int(region.start+region.length/2));
            wave_->sliceRegions(slices,selected_,[this](std::uint32_t frame){
                const auto regions=doc_.sampleSlices(sample());
                for(std::size_t i=0;i<regions.size();++i) if(frame>=regions[i].start && std::uint64_t(frame)<std::uint64_t(regions[i].start)+regions[i].length) {
                    if(stopAudio_) stopAudio_();selected_=int(i);refresh();point_->SetValue(int(frame));break;
                }
            });
            wave_->position(double(point_->GetValue())/std::max<std::uint32_t>(1,s.frames-1));
            list_->SetItemState(selected_,wxLIST_STATE_SELECTED,wxLIST_STATE_SELECTED);list_->EnsureVisible(selected_);
        } else {
            // No editable range when there is no slice or malformed source data.
            wave_->sliceRegions({},-1,[](std::uint32_t){});
        }
        start_->Enable(selected);end_->Enable(selected);range_->Enable(selected);point_->Enable(selected);
        split_->Enable(selected && s.slices<128 && slices[selected_].length>1);
        merge_->Enable(selected && std::size_t(selected_+1)<slices.size());
        play_->Enable(selected);stop_->Enable(selected);duration_->Enable(selected);create_->Enable(!s.slice);
        const int steps=doc_.sampleSliceSteps(s);steps_->SetValue(steps>=1 && steps<=128?steps:16);
        undo_->Enable(canUndo());redo_->Enable(canRedo());
        refreshing_=false;Layout();FitInside();
    }
};
