#pragma once
#include "esx.hpp"
#include "step_grid.hpp"
#include <wx/wx.h>
#include <wx/dataview.h>
#include <wx/scrolwin.h>
#include <wx/srchctrl.h>
#include <wx/splitter.h>
#include <wx/dcbuffer.h>
#include <wx/wrapsizer.h>
#include <array>
#include <memory>
#include <functional>
#include <cmath>

class PatternPanel final : public wxPanel {
    esx::Document* doc_=nullptr;
    std::optional<int> selected_;
    int part_=0;
    bool updating_=false,committing_=false,nameDirty_=false,tempoDirty_=false;
    wxSearchCtrl* search_;
    wxChoice* bank_;
    wxDataViewListCtrl* list_;
    wxTextCtrl *name_,*tempo_;
    wxStaticText* slot_;
    // Pattern parameters in display order; each choice lists the valid range,
    // plus a trailing "Valore esistente" entry for out-of-range raw values.
    static constexpr esx::PatternParameter parameterOrder_[8]={esx::PatternParameter::Length,esx::PatternParameter::Beat,esx::PatternParameter::LastStep,
        esx::PatternParameter::Swing,esx::PatternParameter::RollType,esx::PatternParameter::FxChain,esx::PatternParameter::ArpScale,esx::PatternParameter::ArpCenterNote};
    wxChoice* parameters_[8]{};
    wxStaticText* soloNote_{};
    wxScrolledWindow* sequencer_{};
    StepGrid* steps_{};
    // Note editor for the focused sequencer step: note (Keyboard) and gate
    // (Keyboard, Audio In), beside the Sequencer title.
    wxStaticText* stepInfo_{};wxChoice *stepNote_{},*stepGate_{};
    // Sound parameters of the selected sequencer row (0..15), in the inspector.
    // Sliders commit when released or after a pause, so that one drag is one
    // undo step; choices and check boxes commit at once.
    struct ParamControl {
        esx::PartParameter parameter{};wxStaticText *caption{},*value{};wxSlider* slider{};wxChoice* choice{};wxCheckBox* check{};
        std::vector<int> values; // choice item -> raw value
    };
    std::array<ParamControl,esx::partParameterCount> params_{};
    std::vector<std::pair<wxStaticText*,std::vector<int>>> paramGroups_;
    wxStaticText* partTitle_{};
    // Slice number of Drum and Keyboard parts: items -1 (All) and 0-based slices.
    wxStaticText* sliceCaption_{};wxChoice* sliceChoice_{};std::vector<int> sliceValues_;
    // Motion sequence shown in the lane under the sequencer: slots in the
    // order of motionChoice_ items.
    wxChoice* motionChoice_{};std::vector<int> motionSlots_;wxButton *motionAdd_{},*motionRemove_{};std::optional<int> motionPattern_;
    wxScrolledWindow* inspector_{};
    int paramRow_=0;
    // A slider value not yet written: a part parameter (effect < 0) or an effect Edit.
    struct PendingParameter {int pattern,row;esx::PartParameter parameter;int value;int effect=-1;esx::EffectParameter effectParameter=esx::EffectParameter::Edit1;};
    // Pattern effects FX1..FX3 in the inspector.
    struct EffectControls {wxChoice* type{};wxStaticText *caption1{},*caption2{},*value1{},*value2{};wxSlider *edit1{},*edit2{};wxCheckBox* motion{};};
    std::array<EffectControls,esx::patternEffectCount> effects_{};
    std::optional<PendingParameter> pendingParameter_;
    struct CallbackTimer final : wxTimer {std::function<void()> fire;void Notify() override {if(fire) fire();}};
    CallbackTimer parameterTimer_;
    // Preferred height of the sequencer pane; the pattern list takes the rest.
    int sequencerHeight_=0;bool userSashDrag_=false;
    // One sequencer row per sample part: name, warning mark (only when the
    // assignment needs attention), sample chooser, listen and show buttons.
    struct PartRow {
        wxWindow* panel{};wxStaticText *name{},*note{};wxChoice* sample{};wxButton *listen{},*show{};
        std::vector<int> choices;wxArrayString labels;wxString noteText;
    };
    std::array<PartRow,14> rows_{};
    wxPanel* partsBox_{};
    int playingPart_=-1;
    bool transparentRows_=false,sashPlaced_=false;
    wxTimer timer_,patternTimer_; // part audition, pattern playhead
    wxButton* patternPlay_{};
    wxCheckBox* patternLoop_{};
    wxSlider* tubeGain_{};
    wxStaticText* patternPosition_{};
    bool patternPlaying_=false;
    std::function<std::optional<std::string>()> externalStatus_;
    wxStaticText* backendNote_{};
    wxString nativePlaybackTooltip_;
    std::function<void(int,bool)> startPattern_;
    std::function<void()> stopPattern_;
    std::function<int()> patternStep_;
    std::function<void(int)> updatePattern_;

    std::vector<int> visible_;
    std::optional<esx::PatternData> patternClipboard_;
    std::optional<esx::PartData> partClipboard_;
    std::function<void()> changed_,stopPreview_;
    std::function<void(int)> audition_,showSample_;
    std::function<bool()> playing_;
    std::function<void(const std::string&)> error_,activity_;
    static wxString text(const std::string& value) {return wxString::From8BitData(value.data(),value.size());}
    static wxString bpm(double value) {auto s=wxString::Format(wxS("%.1f"),value);s.Replace(".",",");return s;}
    static wxStaticText* label(wxWindow* parent,const wxString& value) {return new wxStaticText(parent,wxID_ANY,value);}
    static wxStaticText* label(wxWindow* parent,const wxString& value,int size,bool bold=false,bool muted=false) {
        auto* item=new wxStaticText(parent,wxID_ANY,value);
        auto font=item->GetFont();if(size>0) font.SetPointSize(size);if(bold) font=font.Bold();
        item->SetFont(font);
        if(muted) item->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
        return item;
    }
    void notifyActivity(const std::string& message) const {if(activity_) activity_(message);}
    static wxString noteName(int note) {
        static const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        return wxString::Format(wxS("%s%d (%d)"),names[note%12],note/12-1,note);
    }
    static wxString parameterValueLabel(esx::PatternParameter parameter,int value) {
        using P=esx::PatternParameter;
        static const char* beats[]={"16","32","8Tri","16Tri"};
        static const char* chains[]={"Nessuna","1 → 2","2 → 3","1 → 2 → 3"};
        static const char* scales[]={"Chromatic","Ionian","Dorian","Phrygian","Lydian","Mixolydian","Aeolian","Locrian","Major Blues","minor Blues","Diminish",
            "Combination Diminish","Major Pentatonic","minor Pentatonic","Raga Bhairav","Raga Gamanasrama","Raga Todi","Spanish","Gypsy","Arabian","Egyptian",
            "Hawaiian","Bali Island Pelog","Japanese Miyakobushi","Ryukyu","Wholetone","m3rd Interval","M3rd Interval","4th Interval","5th Interval","Octave Interval"};
        switch(parameter) {
            case P::Length: return value==1?wxString("1 battuta"):wxString::Format(wxS("%d battute"),value);
            case P::Beat: return beats[value];
            case P::RollType: return wxString::Format(wxS("%d"),value+2);
            case P::Swing: return wxString::Format(wxS("%d%%"),value);
            case P::FxChain: return wxString::FromUTF8(chains[value]);
            case P::LastStep: return wxString::Format(wxS("%d"),value);
            case P::ArpScale: return scales[value];
            case P::ArpCenterNote: return noteName(value);
        }
        return {};
    }
    void updateParameters() {
        const bool valid=doc_ && selected_.has_value();
        for(int i=0;i<8;++i) {
            auto* choice=parameters_[i];const auto parameter=parameterOrder_[i];const auto range=esx::patternParameterRange(parameter);
            choice->Clear();
            if(!valid) {choice->Disable();continue;}
            for(int v=range.first;v<=range.second;++v) choice->Append(parameterValueLabel(parameter,v));
            const int value=doc_->patternParameter(static_cast<std::size_t>(*selected_),parameter);
            if(value>=range.first && value<=range.second) choice->SetSelection(value-range.first);
            else choice->SetSelection(choice->Append(wxString::Format(wxS("Valore esistente (%d)"),parameter==esx::PatternParameter::Swing?value-50:parameter==esx::PatternParameter::LastStep?value-1:parameter==esx::PatternParameter::RollType?value:value)));
            choice->Enable();
        }
    }
    void updateStatus() {
        wxString note;
        if(doc_ && selected_) {
            const auto index=static_cast<std::size_t>(*selected_);
            if(doc_->patternSoloMode(index)) {
                wxString soloed;
                for(int part=0;part<esx::patternStatusParts;++part) if(doc_->patternPartSoloed(index,part)) soloed+=(soloed.empty()?"":", ")+text(esx::patternStatusPartName(part));
                note=wxString::FromUTF8("Pattern salvato in modalità Solo (")+(soloed.empty()?wxString::FromUTF8("nessuna parte"):soloed)+wxString::FromUTF8("): il mute non è modificabile.");
            }
        }
        if(soloNote_->GetLabel()!=note || soloNote_->IsShown()==note.empty()) {soloNote_->SetLabel(note);soloNote_->Show(!note.empty());soloNote_->GetParent()->Layout();}
    }
    bool changeSteps(int row,const esx::PatternSteps& next,const std::string& message) {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            if(doc_->setPatternSteps(static_cast<std::size_t>(*selected_),row,next)) {
                if(changed_) changed_();notifyActivity(message+" Salva una copia ESX per conservare la modifica.");
            }
            updateStepEditor();return true;
        }catch(const std::exception& e){report(e.what());steps_->Refresh();return false;}
    }
    bool changeNotes(int row,const std::vector<esx::PatternStepEdit>& edits,const std::string& message) {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            if(doc_->editPatternSteps(static_cast<std::size_t>(*selected_),row,edits)) {
                if(changed_) changed_();notifyActivity(message+" Salva una copia ESX per conservare la modifica.");
            }
            steps_->Refresh();updateStepEditor();return true;
        }catch(const std::exception& e){report(e.what());steps_->Refresh();updateStepEditor();return false;}
    }
    bool clearStepBlock(esx::StepBlockRegion region) {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            if(doc_->clearPatternStepBlock(std::size_t(*selected_),region)) {
                if(changed_) changed_();notifyActivity("Step selezionati cancellati. Un solo Annulla ripristina il blocco.");
            }
            steps_->Refresh();updateStepEditor();return true;
        }catch(const std::exception& e){report(e.what());return false;}
    }
    bool pasteStepBlock(int row,int step,const esx::StepBlock& block) {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            if(doc_->pastePatternStepBlock(std::size_t(*selected_),row,step,block)) {if(changed_) changed_();}
            steps_->Refresh();updateStepEditor();return true;
        }catch(const std::exception& e){report(e.what());return false;}
    }
    void updateStepEditor() {
        if(!stepInfo_) return;
        const bool valid=doc_ && selected_.has_value();const int row=steps_->focusRow(),index=steps_->focusedStepIndex();
        const auto block=steps_->blockRegion();const bool multiple=steps_->hasBlockSelection() && (block.firstRow!=block.lastRow || block.firstStep!=block.lastStep);
        const bool notes=valid && esx::patternRowHasNotes(row),gates=valid && esx::patternRowHasGates(row),editable=gates && steps_->focusedStepEditable() && !multiple;
        wxString info;
        if(!valid) info=wxString::FromUTF8("Nessun pattern selezionato");
        else if(multiple) {
            int columns=0;const auto& pattern=doc_->patterns()[std::size_t(*selected_)];
            for(int s=block.firstStep;s<=block.lastStep;++s) if(s/16<pattern.bars && s%16<pattern.lastStep) ++columns;
            info=wxString::Format(wxS("Blocco: %d righe × %d step"),block.lastRow-block.firstRow+1,columns);
        }
        else if(!gates) info=wxString::FromUTF8("Nota e gate: scegli uno step Keyboard o Audio In");
        else {
            const auto step=doc_->patternStep(static_cast<std::size_t>(*selected_),row,index);
            info=wxString::Format(wxS("%s · battuta %d · step %d%s"),text(esx::patternStepRowName(row)),index/esx::patternStepsPerPage+1,index%esx::patternStepsPerPage+1,
                !editable?wxString::FromUTF8(" (mascherato)"):step.on?wxString():wxString::FromUTF8(" (spento)"));
            if(stepNote_->GetSelection()!=(notes?step.note:wxNOT_FOUND)) stepNote_->SetSelection(notes?step.note:wxNOT_FOUND);
            if(stepGate_->GetSelection()!=step.gate) stepGate_->SetSelection(step.gate);
        }
        if(!gates) {stepNote_->SetSelection(wxNOT_FOUND);stepGate_->SetSelection(wxNOT_FOUND);}
        if(stepInfo_->GetLabel()!=info) {stepInfo_->SetLabel(info);stepInfo_->GetParent()->Layout();}
        stepNote_->Enable(notes && editable);stepGate_->Enable(editable);
    }
    void chooseStepNote() {
        if(!doc_ || !selected_ || stepNote_->GetSelection()==wxNOT_FOUND) return;
        const int row=steps_->focusRow(),index=steps_->focusedStepIndex(),note=stepNote_->GetSelection();
        if(!esx::patternRowHasNotes(row) || !steps_->focusedStepEditable()) {updateStepEditor();return;}
        // Choosing a note places it: the step is switched on.
        changeNotes(row,{{index,true,note,{}}},esx::patternStepRowName(row)+": step "+std::to_string(index+1)+", nota "+esx::patternNoteName(note)+".");
    }
    void chooseStepGate() {
        if(!doc_ || !selected_ || stepGate_->GetSelection()==wxNOT_FOUND) return;
        const int row=steps_->focusRow(),index=steps_->focusedStepIndex(),gate=stepGate_->GetSelection();
        if(!esx::patternRowHasGates(row) || !steps_->focusedStepEditable()) {updateStepEditor();return;}
        changeNotes(row,{{index,{},{},gate}},esx::patternStepRowName(row)+": step "+std::to_string(index+1)+", gate "+esx::patternGateLabel(gate)+".");
    }
    static const char* parameterTitle(esx::PartParameter p) {
        using P=esx::PartParameter;
        switch(p) {
            case P::Pitch: return "Pitch";case P::Glide: return "Glide";case P::StartPoint: return "Start point";case P::Level: return "Livello";
            case P::Pan: return "Pan";case P::Reverse: return "Reverse";case P::Roll: return "Roll";case P::FilterType: return "Tipo";
            case P::Cutoff: return "Cutoff";case P::Resonance: return "Risonanza";case P::EgIntensity: return "EG int.";case P::AmpEg: return "Amp EG";
            case P::EgTime: return "EG time";case P::ModType: return "Forma";case P::ModDest: return "Destinazione";case P::ModSpeed: return "Velocità";
            case P::ModDepth: return "Profondità";case P::BpmSync: return "Sincro BPM";case P::FxSend: return "Mandata FX";case P::FxSelect: return "Effetto";
            case P::MotionStatus: return "Motion";
        }
        return "";
    }
    static const char* parameterTip(esx::PartParameter p) {
        using P=esx::PartParameter;
        switch(p) {
            case P::Pitch: return "Intonazione del campione: 0 = originale.";
            case P::Glide: return "Portamento fra le note della Keyboard (Off o 1–127).";
            case P::StartPoint: return "Punto di partenza del campione.";
            case P::Level: return "Volume della parte.";
            case P::Pan: return "Posizione stereo: L, C (centro) o R.";
            case P::Reverse: return "Riproduce il campione al contrario.";
            case P::Roll: return "Ripete la parte a colpi rapidi (tipo di roll nei parametri del pattern).";
            case P::FilterType: return "Tipo di filtro: passa basso, passa alto, passa banda o passa banda+.";
            case P::Cutoff: return "Frequenza di taglio del filtro.";
            case P::Resonance: return "Risonanza del filtro.";
            case P::EgIntensity: return "Quanto l'inviluppo apre (positivo) o chiude (negativo) il filtro.";
            case P::AmpEg: return "Gate: il suono dura quanto la nota. EG: il suono decade secondo EG time.";
            case P::EgTime: return "Durata dell'inviluppo.";
            case P::ModType: return "Forma dell'LFO di modulazione, o l'inviluppo (EG).";
            case P::ModDest: return "Parametro modulato.";
            case P::ModSpeed: return "Velocità della modulazione.";
            case P::ModDepth: return "Profondità della modulazione: 0 = nessuna.";
            case P::BpmSync: return "Sincronizza la velocità della modulazione al tempo del pattern.";
            case P::FxSend: return "Invia la parte all'effetto scelto.";
            case P::FxSelect: return "Effetto che riceve la parte.";
            case P::MotionStatus: return "Riproduzione della motion sequence della parte: Off, Smooth (valori raccordati) o TrigHold (valore tenuto a ogni step).";
        }
        return "";
    }
    static wxString signedText(int value) {return value>0?wxString::Format(wxS("+%d"),value):value<0?wxString::FromUTF8("−")+wxString::Format(wxS("%d"),-value):wxString("0");}
    static wxString parameterValueText(esx::PartParameter p,int value) {
        using P=esx::PartParameter;
        switch(p) {
            case P::Pitch: case P::EgIntensity: case P::ModDepth: return signedText(value-64);
            case P::Pan: return value==64?wxString("C"):value<64?wxString::Format(wxS("L%d"),64-value):wxString::Format(wxS("R%d"),value-64);
            case P::Glide: return value==0?wxString("Off"):wxString::Format(wxS("%d"),value);
            default: return wxString::Format(wxS("%d"),value);
        }
    }
    static wxString parameterChoiceLabel(esx::PartParameter p,int value) {
        using P=esx::PartParameter;
        static const char* filters[]={"LPF (passa basso)","HPF (passa alto)","BPF (passa banda)","BPF+"};
        static const char* shapes[]={"Dente di sega","Quadra","Triangolo","S&H","EG"};
        static const char* targets[]={"Pitch","Cutoff","Amp","Pan"};
        static const char* motion[]={"Off","Smooth","TrigHold"};
        switch(p) {
            case P::FilterType: return filters[value];
            case P::AmpEg: return value?"EG":"Gate";
            case P::ModType: return shapes[value];
            case P::ModDest: return targets[value];
            case P::FxSelect: return wxString::Format(wxS("FX%d"),value+1);
            case P::MotionStatus: return motion[value];
            default: return wxString::Format(wxS("%d"),value);
        }
    }
    static bool sliderParameter(esx::PartParameter p) {
        using P=esx::PartParameter;
        return p==P::Pitch || p==P::Glide || p==P::StartPoint || p==P::Level || p==P::Pan || p==P::Cutoff || p==P::Resonance || p==P::EgIntensity || p==P::EgTime || p==P::ModSpeed || p==P::ModDepth;
    }
    static bool checkParameter(esx::PartParameter p) {
        using P=esx::PartParameter;return p==P::Reverse || p==P::Roll || p==P::BpmSync || p==P::FxSend;
    }
    void updatePartParameters() {
        if(!partTitle_) return;
        const bool valid=doc_ && selected_.has_value();const int row=paramRow_;
        const auto title=valid?wxString::FromUTF8("Parte · ")+text(esx::patternStepRowName(row)):wxString("Parte");
        if(partTitle_->GetLabel()!=title) partTitle_->SetLabel(title);
        bool layout=false;
        for(auto& c:params_) {
            const bool has=valid && esx::patternPartHasParameter(row,c.parameter);
            wxWindow* control=c.slider?static_cast<wxWindow*>(c.slider):c.choice?static_cast<wxWindow*>(c.choice):static_cast<wxWindow*>(c.check);
            if(control->IsShown()!=has) {c.caption->Show(has);control->Show(has);c.value->Show(has);layout=true;}
            if(!has) continue;
            const int value=doc_->patternPartParameter(static_cast<std::size_t>(*selected_),row,c.parameter);
            if(c.slider) {
                if(pendingParameter_ && pendingParameter_->effect<0 && pendingParameter_->row==row && pendingParameter_->parameter==c.parameter) continue; // being dragged
                if(c.slider->GetValue()!=value) c.slider->SetValue(value);
                c.value->SetLabel(parameterValueText(c.parameter,value));
            } else if(c.check) {
                c.check->SetValue(value!=0);
            } else {
                const auto range=esx::patternPartParameterRange(row,c.parameter);
                std::vector<int> values;wxArrayString labels;
                for(int v=range.first;v<=range.second;++v) if(esx::patternPartParameterValid(row,c.parameter,v)) {values.push_back(v);labels.Add(parameterChoiceLabel(c.parameter,v));}
                if(std::find(values.begin(),values.end(),value)==values.end()) {values.push_back(value);labels.Add(wxString::Format(wxS("Valore esistente (%d)"),value));}
                if(values!=c.values) {c.choice->Set(labels);c.values=values;}
                c.choice->SetSelection(int(std::find(values.begin(),values.end(),value)-values.begin()));
            }
        }
        if(sliceChoice_) {
            const bool has=valid && esx::patternPartHasSlice(row);
            if(sliceChoice_->IsShown()!=has) {sliceCaption_->Show(has);sliceChoice_->Show(has);layout=true;}
            if(has) {
                const auto index=static_cast<std::size_t>(*selected_);
                const int value=doc_->patternPartSlice(index,row),count=doc_->patternPartSliceCount(index,row);
                std::vector<int> values{-1};wxArrayString labels;labels.Add("All");
                for(int s=0;s<count;++s) {values.push_back(s);labels.Add(wxString::Format(wxS("%d"),s+1));}
                // Kept as read: slices past the sample's end, or any number when no slice sample is assigned.
                if(std::find(values.begin(),values.end(),value)==values.end()) {values.push_back(value);labels.Add(count>0?wxString::Format(wxS("%d (non nel campione)"),value+1):wxString::Format(wxS("%d"),value+1));}
                if(values!=sliceValues_ || int(sliceChoice_->GetCount())!=int(labels.size())) {sliceChoice_->Set(labels);sliceValues_=values;}
                sliceChoice_->SetSelection(int(std::find(values.begin(),values.end(),value)-values.begin()));
                sliceChoice_->Enable(count>0);
            }
        }
        for(auto& [heading,members]:paramGroups_) {
            bool any=false;for(int i:members) any|=params_[std::size_t(i)].caption->IsShown();
            if(heading->IsShown()!=any) {heading->Show(any);layout=true;}
        }
        if(layout && inspector_) {inspector_->Layout();inspector_->FitInside();}
    }
    // Writes one part parameter as one undo step.
    bool writePartParameter(int pattern,int row,esx::PartParameter parameter,int value) {
        if(!doc_ || pattern<0 || std::size_t(pattern)>=doc_->patterns().size()) return false;
        try {
            if(doc_->setPatternPartParameter(static_cast<std::size_t>(pattern),row,parameter,value)) {
                const bool choice=!sliderParameter(parameter) && !checkParameter(parameter);
                const auto shown=checkParameter(parameter)?wxString(value?"attivo":"disattivato"):choice?parameterChoiceLabel(parameter,value):parameterValueText(parameter,value);
                const auto message=text(esx::patternStepRowName(row))+": "+wxString::FromUTF8(parameterTitle(parameter))+" "+shown+wxString::FromUTF8(". Salva una copia ESX per conservare la modifica.");
                if(changed_) changed_();notifyActivity(message.utf8_string());
            }
            return true;
        } catch(const std::exception& e) {report(e.what());updatePartParameters();return false;}
    }
    void flushPartParameter() {
        parameterTimer_.Stop();
        if(!pendingParameter_) return;
        const auto pending=*pendingParameter_;pendingParameter_.reset();
        if(pending.effect>=0) writeEffectParameter(pending.pattern,pending.effect,pending.effectParameter,pending.value);
        else writePartParameter(pending.pattern,pending.row,pending.parameter,pending.value);
    }
    void sliderMoved(std::size_t i) {
        if(updating_ || !doc_ || !selected_) return;
        auto& c=params_[i];const int value=c.slider->GetValue();c.value->SetLabel(parameterValueText(c.parameter,value));
        if(pendingParameter_ && (pendingParameter_->effect>=0 || pendingParameter_->pattern!=*selected_ || pendingParameter_->row!=paramRow_ || pendingParameter_->parameter!=c.parameter)) flushPartParameter();
        pendingParameter_=PendingParameter{*selected_,paramRow_,c.parameter,value};
        parameterTimer_.StartOnce(400);
    }
    void controlChanged(std::size_t i) {
        if(updating_ || !doc_ || !selected_ || !commit()) return;
        auto& c=params_[i];int value=0;
        if(c.check) value=c.check->GetValue()?1:0;
        else {const int item=c.choice->GetSelection();if(item<0 || std::size_t(item)>=c.values.size()) return;value=c.values[std::size_t(item)];}
        if(c.choice && !esx::patternPartParameterValid(paramRow_,c.parameter,value)) {updatePartParameters();return;} // "Valore esistente" kept as is
        writePartParameter(*selected_,paramRow_,c.parameter,value);
    }
    void chooseSlice() {
        if(updating_ || !doc_ || !selected_ || !commit()) return;
        const int item=sliceChoice_->GetSelection();const int row=paramRow_;
        if(item<0 || std::size_t(item)>=sliceValues_.size()) return;
        const int slice=sliceValues_[std::size_t(item)];
        const auto index=static_cast<std::size_t>(*selected_);
        if(slice>=doc_->patternPartSliceCount(index,row)) {updatePartParameters();return;} // existing value kept as is
        try {
            if(doc_->setPatternPartSlice(index,row,slice)) {
                const auto shown=slice<0?wxString("All"):wxString::Format(wxS("%d"),slice+1);
                if(changed_) changed_();
                notifyActivity((text(esx::patternStepRowName(row))+": slice "+shown+wxString::FromUTF8(". Salva una copia ESX per conservare la modifica.")).utf8_string());
            }
        } catch(const std::exception& e) {report(e.what());}
        updatePartParameters();
    }
    static wxString effectValueText(int type,int edit,int value) {
        return wxString::FromUTF8(esx::patternEffectEditText(type,edit,value)); // divisions and signed values as on the ESX-1
    }
    void updateEffects() {
        if(!effects_[0].type) return;
        const bool valid=doc_ && selected_.has_value();
        for(int fx=0;fx<esx::patternEffectCount;++fx) {
            auto& c=effects_[std::size_t(fx)];
            for(wxWindow* w:{static_cast<wxWindow*>(c.type),static_cast<wxWindow*>(c.edit1),static_cast<wxWindow*>(c.edit2),static_cast<wxWindow*>(c.motion)}) w->Enable(valid);
            if(!valid) {c.type->SetSelection(wxNOT_FOUND);c.value1->SetLabel("");c.value2->SetLabel("");c.motion->SetValue(false);continue;}
            const auto index=static_cast<std::size_t>(*selected_);
            const int type=doc_->patternEffectParameter(index,fx,esx::EffectParameter::Type);
            // Out-of-range types are shown and kept; their Edit names are unknown.
            const bool known=type<esx::patternEffectTypes;
            if(int(c.type->GetCount())>esx::patternEffectTypes) c.type->Delete(esx::patternEffectTypes);
            if(!known) c.type->Append(wxString::Format(wxS("Valore esistente (%d)"),type));
            c.type->SetSelection(known?type:esx::patternEffectTypes);
            c.caption1->SetLabel(known?wxString::FromUTF8(esx::patternEffectEditName(type,1)):wxString("Edit 1"));
            c.caption2->SetLabel(known?wxString::FromUTF8(esx::patternEffectEditName(type,2)):wxString("Edit 2"));
            const int pendingEdit=pendingParameter_ && pendingParameter_->effect==fx?(pendingParameter_->effectParameter==esx::EffectParameter::Edit1?1:2):0;
            for(int edit=1;edit<=2;++edit) {
                if(edit==pendingEdit) continue; // being dragged
                auto* slider=edit==1?c.edit1:c.edit2;auto* value=edit==1?c.value1:c.value2;
                const int v=std::min(127,doc_->patternEffectParameter(index,fx,edit==1?esx::EffectParameter::Edit1:esx::EffectParameter::Edit2));
                if(slider->GetValue()!=v) slider->SetValue(v);
                value->SetLabel(known?effectValueText(type,edit,v):wxString::Format(wxS("%d"),v));
            }
            c.motion->SetValue(doc_->patternEffectParameter(index,fx,esx::EffectParameter::Motion)!=0);
        }
    }
    bool writeEffectParameter(int pattern,int fx,esx::EffectParameter parameter,int value) {
        if(!doc_ || pattern<0 || std::size_t(pattern)>=doc_->patterns().size()) return false;
        try {
            const auto index=static_cast<std::size_t>(pattern);
            if(doc_->setPatternEffectParameter(index,fx,parameter,value)) {
                const int type=doc_->patternEffectParameter(index,fx,esx::EffectParameter::Type);
                wxString what;
                if(parameter==esx::EffectParameter::Type) what=wxString::FromUTF8("tipo ")+text(esx::patternEffectTypeName(value));
                else if(parameter==esx::EffectParameter::Motion) what=value?wxString::FromUTF8("motion sequence attiva"):wxString::FromUTF8("motion sequence disattivata");
                else {const int edit=parameter==esx::EffectParameter::Edit1?1:2;what=type<esx::patternEffectTypes?text(esx::patternEffectEditName(type,edit))+" "+effectValueText(type,edit,value):wxString::Format(wxS("Edit %d %d"),edit,value);}
                const auto message=wxString::Format(wxS("FX%d: "),fx+1)+what+wxString::FromUTF8(". Salva una copia ESX per conservare la modifica.");
                if(changed_) changed_();notifyActivity(message.utf8_string());
            }
            return true;
        } catch(const std::exception& e) {report(e.what());updateEffects();return false;}
    }
    void effectSliderMoved(int fx,int edit) {
        if(updating_ || !doc_ || !selected_) return;
        auto& c=effects_[std::size_t(fx)];auto* slider=edit==1?c.edit1:c.edit2;const int value=slider->GetValue();
        const int type=doc_->patternEffectParameter(static_cast<std::size_t>(*selected_),fx,esx::EffectParameter::Type);
        (edit==1?c.value1:c.value2)->SetLabel(type<esx::patternEffectTypes?effectValueText(type,edit,value):wxString::Format(wxS("%d"),value));
        const auto parameter=edit==1?esx::EffectParameter::Edit1:esx::EffectParameter::Edit2;
        if(pendingParameter_ && (pendingParameter_->effect!=fx || pendingParameter_->effectParameter!=parameter || pendingParameter_->pattern!=*selected_)) flushPartParameter();
        PendingParameter pending{*selected_,0,esx::PartParameter::Level,value};pending.effect=fx;pending.effectParameter=parameter;pendingParameter_=pending;
        parameterTimer_.StartOnce(400);
    }
    void effectChanged(int fx,esx::EffectParameter parameter) {
        if(updating_ || !doc_ || !selected_ || !commit()) return;
        auto& c=effects_[std::size_t(fx)];int value=0;
        if(parameter==esx::EffectParameter::Type) {value=c.type->GetSelection();if(value<0 || value>=esx::patternEffectTypes) {updateEffects();return;}}
        else value=c.motion->GetValue()?1:0;
        writeEffectParameter(*selected_,fx,parameter,value);
    }
    void buildEffects(wxWindow* inspector,wxSizer* right) {
        auto* title=label(inspector,"Effetti");title->SetFont(title->GetFont().Bold());right->Add(title,0,wxBOTTOM,6);
        wxArrayString types;for(int t=0;t<esx::patternEffectTypes;++t) types.Add(text(esx::patternEffectTypeName(t)));
        for(int fx=0;fx<esx::patternEffectCount;++fx) {
            auto& c=effects_[std::size_t(fx)];const auto name=wxString::Format(wxS("FX%d"),fx+1);
            auto* grid=new wxFlexGridSizer(3,4,6);grid->AddGrowableCol(1);
            auto* caption=label(inspector,name);caption->SetMinSize(wxSize(FromDIP(84),-1));caption->SetFont(caption->GetFont().Bold());
            c.type=new wxChoice(inspector,wxID_ANY,wxDefaultPosition,wxDefaultSize,types);c.type->SetName("Tipo "+name);c.type->SetMinSize(wxSize(0,-1));
            c.type->SetToolTip(wxString::FromUTF8("Tipo di effetto. Le parti lo ricevono con «Mandata FX»; «Catena FX» collega gli effetti fra loro."));
            grid->Add(caption,0,wxALIGN_CENTER_VERTICAL);grid->Add(c.type,1,wxEXPAND|wxALIGN_CENTER_VERTICAL);grid->AddSpacer(0);
            for(int edit=1;edit<=2;++edit) {
                auto*& cap=edit==1?c.caption1:c.caption2;auto*& slider=edit==1?c.edit1:c.edit2;auto*& value=edit==1?c.value1:c.value2;
                cap=label(inspector,wxString::Format(wxS("Edit %d"),edit));cap->SetMinSize(wxSize(FromDIP(84),-1));
                slider=new wxSlider(inspector,wxID_ANY,0,0,127);slider->SetName(wxString::Format(wxS("%s Edit %d"),name,edit));
                slider->SetToolTip(wxString::FromUTF8("Parametro dell'effetto (Edit "+std::to_string(edit)+" sulla ESX-1). Per i delay BPM Sync il tempo è mostrato come divisione dello step, ricavata dividendo 0–127 in 14 parti uguali: non verificata sullo strumento."));
                value=label(inspector,"");value->SetMinSize(wxSize(FromDIP(34),-1));
                slider->Bind(wxEVT_SLIDER,[this,fx,edit](wxCommandEvent&){effectSliderMoved(fx,edit);});
                for(auto type:{wxEVT_SCROLL_THUMBRELEASE,wxEVT_SCROLL_CHANGED}) slider->Bind(type,[this](wxScrollEvent& e){flushPartParameter();e.Skip();});
                grid->Add(cap,0,wxALIGN_CENTER_VERTICAL);grid->Add(slider,1,wxEXPAND|wxALIGN_CENTER_VERTICAL);grid->Add(value,0,wxALIGN_CENTER_VERTICAL);
            }
            auto* motionCaption=label(inspector,"Motion");motionCaption->SetToolTip(wxString::FromUTF8("Riproduce la motion sequence registrata per questo effetto."));
            c.motion=new wxCheckBox(inspector,wxID_ANY,"");c.motion->SetName(name+" Motion");c.motion->SetToolTip(motionCaption->GetToolTipText());
            grid->Add(motionCaption,0,wxALIGN_CENTER_VERTICAL);grid->Add(c.motion,0,wxALIGN_CENTER_VERTICAL);grid->AddSpacer(0);
            for(auto item:grid->GetChildren()) if(auto* w=item->GetWindow()) w->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
            c.type->Bind(wxEVT_CHOICE,[this,fx](wxCommandEvent&){effectChanged(fx,esx::EffectParameter::Type);});
            c.motion->Bind(wxEVT_CHECKBOX,[this,fx](wxCommandEvent&){effectChanged(fx,esx::EffectParameter::Motion);});
            right->Add(grid,0,wxEXPAND|wxBOTTOM,FromDIP(8));
        }
        right->AddSpacer(FromDIP(6));
    }
    void buildPartParameters(wxWindow* inspector,wxSizer* right) {
        using P=esx::PartParameter;
        partTitle_=label(inspector,"Parte");partTitle_->SetFont(partTitle_->GetFont().Bold());partTitle_->SetName("Titolo parametri parte");
        right->Add(partTitle_,0,wxBOTTOM,6);
        const std::vector<std::pair<const char*,std::vector<P>>> groups{
            {"Suono",{P::Level,P::Pan,P::Pitch,P::Glide,P::StartPoint,P::Reverse,P::Roll}},
            {"Filtro",{P::FilterType,P::Cutoff,P::Resonance,P::EgIntensity}},
            {"Inviluppo",{P::AmpEg,P::EgTime}},
            {"Modulazione",{P::ModType,P::ModDest,P::ModSpeed,P::ModDepth,P::BpmSync}},
            {"Effetto",{P::FxSend,P::FxSelect}},
            {"Motion sequence",{P::MotionStatus}}};
        for(const auto& [name,members]:groups) {
            auto* heading=label(inspector,name);heading->SetWindowVariant(wxWINDOW_VARIANT_SMALL);heading->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
            right->Add(heading,0,wxTOP|wxBOTTOM,4);
            auto* grid=new wxFlexGridSizer(3,4,6);grid->AddGrowableCol(1);
            std::vector<int> indices;
            if(!sliceChoice_) {
                const auto tip=wxString::FromUTF8("Slice del campione Slice suonata dalla parte: All suona tutto il campione come un colpo unico, 1–N una sola slice (numerate come i tasti degli step). Richiede un campione Slice assegnato alla parte.");
                sliceCaption_=label(inspector,"Slice");sliceCaption_->SetMinSize(wxSize(FromDIP(84),-1));sliceCaption_->SetToolTip(tip);
                sliceChoice_=new wxChoice(inspector,wxID_ANY);sliceChoice_->SetMinSize(wxSize(0,-1));sliceChoice_->SetName("Parte Slice");sliceChoice_->SetToolTip(tip);
                sliceChoice_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){chooseSlice();});
                auto* spacer=label(inspector,"");spacer->SetMinSize(wxSize(FromDIP(34),-1));
                for(wxWindow* w:{static_cast<wxWindow*>(sliceCaption_),static_cast<wxWindow*>(sliceChoice_),static_cast<wxWindow*>(spacer)}) w->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
                grid->Add(sliceCaption_,0,wxALIGN_CENTER_VERTICAL);grid->Add(sliceChoice_,1,wxEXPAND|wxALIGN_CENTER_VERTICAL);grid->Add(spacer,0,wxALIGN_CENTER_VERTICAL);
            }
            for(const auto parameter:members) {
                const auto i=static_cast<std::size_t>(parameter);auto& c=params_[i];c.parameter=parameter;indices.push_back(int(i));
                const auto title=wxString::FromUTF8(parameterTitle(parameter)),tip=wxString::FromUTF8(parameterTip(parameter));
                c.caption=label(inspector,title);c.caption->SetMinSize(wxSize(FromDIP(84),-1));c.caption->SetToolTip(tip);
                c.value=label(inspector,"");c.value->SetMinSize(wxSize(FromDIP(34),-1));
                wxWindow* control=nullptr;
                if(sliderParameter(parameter)) {
                    c.slider=new wxSlider(inspector,wxID_ANY,0,0,127);control=c.slider;
                    c.slider->Bind(wxEVT_SLIDER,[this,i](wxCommandEvent&){sliderMoved(i);});
                    for(auto type:{wxEVT_SCROLL_THUMBRELEASE,wxEVT_SCROLL_CHANGED}) c.slider->Bind(type,[this](wxScrollEvent& e){flushPartParameter();e.Skip();});
                } else if(checkParameter(parameter)) {
                    c.check=new wxCheckBox(inspector,wxID_ANY,"");control=c.check;
                    c.check->Bind(wxEVT_CHECKBOX,[this,i](wxCommandEvent&){controlChanged(i);});
                } else {
                    c.choice=new wxChoice(inspector,wxID_ANY);c.choice->SetMinSize(wxSize(0,-1));control=c.choice;
                    c.choice->Bind(wxEVT_CHOICE,[this,i](wxCommandEvent&){controlChanged(i);});
                }
                control->SetName("Parte "+title);control->SetToolTip(tip);
                for(wxWindow* w:{static_cast<wxWindow*>(c.caption),control,static_cast<wxWindow*>(c.value)}) w->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
                grid->Add(c.caption,0,wxALIGN_CENTER_VERTICAL);grid->Add(control,1,(c.check?0:wxEXPAND)|wxALIGN_CENTER_VERTICAL);grid->Add(c.value,0,wxALIGN_CENTER_VERTICAL);
            }
            right->Add(grid,0,wxEXPAND|wxBOTTOM,4);paramGroups_.push_back({heading,indices});
        }
        parameterTimer_.fire=[this]{
            // Keep waiting while the slider is still held.
            if(wxGetMouseState().LeftIsDown()) {parameterTimer_.StartOnce(200);return;}
            flushPartParameter();
        };
    }
    void updateMotion() {
        if(!motionChoice_) return;
        std::vector<int> slots;wxArrayString labels;
        if(doc_ && selected_) for(const auto& m:doc_->patternMotions(static_cast<std::size_t>(*selected_))) {
            slots.push_back(m.slot);
            wxString name;try {name=wxString::FromUTF8(esx::patternMotionName(m.operation));} catch(const std::runtime_error&) {name=wxString::Format(wxS("Parametro %03X"),m.operation);}
            labels.Add(name);
        }
        if(labels.empty()) labels.Add(doc_ && selected_?wxString::FromUTF8("Nessuna registrazione"):wxString());
        if(motionChoice_->GetStrings()!=labels) motionChoice_->Set(labels);
        motionSlots_=slots;
        // A new pattern starts from the selected part's first recording, else the first one.
        int slot=selected_==motionPattern_?steps_->motionSlot():-1;motionPattern_=selected_;
        if(slot<0 && doc_ && selected_) for(const auto& m:doc_->patternMotions(static_cast<std::size_t>(*selected_))) if(esx::patternMotionRow(m.operation)==paramRow_) {slot=m.slot;break;}
        if(std::find(slots.begin(),slots.end(),slot)==slots.end()) slot=slots.empty()?-1:slots.front();
        steps_->setMotionSlot(slot);
        motionChoice_->SetSelection(slot<0?0:int(std::find(slots.begin(),slots.end(),slot)-slots.begin()));
        motionChoice_->Enable(!slots.empty());
        motionAdd_->Enable(doc_ && selected_ && slots.size()<std::size_t(esx::patternMotionSlots));motionRemove_->Enable(!slots.empty());
    }
    // Text after "Part · " in a motion name.
    static wxString motionParameterLabel(int operation) {
        auto name=wxString::FromUTF8(esx::patternMotionName(operation));const int dot=name.Find(wxString::FromUTF8(" · "));
        return dot==wxNOT_FOUND?name:name.Mid(std::size_t(dot)+3);
    }
    // Menu of recordable parameters: the selected part's first, then the other
    // parts and the effects in submenus; parameters already recorded are disabled.
    void addMotionMenu() {
        if(!doc_ || !selected_ || !commit()) return;
        const auto index=static_cast<std::size_t>(*selected_);std::set<int> used;
        for(const auto& m:doc_->patternMotions(index)) used.insert(m.operation);
        if(used.size()>=std::size_t(esx::patternMotionSlots)) {wxBell();return;}
        std::map<int,int> ids;wxMenu menu;
        auto add=[&](wxMenu& target,int op,const wxString& label){const int id=wxWindow::NewControlId();target.Append(id,label);target.Enable(id,!used.count(op));ids[id]=op;};
        const auto ops=esx::patternMotionOperations();
        auto rowOps=[&](int row){std::vector<int> r;for(int op:ops) if(esx::patternMotionEffect(op)<0 && esx::patternMotionRow(op)==row) r.push_back(op);return r;};
        const int row=paramRow_;
        menu.Append(wxID_ANY,text(esx::patternStepRowName(row)))->Enable(false);
        for(int op:rowOps(row)) add(menu,op,motionParameterLabel(op));
        menu.AppendSeparator();
        auto* parts=new wxMenu;
        for(int r=0;r<esx::patternStepRows;++r) {
            if(r==row) continue;
            auto* sub=new wxMenu;for(int op:rowOps(r)) add(*sub,op,motionParameterLabel(op));
            parts->AppendSubMenu(sub,text(esx::patternStepRowName(r)));
        }
        menu.AppendSubMenu(parts,"Altre parti");
        auto* effects=new wxMenu;
        for(int fx=0;fx<esx::patternEffectCount;++fx) {
            const int type=doc_->patternEffectParameter(index,fx,esx::EffectParameter::Type);
            for(int edit=1;edit<=2;++edit) {
                const int op=0x1e4+fx*4+edit;
                const auto name=type<esx::patternEffectTypes?wxString::FromUTF8(esx::patternEffectEditName(type,edit)):wxString::Format(wxS("Edit %d"),edit);
                add(*effects,op,wxString::Format(wxS("FX%d · "),fx+1)+name);
            }
        }
        menu.AppendSubMenu(effects,"Effetti");
        const int chosen=motionAdd_->GetPopupMenuSelectionFromUser(menu,wxPoint(0,motionAdd_->GetSize().y));
        const auto it=ids.find(chosen);if(it!=ids.end()) addMotion(it->second);
    }
    bool addMotion(int operation) {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            const int slot=doc_->addPatternMotion(static_cast<std::size_t>(*selected_),operation);
            steps_->setMotionSlot(slot);
            if(changed_) changed_();
            notifyActivity("Motion sequence "+esx::patternMotionName(operation)+" aggiunta: disegna i valori nella corsia. Salva una copia ESX per conservare la modifica.");
            updateMotion();return true;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool removeMotion() {
        if(!doc_ || !selected_ || steps_->motionSlot()<0 || !commit()) return false;
        try {
            const auto index=static_cast<std::size_t>(*selected_);const int slot=steps_->motionSlot();std::string name;
            for(const auto& m:doc_->patternMotions(index)) if(m.slot==slot) {try {name=esx::patternMotionName(m.operation);} catch(const std::runtime_error&) {name="registrazione";}}
            if(doc_->removePatternMotion(index,slot)) {
                const auto remaining=doc_->patternMotions(index);
                steps_->setMotionSlot(remaining.empty()?-1:std::min(slot,int(remaining.size())-1));
                if(changed_) changed_();notifyActivity("Motion sequence "+name+" eliminata. Salva una copia ESX per conservare la modifica.");
                updateMotion();
            }
            return true;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    // Shows the first motion sequence of a part, if it has one and another part's is shown.
    void showPartMotion(int row) {
        if(!doc_ || !selected_) return;
        const auto motions=doc_->patternMotions(static_cast<std::size_t>(*selected_));
        for(const auto& m:motions) if(m.slot==steps_->motionSlot() && esx::patternMotionRow(m.operation)==row) return;
        for(const auto& m:motions) if(esx::patternMotionRow(m.operation)==row) {steps_->setMotionSlot(m.slot);updateMotion();return;}
    }
    bool changeMotion(int slot,const std::vector<esx::PatternMotionEdit>& edits,const std::string& message) {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            if(doc_->editPatternMotion(static_cast<std::size_t>(*selected_),slot,edits)) {
                if(changed_) changed_();notifyActivity(message+" Salva una copia ESX per conservare la modifica.");
            }
            steps_->Refresh();return true;
        }catch(const std::exception& e){report(e.what());steps_->Refresh();return false;}
    }
    bool changeStatus(int row,esx::PatternPartFlag flag,bool on) {
        if(!doc_ || !selected_ || row<0 || row>=esx::patternStatusParts) return false;
        const auto index=static_cast<std::size_t>(*selected_);
        if(on==doc_->patternPartFlag(index,flag,row) || !commit()) return false;
        try {
            if(doc_->setPatternPartFlag(index,flag,row,on)) {
                static const char* names[]={"Mute","Swing","Uscita L/R","Accent"};
                const auto part=esx::patternStatusPartName(row);
                wxString message=flag==esx::PatternPartFlag::OutputLR?wxString::Format(wxS("%s: uscita %s."),text(part),on?"L/R":"3/4")
                    :wxString::Format(wxS("%s: %s %s."),text(part),names[int(flag)],on?"attivo":"disattivato");
                message+=" Salva una copia ESX per conservare la modifica.";
                if(changed_) changed_();notifyActivity(message.utf8_string());
            }
            steps_->Refresh();return true;
        } catch(const std::exception& e) {report(e.what());steps_->Refresh();return false;}
    }
    void changeParameter(int i) {
        if(updating_ || !doc_ || !selected_) return;
        const auto parameter=parameterOrder_[i];const auto range=esx::patternParameterRange(parameter);
        const int index=parameters_[i]->GetSelection();
        if(index<0 || index>range.second-range.first) return;
        if(!commit()) {updateInspector();return;}
        const auto target=static_cast<std::size_t>(*selected_);const int lastStep=doc_->patterns()[target].lastStep;
        try {
            if(doc_->setPatternParameter(target,parameter,range.first+index)) {
                std::string message="Parametro del pattern aggiornato. Salva una copia ESX per conservare la modifica.";
                if(parameter==esx::PatternParameter::Beat && doc_->patterns()[target].lastStep!=lastStep)
                    message="Beat aggiornato: Last step riportato a "+std::to_string(doc_->patterns()[target].lastStep)+" come sulla ESX-1. Un solo Annulla ripristina entrambi.";
                if(parameter==esx::PatternParameter::Length || parameter==esx::PatternParameter::LastStep)
                    message+=" Gli step oltre il limite restano nel file e tornano attivi ripristinando il valore.";
                finishMutation(message);
            }
        } catch(const std::exception& e) {report(e.what());updateInspector();}
    }
    wxString formatSongReferences(const std::vector<esx::SongReference>& refs) const {
        if(refs.empty()) return "Nessuna Song attiva\n";
        wxString out;
        for(const auto& ref:refs) {
            const auto& song=doc_->songs()[ref.song];
            wxString name=song.name.empty()?wxString("(senza nome)"):text(song.name);
            out+=wxString::Format(wxS("%02d"),song.number+1)+wxString::FromUTF8(" · ")+name+" (pos. ";
            for(std::size_t i=0;i<std::min<std::size_t>(8,ref.positions.size());++i) {
                if(i) out+=", ";
                out+=wxString::Format(wxS("%d"),ref.positions[i]+1);
            }
            if(ref.positions.size()>8) out+=wxString::FromUTF8(", …");
            out+=")\n";
        }
        return out;
    }
    void finishMutation(const std::string& message) {
        stopPartPreview();
        filter();
        if(changed_) changed_();
        notifyActivity(message);
    }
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
    static wxString glyph(const char* utf8) {return wxString::FromUTF8(utf8);}
    static wxString playGlyph() {return glyph("\xE2\x96\xB6\xEF\xB8\x8E");}   // U+25B6 + text presentation
    static wxString stopGlyph() {return glyph("\xE2\x96\xA0");}               // U+25A0
    static wxString showGlyph() {return glyph("\xE2\x86\x97\xEF\xB8\x8E");}   // U+2197 + text presentation
    // Stops everything: pattern playback and part audition.
    void halt() {
        resetPatternPlayback();if(stopPattern_) stopPattern_();
        stopPartPreview();
    }
    // Edits keep the pattern playing (see syncPatternPlayback); only a part
    // audition stops.
    void stopPartPreview() {
        timer_.Stop();if(stopPreview_) stopPreview_();playingPart_=-1;
        for(auto& r:rows_) if(r.listen) {r.listen->SetLabel(playGlyph());r.listen->SetToolTip(wxString::FromUTF8("Ascolta il campione con i suoi marker, loop e Play level; senza parametri della parte o effetti del pattern."));}
    }
    static wxColour blend(const wxColour& a,const wxColour& b,double t) {
        auto mix=[t](int x,int y){return static_cast<unsigned char>(std::lround(x+(y-x)*t));};
        return wxColour(mix(a.Red(),b.Red()),mix(a.Green(),b.Green()),mix(a.Blue(),b.Blue()));
    }
    wxColour opaqueBackground() const {
        for(const wxWindow* w=partsBox_;w;w=w->GetParent()) {const auto c=w->GetBackgroundColour();if(c.IsOk() && c.Alpha()==wxALPHA_OPAQUE) return c;}
        return wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
    }
    void paintRow(int part,wxDC& dc) {
        if(part!=part_ || !doc_ || !selected_) return;
        const auto highlight=wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT);
        const bool focused=partsFocused();const double opacity=focused?0.45:0.25;
        const auto fill=transparentRows_?wxColour(highlight.Red(),highlight.Green(),highlight.Blue(),static_cast<unsigned char>(255*opacity)):blend(opaqueBackground(),highlight,opacity);
        dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(fill));
        dc.DrawRoundedRectangle(wxRect(rows_[part].panel->GetClientSize()),FromDIP(5));
    }
    void refreshRows() {for(auto& r:rows_) if(r.panel) r.panel->Refresh();}
    void updatePart() {
        stopPartPreview();updating_=true;
        const bool valid=doc_ && selected_.has_value();
        for(int part=0;part<14;++part) {
            auto& r=rows_[part];wxArrayString labels;std::vector<int> choices;int selection=wxNOT_FOUND;
            const esx::Sample* current=nullptr;wxString note,tip;
            if(valid) {
                const int raw=doc_->patterns()[*selected_].assignments[part];current=findSample(raw);
                auto add=[&](int number,const wxString& title){choices.push_back(number);labels.Add(title);return int(labels.size())-1;};
                selection=add(-1,"Off");
                for(const auto& sample:doc_->samples()) if(esx::patternSampleCompatible(part,sample)) {const int item=add(sample.number,assigned(sample.number));if(sample.number==raw) selection=item;}
                if(raw!=65535 && (raw>=384 || !current || !esx::patternSampleCompatible(part,*current))) selection=add(raw,raw>=384?assigned(raw):"Esistente: "+assigned(raw));
                const auto state=status(part);
                if(state!="Mono" && state!="Stereo" && state!="Off") note=state;
                tip=text(esx::patternPartName(part))+wxString::FromUTF8(": ")+assigned(raw)+wxString::FromUTF8(" · ")+state;
                if(part==11 || part==12) tip+=". Scegli un campione con Stretch step attivo.";
                if(part==13) tip+=". Scegli un campione mono Slice.";
            }
            // Rebuilding ~385 items per row is the costly part: skip it when unchanged.
            if(labels!=r.labels) {r.sample->Set(labels);r.labels=labels;}
            r.choices=std::move(choices);r.sample->SetSelection(selection);r.sample->Enable(valid);r.sample->SetToolTip(tip);
            if(r.noteText!=note) {r.noteText=note;r.note->SetToolTip(note);r.note->Show(!note.empty());r.panel->Layout();}
            r.listen->Enable(current!=nullptr);r.show->Enable(current!=nullptr);
        }
        updating_=false;partsBox_->Layout();refreshRows();
    }
    // Selecting a part only moves the highlight: it targets the part clipboard and context menu.
    void selectPart(int part,bool focus=false) {
        if(part<0 || part>=esx::patternStepRows) return;
        if(part!=paramRow_) {flushPartParameter();paramRow_=part;updatePartParameters();}
        showPartMotion(part);
        if(part>=14) return; // Audio In and Accent: parameters only, no sample part
        if(part!=part_) {part_=part;refreshRows();}
        if(focus) rows_[part].panel->SetFocus();
    }
    void changeSample(int part) {
        auto& r=rows_[part];selectPart(part);
        if(updating_ || !doc_ || !selected_) return;const int index=r.sample->GetSelection();if(index<0 || index>=int(r.choices.size())) return;
        const int number=r.choices[index],target=*selected_;if(number==doc_->patterns()[target].assignments[part] || !commit()) return;
        try {stopPartPreview();if(doc_->setPatternSample(target,part,number)) {updateInspector();if(changed_) changed_();}}
        catch(const std::exception& e){report(e.what());updateInspector();}
    }
    void listenPart(int part) {
        selectPart(part);if(!doc_ || !selected_) return;const int n=doc_->patterns()[*selected_].assignments[part];if(!commit()) return;
        const bool same=playingPart_==part && playing_ && playing_();
        halt();if(same || !findSample(n)) return;
        try {
            if(audition_) audition_(n);
            if(playing_ && playing_()) {playingPart_=part;rows_[part].listen->SetLabel(stopGlyph());rows_[part].listen->SetToolTip("Ferma l'ascolto");timer_.Start(100);}
        }catch(const std::exception& e){halt();report(e.what());}
    }
    void showPart(int part) {
        selectPart(part);if(!selected_ || !doc_) return;const int n=doc_->patterns()[*selected_].assignments[part];
        if(commit() && findSample(n) && showSample_) {stopPartPreview();showSample_(n);}
    }
    void rowKey(int part,wxKeyEvent& e) {
        switch(e.GetKeyCode()) {
        case WXK_UP: selectPart(std::max(0,part-1),true);break;
        case WXK_DOWN: selectPart(std::min(13,part+1),true);break;
        default: e.Skip();
        }
    }
    void updateInspector() {
        stopPartPreview();updating_=true;nameDirty_=tempoDirty_=false;
        const bool valid=doc_ && selected_.has_value();name_->Enable(valid);tempo_->Enable(valid);
        patternPlay_->Enable(valid && bool(startPattern_));patternLoop_->Enable(valid && !patternPlaying_);
        if(valid) {
            const auto& p=doc_->patterns()[*selected_];slot_->SetLabel(text(p.slot()));name_->ChangeValue(text(p.name));tempo_->ChangeValue(bpm(p.tempo));
        } else {slot_->SetLabel("");name_->ChangeValue("Nessun pattern selezionato");tempo_->ChangeValue("");}
        updateParameters();updateStatus();steps_->setPattern(doc_,valid?selected_:std::optional<int>{});updating_=false;updatePart();updateEffects();updatePartParameters();updateMotion();GetSizer()->Layout();
        syncPatternPlayback();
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
    // Rows beside the step grid: 14 sample parts, then Audio In and Accent
    // (no sample). Row height follows the tallest native control so that the
    // grid rows line up with them.
    void buildPartRows() {
        auto* partsSizer=new wxBoxSizer(wxVERTICAL);transparentRows_=IsTransparentBackgroundSupported();
        auto* header=new wxBoxSizer(wxHORIZONTAL);partsSizer->Add(header,0,wxEXPAND);
        for(int part=0;part<14;++part) {
            auto& r=rows_[part];const auto name=text(esx::patternPartName(part));
            // A plain window (not a panel) so the row itself can take keyboard focus.
            r.panel=new wxWindow;r.panel->SetBackgroundStyle(transparentRows_?wxBG_STYLE_TRANSPARENT:wxBG_STYLE_PAINT);
            r.panel->Create(partsBox_,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxWANTS_CHARS|wxFULL_REPAINT_ON_RESIZE);r.panel->SetName("Riga "+name);
            auto* line=new wxBoxSizer(wxHORIZONTAL);
            r.name=new wxStaticText(r.panel,wxID_ANY,name);r.name->SetMinSize(wxSize(FromDIP(78),-1));
            r.note=new wxStaticText(r.panel,wxID_ANY,glyph("\xE2\x9A\xA0\xEF\xB8\x8E"));r.note->SetName("Avviso "+name);r.note->SetForegroundColour(wxColour(232,140,48));r.note->Hide();
            r.sample=new wxChoice(r.panel,wxID_ANY);r.sample->SetName("Campione "+name);r.sample->SetMinSize(wxSize(FromDIP(60),-1));
            r.listen=new wxButton(r.panel,wxID_ANY,playGlyph(),wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);r.listen->SetName("Ascolta "+name);
            r.show=new wxButton(r.panel,wxID_ANY,showGlyph(),wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);r.show->SetName("Mostra in Campioni "+name);
            r.show->SetToolTip("Mostra il campione nella scheda Campioni");
            // Compact controls keep all 16 sequencer rows visible in an ordinary window.
            for(wxWindow* w:{static_cast<wxWindow*>(r.name),static_cast<wxWindow*>(r.note),static_cast<wxWindow*>(r.sample),static_cast<wxWindow*>(r.listen),static_cast<wxWindow*>(r.show)}) w->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
            line->Add(r.name,0,wxALIGN_CENTER_VERTICAL|wxLEFT,FromDIP(6));line->Add(r.note,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(4));line->Add(r.sample,1,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(4));
            line->Add(r.listen,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(2));line->Add(r.show,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(4));
            r.panel->SetSizer(line);partsSizer->Add(r.panel,0,wxEXPAND);
            r.panel->Bind(wxEVT_PAINT,[this,part](wxPaintEvent&){
                std::unique_ptr<wxDC> dc;if(transparentRows_) dc=std::make_unique<wxPaintDC>(rows_[part].panel);else dc=std::make_unique<wxAutoBufferedPaintDC>(rows_[part].panel);
                if(!transparentRows_) {dc->SetBackground(wxBrush(opaqueBackground()));dc->Clear();}
                paintRow(part,*dc);
            });
            for(wxWindow* w:{static_cast<wxWindow*>(r.panel),static_cast<wxWindow*>(r.name),static_cast<wxWindow*>(r.note)}) {
                w->Bind(wxEVT_LEFT_DOWN,[this,part](wxMouseEvent&){selectPart(part,true);});
                w->Bind(wxEVT_CONTEXT_MENU,[this,part](wxContextMenuEvent&){partContextMenu(part);});
            }
            for(wxWindow* w:{static_cast<wxWindow*>(r.sample),static_cast<wxWindow*>(r.listen),static_cast<wxWindow*>(r.show)}) {
                w->Bind(wxEVT_SET_FOCUS,[this,part](wxFocusEvent& e){selectPart(part);refreshRows();e.Skip();});
                w->Bind(wxEVT_CONTEXT_MENU,[this,part](wxContextMenuEvent&){partContextMenu(part);});
            }
            r.panel->Bind(wxEVT_SET_FOCUS,[this](wxFocusEvent& e){refreshRows();e.Skip();});
            r.panel->Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){refreshRows();e.Skip();});
            r.panel->Bind(wxEVT_KEY_DOWN,[this,part](wxKeyEvent& e){rowKey(part,e);});
            r.sample->Bind(wxEVT_CHOICE,[this,part](wxCommandEvent&){changeSample(part);});
            r.listen->Bind(wxEVT_BUTTON,[this,part](wxCommandEvent&){listenPart(part);});
            r.show->Bind(wxEVT_BUTTON,[this,part](wxCommandEvent&){showPart(part);});
        }
        int height=FromDIP(22);
        for(const auto& r:rows_) height=std::max({height,r.sample->GetBestSize().y+FromDIP(3),r.listen->GetBestSize().y+FromDIP(3)});
        for(auto& r:rows_) {r.panel->SetMinSize(wxSize(-1,height));r.panel->SetMaxSize(wxSize(-1,height));}
        for(int row=14;row<16;++row) {
            auto* box=new wxBoxSizer(wxHORIZONTAL);auto* name=new wxStaticText(partsBox_,wxID_ANY,text(esx::patternStepRowName(row)));name->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
            box->Add(name,0,wxALIGN_CENTER_VERTICAL|wxLEFT,FromDIP(6));box->SetMinSize(wxSize(-1,height));
            name->SetName("Riga "+text(esx::patternStepRowName(row)));name->Bind(wxEVT_LEFT_DOWN,[this,row](wxMouseEvent&){selectPart(row);});
            if(row==15) partsSizer->AddSpacer(steps_->accentGap());
            partsSizer->Add(box,0,wxEXPAND);
        }
        // Motion lane: which recorded parameter the lane shows.
        {
            partsSizer->AddSpacer(steps_->motionGap());
            auto* box=new wxBoxSizer(wxVERTICAL);
            auto* title=new wxStaticText(partsBox_,wxID_ANY,"Motion sequence");title->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
            motionChoice_=new wxChoice(partsBox_,wxID_ANY);motionChoice_->SetName("Motion sequence mostrata");motionChoice_->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
            motionChoice_->SetToolTip(wxString::FromUTF8("Parametro registrato mostrato nella corsia a destra. La ESX-1 lo riproduce se la Motion della parte (o dell'effetto) è attiva."));
            motionAdd_=new wxButton(partsBox_,wxID_ANY,"+",wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);motionAdd_->SetName("Aggiungi motion sequence");
            motionRemove_=new wxButton(partsBox_,wxID_ANY,wxString::FromUTF8("−"),wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);motionRemove_->SetName("Elimina motion sequence");
            motionAdd_->SetToolTip(wxString::FromUTF8("Aggiungi una motion sequence: scegli parte e parametro. Gli step partono senza valori; la Motion della parte o dell'effetto viene attivata."));
            motionRemove_->SetToolTip(wxString::FromUTF8("Elimina la motion sequence mostrata (si può annullare)."));
            for(wxWindow* w:{static_cast<wxWindow*>(motionAdd_),static_cast<wxWindow*>(motionRemove_)}) w->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
            auto* line=new wxBoxSizer(wxHORIZONTAL);line->Add(motionChoice_,1,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(4));
            line->Add(motionAdd_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(2));line->Add(motionRemove_,0,wxALIGN_CENTER_VERTICAL);
            box->Add(title,0,wxLEFT|wxTOP,FromDIP(6));box->Add(line,0,wxEXPAND|wxLEFT|wxRIGHT|wxTOP,FromDIP(4));
            motionAdd_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){addMotionMenu();});
            motionRemove_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){removeMotion();});
            box->SetMinSize(wxSize(-1,steps_->motionHeight()));partsSizer->Add(box,0,wxEXPAND);
            motionChoice_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){
                const int item=motionChoice_->GetSelection();
                if(item>=0 && std::size_t(item)<motionSlots_.size()) steps_->setMotionSlot(motionSlots_[std::size_t(item)]);
            });
        }
        auto columnTitle=[&](const char* title){auto* l=label(partsBox_,title);l->SetWindowVariant(wxWINDOW_VARIANT_SMALL);l->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));return l;};
        auto* partTitle=columnTitle("Parte");partTitle->SetMinSize(wxSize(FromDIP(78),-1));
        header->Add(partTitle,0,wxALIGN_BOTTOM|wxLEFT|wxBOTTOM,FromDIP(6));header->Add(columnTitle("Campione"),0,wxALIGN_BOTTOM|wxBOTTOM,FromDIP(6));
        header->SetMinSize(wxSize(-1,steps_->headerTotal()));
        partsBox_->SetSizer(partsSizer);partsBox_->SetMinSize(wxSize(FromDIP(270),-1));
        steps_->setRowHeight(height);
    }
public:
    explicit PatternPanel(wxWindow* parent):wxPanel(parent),timer_(this),patternTimer_(this) {
        auto* main=new wxBoxSizer(wxHORIZONTAL);auto* browser=new wxPanel(this);auto* left=new wxBoxSizer(wxVERTICAL);auto* filters=new wxBoxSizer(wxHORIZONTAL);
        search_=new wxSearchCtrl(browser,wxID_ANY);search_->SetName("Ricerca pattern");search_->SetDescriptiveText("Cerca nome o slot pattern");search_->ShowCancelButton(true);
        wxArrayString banks;for(const char* b:{"Tutti i banchi","Banco A","Banco B","Banco C","Banco D"}) banks.Add(b);
        bank_=new wxChoice(browser,wxID_ANY,wxDefaultPosition,wxDefaultSize,banks);bank_->SetSelection(0);bank_->SetName("Filtro banco pattern");
        filters->Add(search_,1,wxRIGHT,8);filters->Add(bank_);left->Add(filters,0,wxEXPAND|wxBOTTOM,10);
        auto* transport=new wxWrapSizer(wxHORIZONTAL);
        patternPlay_=new wxButton(browser,wxID_ANY,"Play pattern");patternPlay_->SetName("Play del pattern");
        patternLoop_=new wxCheckBox(browser,wxID_ANY,"Loop");patternLoop_->SetValue(true);patternLoop_->SetName("Loop del pattern");
        patternPosition_=label(browser,wxString::FromUTF8("—"));patternPosition_->SetName("Posizione del playback");patternPosition_->SetMinSize(FromDIP(wxSize(140,-1)));
        // Valve Force TUBE GAIN: a knob of the ESX-1, not stored in the file.
        auto* tubeLabel=label(browser,"Tube");
        tubeGain_=new wxSlider(browser,wxID_ANY,0,0,10,wxDefaultPosition,FromDIP(wxSize(90,-1)));tubeGain_->SetName("Tube gain (Valve Force)");
        const auto tubeTip=wxString::FromUTF8("Valve Force: quanto suono passa per le valvole, come la manopola TUBE GAIN della ESX-1 (manuale p.42).\n0, la posizione abituale, lascia il suono intatto; alzandolo i suoni deboli crescono e i picchi si arrotondano.\nRiguarda l'uscita L/R, non le parti sull'uscita 3/4. Non viene salvato nel file: la ESX-1 non lo memorizza.\nÈ una saturazione software che imita le valvole.");
        tubeLabel->SetToolTip(tubeTip);tubeGain_->SetToolTip(tubeTip);
        tubeGain_->Bind(wxEVT_SLIDER,[this](wxCommandEvent&){syncPatternPlayback();});
        auto* previewNote=label(browser,"Anteprima software",10,false,true);backendNote_=previewNote;
        const auto limits=wxString::FromUTF8("Le modifiche, Annulla e il cambio di pattern si sentono subito, senza fermare l'ascolto.\nSenza la parte Audio In; la parte Slice segue una lettura delle slice ricavata dai dati di fabbrica.\nLe uscite 3/4 sono incluse nel mix stereo. Pitch, livello, pan, accent, filtri, modulazione, glide, effetti, Valve Force, time-stretch delle parti Stretch e durata dell'EG Time sono un'approssimazione software.");
        previewNote->SetToolTip(limits);patternPlay_->SetToolTip(limits);nativePlaybackTooltip_=limits;
        transport->Add(patternPlay_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);transport->Add(patternLoop_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,12);
        transport->Add(tubeLabel,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,4);transport->Add(tubeGain_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,12);
        transport->Add(patternPosition_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,12);transport->Add(previewNote,0,wxALIGN_CENTER_VERTICAL);
        left->Add(transport,0,wxEXPAND|wxBOTTOM,8);
        patternPlay_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){togglePatternPlayback();});
        // Pattern list above, step grid below; the sash lets small windows favour either.
        auto* split=new wxSplitterWindow(browser,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxSP_LIVE_UPDATE|wxSP_NOBORDER|wxSP_3DSASH);split->SetName("Divisore elenco e step");
        split->SetMinimumPaneSize(FromDIP(80));split->SetSashGravity(1.0);
        list_=new wxDataViewListCtrl(split,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxDV_ROW_LINES|wxBORDER_THEME);list_->SetName("Elenco pattern");list_->SetMinSize(wxSize(0,0));
        for(const auto& c:std::vector<std::pair<wxString,int>>{{"Slot",65},{"Nome",170},{"BPM",75},{"Battute",65}}) list_->AppendTextColumn(c.first,wxDATAVIEW_CELL_INERT,c.second);
        auto* stepPane=new wxPanel(split);auto* stepSizer=new wxBoxSizer(wxVERTICAL);
        // Title line with the note editor; it wraps under the title in narrow windows.
        auto* titleLine=new wxWrapSizer(wxHORIZONTAL);
        auto* stepTitle=label(stepPane,"Sequencer");stepTitle->SetFont(stepTitle->GetFont().Bold());titleLine->Add(stepTitle,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(16));
        {
            auto* editor=new wxBoxSizer(wxHORIZONTAL);
            stepInfo_=new wxStaticText(stepPane,wxID_ANY,"");stepInfo_->SetName("Step selezionato");stepInfo_->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
            wxArrayString notes,gates;for(int n=0;n<128;++n) notes.Add(wxString::Format(wxS("%s (%d)"),text(esx::patternNoteName(n)),n));
            for(int g=0;g<256;++g) gates.Add(text(esx::patternGateLabel(g)));
            stepNote_=new wxChoice(stepPane,wxID_ANY,wxDefaultPosition,wxDefaultSize,notes);stepNote_->SetName("Nota dello step");
            stepNote_->SetToolTip(wxString::FromUTF8("Nota dello step selezionato (C-1–G9). Sceglierla attiva lo step.\nNella griglia: Alt+↑/↓ semitono, Alt+Maiusc+↑/↓ ottava."));
            stepGate_=new wxChoice(stepPane,wxID_ANY,wxDefaultPosition,wxDefaultSize,gates);stepGate_->SetName("Gate dello step");
            stepGate_->SetToolTip(wxString::FromUTF8("Durata della nota in step: 1,00 = uno step, da 0,25 a 128. Se arriva alla nota successiva la ESX-1 suona legato.\nNella griglia: Alt+←/→ (con Maiusc a passi più ampi)."));
            auto* noteLabel=label(stepPane,"Nota");auto* gateLabel=label(stepPane,"Gate");
            for(wxWindow* w:{static_cast<wxWindow*>(stepInfo_),static_cast<wxWindow*>(stepNote_),static_cast<wxWindow*>(stepGate_),static_cast<wxWindow*>(noteLabel),static_cast<wxWindow*>(gateLabel)}) w->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
            editor->Add(noteLabel,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(4));editor->Add(stepNote_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(10));
            editor->Add(gateLabel,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(4));editor->Add(stepGate_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(10));
            editor->Add(stepInfo_,0,wxALIGN_CENTER_VERTICAL);
            titleLine->Add(editor,0,wxALIGN_CENTER_VERTICAL);
            stepNote_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){chooseStepNote();});
            stepGate_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){chooseStepGate();});
        }
        stepSizer->Add(titleLine,0,wxEXPAND|wxTOP|wxBOTTOM,6);
        soloNote_=new wxStaticText(stepPane,wxID_ANY,"");soloNote_->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));soloNote_->Hide();stepSizer->Add(soloNote_,0,wxEXPAND|wxBOTTOM,4);
        // Part rows (native controls) and the step grid scroll together, row by row.
        sequencer_=new wxScrolledWindow(stepPane,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxVSCROLL|wxHSCROLL);sequencer_->SetName("Sequencer del pattern");sequencer_->SetScrollRate(FromDIP(10),FromDIP(10));
        partsBox_=new wxPanel(sequencer_);partsBox_->SetName("Parti del pattern");
        steps_=new StepGrid(sequencer_);
        buildPartRows();
        auto* seqSizer=new wxBoxSizer(wxHORIZONTAL);seqSizer->Add(partsBox_,0);seqSizer->AddSpacer(FromDIP(8));seqSizer->Add(steps_,1);
        sequencer_->SetSizer(seqSizer);stepSizer->Add(sequencer_,1,wxEXPAND);stepPane->SetSizer(stepSizer);
        steps_->onEdit([this](int row,const esx::PatternSteps& next,const std::string& message){return changeSteps(row,next,message);});
        steps_->onStatus([this](int row,esx::PatternPartFlag flag,bool on){return changeStatus(row,flag,on);});
        steps_->onRowClicked([this](int row){selectPart(row);});
        steps_->onNotes([this](int row,const std::vector<esx::PatternStepEdit>& edits,const std::string& message){return changeNotes(row,edits,message);});
        steps_->onCellChanged([this]{updateStepEditor();});
        steps_->onMotion([this](int slot,const std::vector<esx::PatternMotionEdit>& edits,const std::string& message){return changeMotion(slot,edits,message);});
        steps_->onStepBlocks([this](esx::StepBlockRegion region){return clearStepBlock(region);},
            [this](int row,int step,const esx::StepBlock& block){return pasteStepBlock(row,step,block);},
            [this](const std::string& message){report(message);},[this](const std::string& message){notifyActivity(message);});

        split->SplitHorizontally(list_,stepPane,-FromDIP(590));
        // The sequencer keeps a preferred height (all 16 rows at first, then whatever
        // the user drags the sash to); the pattern list takes the remaining height,
        // so shrinking and enlarging the window gives the sequencer its rows back.
        auto sashFor=[this,split](int total){
            const int keepList=std::min(FromDIP(100),total/3);
            const int bottom=std::min(sequencerHeight_,total-keepList-split->GetSashSize());
            return std::max(split->GetMinimumPaneSize(),total-bottom-split->GetSashSize());
        };
        split->Bind(wxEVT_SIZE,[this,split,stepPane,seqSizer,sashFor](wxSizeEvent& e){
            e.Skip();if(sashPlaced_ || e.GetSize().y<FromDIP(200)) return;
            sashPlaced_=true;sequencerHeight_=stepPane->GetSizer()->GetMinSize().y+seqSizer->GetMinSize().y+FromDIP(20);
            CallAfter([split,sashFor]{split->SetSashPosition(sashFor(split->GetClientSize().y));});
        });
        // Window resizes: wxSplitterWindow asks for the new position here.
        split->Bind(wxEVT_SPLITTER_SASH_POS_RESIZE,[this,sashFor](wxSplitterEvent& e){
            if(sashPlaced_ && e.GetNewSize()>=FromDIP(200)) e.SetSashPosition(sashFor(e.GetNewSize()));
        });
        // Only a drag by the user changes the preferred height (resizes also send CHANGED).
        split->Bind(wxEVT_SPLITTER_SASH_POS_CHANGING,[this](wxSplitterEvent& e){userSashDrag_=true;e.Skip();});
        split->Bind(wxEVT_SPLITTER_SASH_POS_CHANGED,[this,split](wxSplitterEvent& e){
            e.Skip();if(!userSashDrag_) return;userSashDrag_=false;
            sequencerHeight_=split->GetClientSize().y-e.GetSashPosition()-split->GetSashSize();
        });
        left->Add(split,1,wxEXPAND);browser->SetSizer(left);browser->SetMinSize(wxSize(0,0));main->Add(browser,1,wxEXPAND|wxRIGHT,14);
        auto* inspector=new wxScrolledWindow(this,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxVSCROLL);inspector->SetMinSize(FromDIP(wxSize(290,0)));inspector->SetScrollRate(0,12);
        auto* right=new wxBoxSizer(wxVERTICAL);auto* title=new wxBoxSizer(wxHORIZONTAL);
        slot_=label(inspector,"");slot_->SetFont(slot_->GetFont().Bold());title->Add(slot_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);
        name_=new wxTextCtrl(inspector,wxID_ANY,"",wxDefaultPosition,wxDefaultSize,wxTE_PROCESS_ENTER|wxBORDER_NONE);name_->SetMaxLength(8);name_->SetName("Nome pattern");name_->SetFont(name_->GetFont().Bold().MakeLarger());name_->SetMinSize(wxSize(0,-1));title->Add(name_,1,wxALIGN_CENTER_VERTICAL);right->Add(title,0,wxEXPAND|wxBOTTOM,12);
        auto* properties=new wxBoxSizer(wxHORIZONTAL);properties->Add(label(inspector,"BPM"),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);
        tempo_=new wxTextCtrl(inspector,wxID_ANY,"",wxDefaultPosition,FromDIP(wxSize(80,-1)),wxTE_PROCESS_ENTER);tempo_->SetName("Tempo pattern");tempo_->SetToolTip(wxString::FromUTF8("20,0–300,0 BPM, un decimale. Invio o cambio focus confermano; Esc annulla."));
        properties->Add(tempo_,0);right->Add(properties,0,wxBOTTOM,12);
        auto* grid=new wxFlexGridSizer(2,6,10);grid->AddGrowableCol(1);
        static const char* titles[]={"Lunghezza","Beat","Last step","Swing","Roll type","Catena FX","Scala arp.","Nota centrale"};
        static const char* tips[]={"Lunghezza del pattern in battute (1–8). Riducendola, gli step successivi restano nel file e tornano attivi aumentandola.",
            "Valore di ogni step: 16, 32, 8Tri o 16Tri. Passando fra pari e terzine, Last step torna a 16 o 12 come sulla ESX-1.",
            "Ultimo step di ogni battuta (1–16), per tempi irregolari. Gli step oltre restano nel file, mascherati.",
            "Quantità di swing, 50–75%. Ignorata con beat in terzine.",
            "Numero di colpi del roll: 2, 3 o 4.",
            "Collegamento fra i tre effetti.",
            "Scala usata dall'arpeggiatore sulle parti Keyboard.",
            "Nota al centro del ribbon controller per l'arpeggiatore Keyboard."};
        for(int i=0;i<8;++i) {
            auto* caption=label(inspector,titles[i]);grid->Add(caption,0,wxALIGN_CENTER_VERTICAL);
            parameters_[i]=new wxChoice(inspector,wxID_ANY);parameters_[i]->SetName(wxString::FromUTF8(titles[i]));parameters_[i]->SetMinSize(wxSize(0,-1));
            parameters_[i]->SetToolTip(wxString::FromUTF8(tips[i]));caption->SetToolTip(wxString::FromUTF8(tips[i]));
            grid->Add(parameters_[i],1,wxEXPAND);
            parameters_[i]->Bind(wxEVT_CHOICE,[this,i](wxCommandEvent&){changeParameter(i);});
        }
        right->Add(grid,0,wxEXPAND|wxBOTTOM,14);
        inspector_=inspector;buildEffects(inspector,right);buildPartParameters(inspector,right);
        inspector->SetSizer(right);main->Add(inspector,0,wxEXPAND);
        auto* outer=new wxBoxSizer(wxVERTICAL);outer->Add(main,1,wxEXPAND|wxALL,16);SetSizer(outer);
        browser->Bind(wxEVT_SIZE,[browser,filters](wxSizeEvent& e){const bool narrow=e.GetSize().x<browser->FromDIP(340);filters->SetOrientation(narrow?wxVERTICAL:wxHORIZONTAL);auto* item=filters->GetItem(std::size_t(0));item->SetFlag(narrow?wxEXPAND|wxBOTTOM:wxRIGHT);item->SetProportion(narrow?0:1);browser->Layout();e.Skip();});
        search_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!updating_ && commit()) filter();});
        search_->Bind(wxEVT_SEARCH_CANCEL,[this](wxCommandEvent&){search_->SetValue("");});
        bank_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){if(commit()) filter();});
        list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[this](wxDataViewEvent&){if(updating_) return;const int row=list_->GetSelectedRow();if(row<0 || row>=int(visible_.size())) return;const int target=visible_[row];if(commit()) {selected_=target;part_=0;paramRow_=0;filter();}});
        list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,[this](wxDataViewEvent&){name_->SetFocus();name_->SelectAll();});
        list_->Bind(wxEVT_DATAVIEW_ITEM_CONTEXT_MENU,[this](wxDataViewEvent& e){patternContextMenu(e);});
        name_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!updating_) nameDirty_=true;});tempo_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!updating_) tempoDirty_=true;});
        for(auto* field:{name_,tempo_}) {
            field->Bind(wxEVT_TEXT_ENTER,[this](wxCommandEvent&){commit();});
            field->Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){commit();e.Skip();});
            field->Bind(wxEVT_KEY_DOWN,[this,field](wxKeyEvent& e){if(e.GetKeyCode()==WXK_ESCAPE && doc_ && selected_) {if(field==name_) {nameDirty_=false;field->ChangeValue(text(doc_->patterns()[*selected_].name));}else {tempoDirty_=false;field->ChangeValue(bpm(doc_->patterns()[*selected_].tempo));}}else e.Skip();});
        }
        Bind(wxEVT_TIMER,[this](wxTimerEvent&){
            if(patternPlaying_) {
                if(showExternalStatus()) return;
                const int step=patternStep_?patternStep_():-1;
                if(step<0) {halt();return;}
                showPatternPosition(step);
            }
            if(playingPart_>=0 && (!playing_ || !playing_())) stopPartPreview();
        });
        updateInspector();
    }
    void callbacks(std::function<void()> changed,std::function<void(int)> audition,std::function<void()> stop,std::function<bool()> playing,std::function<void(int)> show,std::function<void(const std::string&)> error={},std::function<void(const std::string&)> activity={}) {
        changed_=std::move(changed);audition_=std::move(audition);stopPreview_=std::move(stop);playing_=std::move(playing);showSample_=std::move(show);
        error_=std::move(error);activity_=std::move(activity);
    }
    // update re-prepares the playing pattern (index) and swaps it in; it throws on failure.
    void playbackCallbacks(std::function<void(int,bool)> start,std::function<void()> stop,std::function<int()> position,std::function<void(int)> update={}) {
        startPattern_=std::move(start);stopPattern_=std::move(stop);patternStep_=std::move(position);updatePattern_=std::move(update);
        patternPlay_->Enable(doc_ && selected_ && bool(startPattern_));
    }
    // External firmware may expose status before it exposes a reliable playhead.
    void externalPlaybackStatus(std::function<std::optional<std::string>()> status={}) {
        externalStatus_=std::move(status);
        backendNote_->SetLabel(externalStatus_?"Emulatore ESX-1":"Anteprima software");
        auto tip=externalStatus_?wxString::FromUTF8("Step aggiornati durante l’ascolto; altri cambiamenti riavviano il trasporto. Posizione firmware non disponibile."):nativePlaybackTooltip_;
        backendNote_->SetToolTip(tip);patternPlay_->SetToolTip(tip);
        backendNote_->GetParent()->Layout();
    }
    bool showExternalStatus() {
        if(externalStatus_) if(auto status=externalStatus_()) {
            steps_->setPlaybackStep(-1);patternPosition_->SetLabel(status->find("Emulatore")==std::string::npos?wxString::FromUTF8(*status):wxString("Emulatore in ascolto"));patternPosition_->SetToolTip(wxString::FromUTF8(*status));return true;
        }
        return false;
    }
    void resetPatternPlayback() {
        patternPlaying_=false;patternTimer_.Stop();
        if(patternPlay_) patternPlay_->SetLabel("Play pattern");
        if(patternLoop_) patternLoop_->Enable(doc_ && selected_.has_value());
        if(patternPosition_) {patternPosition_->SetLabel(wxString::FromUTF8("—"));patternPosition_->UnsetToolTip();}
        if(steps_) steps_->setPlaybackStep(-1);
    }
    void showPatternPosition(int step) {
        if(step<0 || step>=128) return;
        steps_->setPlaybackStep(step);
        patternPosition_->SetLabel(wxString::Format(wxS("Battuta %d · step %d"),step/16+1,step%16+1));
    }
    // Every edit, undo and selection change passes through updateInspector;
    // the app also calls this after edits made in other tabs:
    // the playing pattern is prepared again and swapped in from the same
    // step, so changes are heard without stopping. Another pattern selected
    // while playing takes over at the same step.
    void syncPatternPlayback() {
        if(!patternPlaying_) return;
        if(!doc_ || !selected_ || !updatePattern_) {halt();return;}
        try {updatePattern_(*selected_);}
        catch(const std::exception& e) {halt();report(e.what());}
    }
    bool patternPlaying() const {return patternPlaying_;}
    // Valve Force tube gain 0..1 for the pattern preview.
    double tubeGain() const {return tubeGain_?tubeGain_->GetValue()/10.:0.;}
    void togglePatternPlayback() {
        if(patternPlaying_) {halt();return;}
        if(!doc_ || !selected_ || !startPattern_ || !commit()) return;
        halt();
        try {
            startPattern_(*selected_,patternLoop_->GetValue());
            patternPlaying_=true;patternPlay_->SetLabel("Stop pattern");patternLoop_->Disable();
            if(!showExternalStatus()) showPatternPosition(0);patternTimer_.Start(30);
        } catch(const std::exception& e) {halt();report(e.what());}
    }
    void refresh(esx::Document* doc) {
        if(doc_!=doc) {halt();doc_=doc;selected_.reset();part_=0;nameDirty_=tempoDirty_=false;updating_=true;search_->ChangeValue("");bank_->SetSelection(0);updating_=false;}
        filter();
    }
    std::optional<int> selectedPattern() const {return selected_;}
    int selectedPart() const {return part_;}
    // Same paths as the + and − buttons beside the motion chooser (the + button asks for the parameter).
    bool addMotionSequence(int operation) {return addMotion(operation);}
    bool removeMotionSequence() {return removeMotion();}
    bool patternsFocused() const {return list_ && list_->HasFocus();}
    bool stepsFocused() const {return steps_->HasFocus() && !steps_->laneFocused();}
    bool canCopySteps() const {return steps_->canCopyStepBlock();}
    bool canPasteSteps() const {return steps_->canPasteStepBlock();}
    bool copySteps(bool cut=false) {return commit() && steps_->copyStepBlock(cut);}
    bool pasteSteps() {return commit() && steps_->pasteStepBlock();}
    void selectAllSteps() {steps_->selectAllStepBlocks();}
    bool partsFocused() const {
        for(const wxWindow* w=wxWindow::FindFocus();w;w=w->GetParent()) if(w==partsBox_) return true;
        return false;
    }
    void choosePart(int part) {selectPart(part,true);}
    wxString partNote(int part) const {return part>=0 && part<14?rows_[part].noteText:wxString();}
    int playingPart() const {return playingPart_;}
    bool hasPatternClipboard() const {return patternClipboard_.has_value();}
    bool canPastePattern() const {return doc_ && selected_ && patternClipboard_.has_value();}
    bool hasPartClipboard() const {return partClipboard_.has_value();}
    bool canPastePart() const {return doc_ && selected_ && partClipboard_.has_value() && partClipboard_->family==esx::patternPartFamily(part_);}
    bool canSwapPart() const {return doc_ && selected_ && part_!=13;}
    void renamePatternFocus() {if(doc_ && selected_) {name_->SetFocus();name_->SelectAll();}}
    bool copyPattern() {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            patternClipboard_=doc_->copyPattern(*selected_);
            notifyActivity("Pattern "+doc_->patterns()[*selected_].slot()+" copiato negli appunti.");
            return true;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool cutPattern() {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            const int target=*selected_;
            patternClipboard_=doc_->copyPattern(target);
            if(doc_->resetPattern(target)) finishMutation("Pattern "+doc_->patterns()[target].slot()+" tagliato negli appunti e ripristinato a Init. Salva una copia ESX per conservare la modifica.");
            else notifyActivity("Pattern "+doc_->patterns()[target].slot()+" copiato negli appunti (già Init).");
            return true;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool pastePattern() {
        if(!canPastePattern() || !commit()) return false;
        try {
            const int target=*selected_;
            if(doc_->pastePattern(target,*patternClipboard_)) finishMutation("Pattern incollato in "+doc_->patterns()[target].slot()+". Salva una copia ESX per conservare la modifica.");
            else notifyActivity("Il pattern "+doc_->patterns()[target].slot()+" corrisponde già agli appunti.");
            return true;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool resetPattern(bool confirm=true) {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            const int target=*selected_;
            if(doc_->isInitPattern(target)) {notifyActivity("Il pattern "+doc_->patterns()[target].slot()+" è già Init.");return false;}
            if(confirm) {
                const auto refs=doc_->patternSongReferences(target);
                wxString msg=wxString::FromUTF8("Inizializzare il pattern ")+text(doc_->patterns()[target].slot())+wxString::FromUTF8(" · ")+text(doc_->patterns()[target].name)+"?\n";
                msg+=refs.empty()?wxString("Parti, sequenze, effetti e motion sequence verranno riportati ai valori Init (annullabile)."):
                    wxString::Format(wxS("Attenzione: %zu Song attive puntano a questo pattern e riprodurranno il pattern Init."),refs.size());
                wxMessageDialog dlg(this,msg,"Inizializza pattern",wxOK|wxCANCEL|wxICON_WARNING);
                dlg.SetOKLabel("Inizializza");
                if(dlg.ShowModal()!=wxID_OK) return false;
            }
            if(doc_->resetPattern(target)) {finishMutation("Pattern "+doc_->patterns()[target].slot()+" ripristinato a Init.");return true;}
            return false;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool copyPart() {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            partClipboard_=doc_->copyPatternPart(*selected_,part_);
            notifyActivity("Parte "+esx::patternPartName(part_)+" copiata negli appunti.");
            return true;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool cutPart() {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            const int target=*selected_,part=part_;
            partClipboard_=doc_->copyPatternPart(target,part);
            if(doc_->resetPatternPart(target,part)) {updateInspector();if(changed_) changed_();notifyActivity("Parte "+esx::patternPartName(part)+" tagliata negli appunti e azzerata.");}
            else notifyActivity("Parte "+esx::patternPartName(part)+" copiata negli appunti.");
            return true;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool pastePart() {
        if(!canPastePart() || !commit()) return false;
        try {
            const int target=*selected_,part=part_;
            if(doc_->pastePatternPart(target,part,*partClipboard_)) {updateInspector();if(changed_) changed_();notifyActivity("Parte incollata in "+esx::patternPartName(part)+".");}
            else notifyActivity("La parte selezionata corrisponde già agli appunti.");
            return true;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool resetPart() {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            const int target=*selected_,part=part_;
            if(doc_->resetPatternPart(target,part)) {updateInspector();if(changed_) changed_();notifyActivity("Parte "+esx::patternPartName(part)+" inizializzata.");return true;}
            notifyActivity("La parte "+esx::patternPartName(part)+" è già inizializzata.");
            return false;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    bool swapParts(int otherPart) {
        if(!doc_ || !selected_ || !commit()) return false;
        try {
            const int target=*selected_,first=part_;
            if(doc_->swapPatternParts(target,first,otherPart)) {
                part_=otherPart;updateInspector();if(changed_) changed_();
                notifyActivity("Parti "+esx::patternPartName(first)+" e "+esx::patternPartName(otherPart)+" scambiate.");
                return true;
            }
            return false;
        } catch(const std::exception& e) {report(e.what());return false;}
    }
    void swapPartDialog() {
        if(!canSwapPart() || !commit()) return;
        std::vector<int> candidates;
        const auto family=esx::patternPartFamily(part_);
        for(int p=0;p<14;++p) if(p!=part_ && esx::patternPartFamily(p)==family) candidates.push_back(p);
        if(candidates.empty()) return;
        wxDialog dialog(this,wxID_ANY,"Scambia parte",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE);
        auto* box=new wxBoxSizer(wxVERTICAL);
        box->Add(label(&dialog,"Scambia "+text(esx::patternPartName(part_))+" nel pattern "+text(doc_->patterns()[*selected_].slot()),14,true),0,wxALL,16);
        auto* row=new wxBoxSizer(wxHORIZONTAL);
        row->Add(label(&dialog,"Scambia con",11,true),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,12);
        wxArrayString choices;
        for(int p:candidates) choices.Add(text(esx::patternPartName(p))+wxString::FromUTF8(" · ")+assigned(doc_->patterns()[*selected_].assignments[p]));
        auto* picker=new wxChoice(&dialog,wxID_ANY,wxDefaultPosition,wxDefaultSize,choices);picker->SetSelection(0);
        row->Add(picker,1,wxEXPAND);box->Add(row,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
        box->Add(label(&dialog,"Campione, parametri e sequenza delle due parti vengono scambiati. Un solo Annulla ripristina.",10,false,true),0,wxLEFT|wxRIGHT|wxBOTTOM,16);
        auto* buttons=new wxStdDialogButtonSizer;
        auto* apply=new wxButton(&dialog,wxID_OK,"Scambia");buttons->AddButton(apply);
        auto* cancel=new wxButton(&dialog,wxID_CANCEL,"Annulla");buttons->AddButton(cancel);buttons->Realize();cancel->SetDefault();
        box->Add(buttons,0,wxEXPAND|wxALL,16);
        dialog.SetSizerAndFit(box);dialog.CentreOnParent();
        if(dialog.ShowModal()==wxID_OK) swapParts(candidates.at(picker->GetSelection()));
    }
    void transferPatternDialog(esx::PatternTransferMode mode) {
        if(!doc_ || !selected_ || !commit()) return;
        const int source=*selected_;
        const bool isCopy=mode==esx::PatternTransferMode::Copy;
        const bool isMove=mode==esx::PatternTransferMode::Move;
        const bool isSwap=mode==esx::PatternTransferMode::Swap;
        const wxString verb=isCopy?"Copia":isMove?"Sposta":"Scambia";
        wxDialog dialog(this,wxID_ANY,verb+" pattern",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
        auto* box=new wxBoxSizer(wxVERTICAL);
        const auto& src=doc_->patterns()[source];
        box->Add(label(&dialog,verb+" "+text(src.slot())+wxString::FromUTF8(" · ")+text(src.name),16,true),0,wxALL,16);
        auto* desc=label(&dialog,isCopy?
            wxString::FromUTF8("Il pattern viene copiato nello slot scelto, sovrascrivendone il contenuto. I riferimenti nelle Song non cambiano."):
            isMove?wxString::FromUTF8("Il pattern viene spostato nello slot scelto e l'origine viene ripristinata a Init."):
            wxString::FromUTF8("I due pattern si scambiano di posto con tutti i propri 4280 byte."),11);
        desc->Wrap(560);box->Add(desc,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
        std::vector<int> targets;wxArrayString choices;int preferred=-1;
        for(int p=0;p<int(doc_->patterns().size());++p) {
            if(p==source) continue;
            const auto& pat=doc_->patterns()[p];
            const bool init=doc_->isInitPattern(static_cast<std::size_t>(p));
            const auto refs=doc_->patternSongReferences(p);
            wxString title=text(pat.slot())+wxString::FromUTF8(" · ")+text(pat.name);
            if(init) title+=wxString::FromUTF8(" · Init");
            if(!refs.empty()) title+=wxString::Format(wxS(" · %zu Song"),refs.size());
            targets.push_back(p);choices.Add(title);
            if(preferred<0 && !isSwap && init && refs.empty()) preferred=static_cast<int>(targets.size()-1);
        }
        if(preferred<0) preferred=std::min<int>(source<int(targets.size())?source:0,int(targets.size())-1);
        auto* grid=new wxBoxSizer(wxHORIZONTAL);
        grid->Add(label(&dialog,isSwap?"Scambia con":"Destinazione",11,true),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,12);
        auto* destination=new wxChoice(&dialog,wxID_ANY,wxDefaultPosition,wxDefaultSize,choices);destination->SetSelection(preferred);
        grid->Add(destination,1,wxEXPAND);box->Add(grid,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
        auto* details=label(&dialog,"",11);details->SetMinSize(FromDIP(wxSize(560,60)));box->Add(details,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
        auto* songsBox=new wxTextCtrl(&dialog,wxID_ANY,"",wxDefaultPosition,FromDIP(wxSize(560,115)),wxTE_MULTILINE|wxTE_READONLY);
        box->Add(songsBox,1,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
        wxCheckBox* updateSongs=nullptr;
        if(!isCopy) {
            updateSongs=new wxCheckBox(&dialog,wxID_ANY,isMove?"Aggiorna i riferimenti nelle Song (origine → destinazione)":"Aggiorna reciprocamente i riferimenti nelle Song");
            updateSongs->SetValue(true);
            box->Add(updateSongs,0,wxLEFT|wxRIGHT|wxBOTTOM,12);
        }
        auto* warning=label(&dialog,"",10);warning->SetMinSize(FromDIP(wxSize(560,40)));box->Add(warning,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,12);
        wxCheckBox* consent=nullptr;
        if(!isSwap) {
            consent=new wxCheckBox(&dialog,wxID_ANY,"Confermo la sovrascrittura del pattern di destinazione.");
            box->Add(consent,0,wxLEFT|wxRIGHT|wxBOTTOM,16);
        }
        auto* hint=label(&dialog,"Parti, sequenze, BPM, lunghezza, effetti e motion sequence vengono conservati. Un solo Annulla ripristina.",10,false,true);
        hint->Wrap(560);box->Add(hint,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
        auto* buttons=new wxStdDialogButtonSizer;auto* apply=new wxButton(&dialog,wxID_OK,verb);
        buttons->AddButton(apply);auto* cancel=new wxButton(&dialog,wxID_CANCEL,"Annulla");buttons->AddButton(cancel);buttons->Realize();cancel->SetDefault();
        box->Add(buttons,0,wxEXPAND|wxALL,16);
        auto refresh=[&] {
            try {
                const auto p=doc_->previewPatternTransfer(source,targets.at(destination->GetSelection()),mode);
                const auto& dst=doc_->patterns()[p.destination];
                wxString summary=wxString::Format(wxS("Destinazione %s · %s (%s BPM, %d battute)"),
                    text(dst.slot()),text(dst.name),bpm(dst.tempo),dst.bars);
                summary+=p.destinationIsInit?" · slot Init":" · contiene dati personalizzati";
                summary+="\n";
                if(isCopy) {
                    summary+=wxString::Format(wxS("Song su destinazione: %zu (%zu posizioni invariate)."),p.destinationSongs.size(),p.destinationSongPositions);
                } else if(isMove) {
                    summary+=(updateSongs && updateSongs->GetValue())?
                        wxString::Format(wxS("%zu posizioni in %zu Song passeranno a %s."),p.sourceSongPositions,p.sourceSongs.size(),text(dst.slot())):
                        wxString::Format(wxS("%zu posizioni in %zu Song resteranno su %s (Init)."),p.sourceSongPositions,p.sourceSongs.size(),text(src.slot()));
                } else {
                    summary+=(updateSongs && updateSongs->GetValue())?
                        wxString::Format(wxS("Scambio Song: %zu posizioni su %s ↔ %zu su %s."),p.sourceSongPositions,text(src.slot()),p.destinationSongPositions,text(dst.slot())):
                        wxString::FromUTF8("I riferimenti nelle Song resteranno invariati.");
                }
                details->SetLabel(summary);details->Wrap(560);
                wxString rows="Song sull'origine ("+text(src.slot())+"):\n"+formatSongReferences(p.sourceSongs);
                rows+="\nSong sulla destinazione ("+text(dst.slot())+"):\n"+formatSongReferences(p.destinationSongs);
                songsBox->ChangeValue(rows);
                if(isSwap) {
                    warning->SetLabel("Nessun dato dei pattern viene eliminato dallo scambio.");
                    apply->Enable(true);
                } else {
                    const bool needsConsent=!p.destinationIsInit || !p.destinationSongs.empty();
                    consent->Enable(needsConsent);
                    if(needsConsent) {
                        wxString warn="Attenzione: ";
                        if(!p.destinationIsInit) warn+="il pattern di destinazione non è Init e verrà sovrascritto";
                        if(!p.destinationIsInit && !p.destinationSongs.empty()) warn+="; ";
                        if(!p.destinationSongs.empty()) warn+=wxString::Format(wxS("%zu Song puntano già alla destinazione"),p.destinationSongs.size());
                        warn+=".";
                        warning->SetLabel(warn);
                    } else {
                        warning->SetLabel("Lo slot di destinazione è Init e non è usato da alcuna Song: nessuna conferma aggiuntiva richiesta.");
                    }
                    apply->Enable(!needsConsent || consent->GetValue());
                }
                warning->Wrap(560);
            } catch(const std::exception& e) {
                details->SetLabel(wxString::FromUTF8(e.what()));details->Wrap(560);
                songsBox->Clear();warning->SetLabel("");if(consent) consent->Disable();apply->Disable();
            }
            dialog.Layout();
        };
        destination->Bind(wxEVT_CHOICE,[&](wxCommandEvent&){if(consent) consent->SetValue(false);refresh();});
        if(updateSongs) updateSongs->Bind(wxEVT_CHECKBOX,[&](wxCommandEvent&){refresh();});
        if(consent) consent->Bind(wxEVT_CHECKBOX,[&](wxCommandEvent&){refresh();});
        dialog.SetSizer(box);refresh();dialog.Fit();dialog.SetMinSize(dialog.GetSize());dialog.CentreOnParent();
        if(dialog.ShowModal()!=wxID_OK) return;
        try {
            const int target=targets.at(destination->GetSelection());
            const bool remap=updateSongs?updateSongs->GetValue():false;
            const bool allow=consent?consent->GetValue():true;
            if(doc_->transferPattern(source,target,mode,remap,allow)) {
                selected_=target;
                if(bank_->GetSelection()>0 && target/64!=bank_->GetSelection()-1) bank_->SetSelection(0);
                if(!search_->GetValue().empty()) search_->ChangeValue("");
                finishMutation((isCopy?"Pattern copiato in ":isMove?"Pattern spostato in ":"Pattern scambiato con ")+doc_->patterns()[target].slot()+". Salva una copia ESX per conservare la modifica.");
            }
        } catch(const std::exception& e) {report(e.what());}
    }
    bool commit() {
        if(!committing_) flushPartParameter();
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
    void patternContextMenu(wxDataViewEvent& event) {
        if(!doc_) return;
        const auto item=event.GetItem();
        if(!item.IsOk()) return;
        const int row=list_->ItemToRow(item);
        if(row<0 || row>=int(visible_.size())) return;
        const int target=visible_[row];
        if(!selected_ || *selected_!=target) {
            if(!commit()) return;
            selected_=target;part_=0;filter();
        }
        list_->SetFocus();
        enum { idCopy=100, idCut, idPaste, idCopyTo, idMoveTo, idSwapTo, idRename, idReset };
        wxMenu menu;
        auto add=[&](int id,const wxString& title,bool enabled){menu.Append(id,title);menu.Enable(id,enabled);};
        add(idCopy,"Copia pattern",true);
        add(idCut,"Taglia pattern",true);
        add(idPaste,"Incolla pattern",canPastePattern());
        menu.AppendSeparator();
        add(idCopyTo,wxString::FromUTF8("Copia pattern in…"),true);
        add(idMoveTo,wxString::FromUTF8("Sposta pattern in…"),true);
        add(idSwapTo,wxString::FromUTF8("Scambia pattern con…"),true);
        menu.AppendSeparator();
        add(idRename,"Rinomina pattern",true);
        add(idReset,wxString::FromUTF8("Inizializza pattern…"),!doc_->isInitPattern(*selected_));
        const int action=list_->GetPopupMenuSelectionFromUser(menu);
        switch(action) {
            case idCopy: copyPattern(); break;
            case idCut: cutPattern(); break;
            case idPaste: pastePattern(); break;
            case idCopyTo: transferPatternDialog(esx::PatternTransferMode::Copy); break;
            case idMoveTo: transferPatternDialog(esx::PatternTransferMode::Move); break;
            case idSwapTo: transferPatternDialog(esx::PatternTransferMode::Swap); break;
            case idRename: renamePatternFocus(); break;
            case idReset: resetPattern(true); break;
            default: break;
        }
    }
    void partContextMenu(int row) {
        if(!doc_ || !selected_ || row<0 || row>=14) return;
        selectPart(row,true);
        enum { idCopy=200, idCut, idPaste, idReset, idSwapBase=300 };
        wxMenu menu;
        auto add=[&](int id,const wxString& title,bool enabled){menu.Append(id,title);menu.Enable(id,enabled);};
        add(idCopy,"Copia parte",true);
        add(idCut,"Taglia parte",true);
        add(idPaste,"Incolla parte",canPastePart());
        menu.AppendSeparator();
        const auto family=esx::patternPartFamily(part_);
        auto* swapMenu=new wxMenu;
        int swapCount=0;
        for(int p=0;p<14;++p) if(p!=part_ && esx::patternPartFamily(p)==family) {
            swapMenu->Append(idSwapBase+p,text(esx::patternPartName(p))+wxString::FromUTF8(" · ")+assigned(doc_->patterns()[*selected_].assignments[p]));
            ++swapCount;
        }
        auto* swapItem=menu.AppendSubMenu(swapMenu,"Scambia parte con");
        swapItem->Enable(swapCount>0);
        add(idReset,"Inizializza parte",true);
        const int action=rows_[row].panel->GetPopupMenuSelectionFromUser(menu);
        if(action==idCopy) copyPart();
        else if(action==idCut) cutPart();
        else if(action==idPaste) pastePart();
        else if(action==idReset) resetPart();
        else if(action>=idSwapBase && action<idSwapBase+14) swapParts(action-idSwapBase);
    }
    void report(const std::string& message) {if(error_) {error_(message);return;}const auto value=wxString::FromUTF8(message);CallAfter([this,value]{if(!IsBeingDeleted()) wxMessageBox(value,"Pattern",wxOK|wxICON_ERROR,this);});}
};
