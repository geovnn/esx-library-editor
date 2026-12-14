#pragma once
#include "esx.hpp"
#include "song_playback.hpp"
#include <wx/wx.h>
#include <wx/dataview.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// Song editor: the 64 songs on the left; name, tempo, switches, next song and
// the chain of pattern positions of the selected song on the right. Every
// change is one undo step in the document history.
class SongPanel final : public wxPanel {
    esx::Document* doc_=nullptr;
    int selected_=0,position_=0;
    bool updating_=false,committing_=false,nameDirty_=false,tempoDirty_=false;
    wxDataViewListCtrl *list_{},*positions_{};
    wxStaticText *slot_{},*eventNote_{};
    wxTextCtrl *name_{},*tempo_{};
    wxCheckBox *tempoLock_{},*muteHold_{};
    wxChoice *next_{},*pattern_{},*offset_{};
    wxButton *insert_{},*remove_{},*up_{},*down_{};
    wxButton* play_{};
    wxCheckBox* loop_{};
    wxStaticText* playhead_{};
    wxTimer playbackTimer_{this};
    bool playback_=false;
    std::function<std::optional<std::string>()> externalStatus_;
    std::function<void(int,bool)> startSong_;
    std::function<void()> stopSong_;
    std::function<esx::SongPlayhead()> songCursor_;
    std::vector<int> nextValues_;
    std::vector<wxString> patternLabels_;
    std::function<void()> changed_;
    std::function<void(const std::string&)> error_,activity_;
    std::function<bool(const wxString&)> confirm_;
    static wxString text(const std::string& value) {return wxString::From8BitData(value.data(),value.size());}
    static wxString bpm(double value) {auto s=wxString::Format(wxS("%.1f"),value);s.Replace(".",",");return s;}
    static wxString offsetText(int value) {return value>0?wxString::Format(wxS("+%d"),value):value<0?wxString::FromUTF8("−")+wxString::Format(wxS("%d"),-value):wxString("0");}
    static wxStaticText* label(wxWindow* parent,const wxString& value,bool bold=false,bool muted=false) {
        auto* l=new wxStaticText(parent,wxID_ANY,value);
        if(bold) l->SetFont(l->GetFont().Bold());
        if(muted) l->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
        return l;
    }
    wxString patternLabel(int number) const {
        if(!doc_ || number<0 || number>=int(doc_->patterns().size())) return wxString::Format(wxS("%d"),number);
        const auto& p=doc_->patterns()[std::size_t(number)];
        return text(p.slot())+wxString::FromUTF8(" · ")+text(p.name);
    }
    wxString songLabel(int number) const {
        const auto& s=doc_->songs()[std::size_t(number)];
        return text(s.slot())+(s.name.empty()?wxString():wxString::FromUTF8(" · ")+text(s.name));
    }
    void notifyActivity(const wxString& message) const {if(activity_) activity_(message.utf8_string());}
    void report(const std::string& message) {
        if(error_) {error_(message);return;}
        const auto value=wxString::FromUTF8(message);
        CallAfter([this,value]{if(!IsBeingDeleted()) wxMessageBox(value,"Song",wxOK|wxICON_ERROR,this);});
    }
    bool confirm(const wxString& message) {
        if(confirm_) return confirm_(message);
        wxMessageDialog dialog(this,message,"Elimina posizione",wxYES_NO|wxNO_DEFAULT|wxICON_WARNING);
        dialog.SetYesNoLabels("Elimina","Annulla");
        return dialog.ShowModal()==wxID_YES;
    }
    // Runs one document edit; refreshes and notifies when something changed.
    template<class Edit> bool apply(Edit edit,const wxString& message) {
        if(!doc_ || !commit()) return false;
        if(!externalStatus_) halt();
        try {
            if(!edit()) {update();return false;}
            update();if(changed_) changed_();
            notifyActivity(message+wxString::FromUTF8(" Salva una copia ESX per conservare la modifica."));
            return true;
        } catch(const std::exception& e) {report(e.what());update();return false;}
    }
    void fillList() {
        const bool rebuild=list_->GetItemCount()!=esx::songCount;
        if(rebuild) list_->DeleteAllItems();
        for(int i=0;i<esx::songCount;++i) {
            const auto& s=doc_->songs()[std::size_t(i)];
            const wxString values[]={text(s.slot()),text(s.name),bpm(s.tempo),wxString::Format(wxS("%d"),s.length),s.events?wxString::Format(wxS("%d"),s.events):wxString()};
            if(rebuild) {wxVector<wxVariant> row;for(const auto& v:values) row.push_back(v);list_->AppendItem(row);}
            else for(unsigned c=0;c<5;++c) if(list_->GetTextValue(unsigned(i),c)!=values[c]) list_->SetTextValue(values[c],unsigned(i),c);
        }
        if(list_->GetSelectedRow()!=selected_) list_->SelectRow(unsigned(selected_));
    }
    void fillPositions(const esx::Song& song) {
        const auto events=doc_->songPositionEvents(std::size_t(selected_));
        const int rows=int(song.positions.size());
        while(positions_->GetItemCount()>rows) positions_->DeleteItem(unsigned(positions_->GetItemCount()-1));
        for(int i=0;i<rows;++i) {
            const auto& p=song.positions[std::size_t(i)];
            const wxString values[]={wxString::Format(wxS("%d"),i+1),patternLabel(p.pattern),offsetText(p.noteOffset),events[std::size_t(i)]?wxString::Format(wxS("%d"),events[std::size_t(i)]):wxString()};
            if(i>=positions_->GetItemCount()) {wxVector<wxVariant> row;for(const auto& v:values) row.push_back(v);positions_->AppendItem(row);}
            else for(unsigned c=0;c<4;++c) if(positions_->GetTextValue(unsigned(i),c)!=values[c]) positions_->SetTextValue(values[c],unsigned(i),c);
        }
        position_=std::clamp(position_,0,rows-1);
        if(positions_->GetSelectedRow()!=position_) {positions_->SelectRow(unsigned(position_));positions_->EnsureVisible(positions_->RowToItem(position_));}
    }
    void update() {
        updating_=true;
        const bool valid=doc_!=nullptr;
        play_->Enable(valid && bool(startSong_));loop_->Enable(valid && !playback_);
        for(wxWindow* w:{static_cast<wxWindow*>(name_),static_cast<wxWindow*>(tempo_),static_cast<wxWindow*>(tempoLock_),static_cast<wxWindow*>(muteHold_),static_cast<wxWindow*>(next_),
                         static_cast<wxWindow*>(pattern_),static_cast<wxWindow*>(offset_),static_cast<wxWindow*>(positions_)}) w->Enable(valid);
        if(!valid) {
            list_->DeleteAllItems();positions_->DeleteAllItems();slot_->SetLabel("");name_->ChangeValue("");tempo_->ChangeValue("");
            eventNote_->SetLabel("");for(auto* b:{insert_,remove_,up_,down_}) b->Disable();
            nameDirty_=tempoDirty_=false;updating_=false;return;
        }
        fillList();
        const auto& song=doc_->songs()[std::size_t(selected_)];
        slot_->SetLabel(text(song.slot()));
        if(!nameDirty_) name_->ChangeValue(text(song.name));
        if(!tempoDirty_) tempo_->ChangeValue(bpm(song.tempo));
        tempoLock_->SetValue(song.tempoLock);muteHold_->SetValue(song.muteHold);
        std::vector<int> nextValues{0};wxArrayString nextLabels;nextLabels.Add("Off");
        for(int i=1;i<=esx::songCount;++i) {nextValues.push_back(i);nextLabels.Add(songLabel(i-1));}
        if(song.nextSong>esx::songCount) {nextValues.push_back(song.nextSong);nextLabels.Add(wxString::Format(wxS("Valore esistente (%d)"),song.nextSong));}
        bool sameNext=nextValues==nextValues_ && next_->GetCount()==nextLabels.size();
        for(unsigned i=0;sameNext && i<nextLabels.size();++i) sameNext=next_->GetString(i)==nextLabels[i];
        if(!sameNext) {next_->Set(nextLabels);nextValues_=nextValues;}
        next_->SetSelection(int(std::find(nextValues_.begin(),nextValues_.end(),song.nextSong)-nextValues_.begin()));
        std::vector<wxString> patterns;for(int i=0;i<int(doc_->patterns().size());++i) patterns.push_back(patternLabel(i));
        if(patterns!=patternLabels_) {wxArrayString items;for(const auto& p:patterns) items.Add(p);pattern_->Set(items);patternLabels_=patterns;}
        fillPositions(song);
        const auto& current=song.positions[std::size_t(position_)];
        pattern_->SetSelection(current.pattern);offset_->SetSelection(current.noteOffset+24);
        const auto problem=doc_->songEventProblem();
        const bool structural=song.events==0 || problem.empty();
        insert_->Enable(structural && song.length<esx::songMaxPositions);remove_->Enable(structural && song.length>1);
        up_->Enable(structural && position_>0);down_->Enable(structural && position_<song.length-1);
        // A short line; the details are in the tooltip, so the note never needs wrapping.
        wxString note,tip;
        if(song.events>0 && !problem.empty()) {
            note=wxString::FromUTF8("Eventi non riconosciuti: posizioni bloccate");
            tip=wxString::FromUTF8(problem+" Pattern e trasposizione restano modificabili; inserire, eliminare o spostare posizioni è disattivato.");
        } else if(song.events>0) {
            note=wxString::Format(wxString::FromUTF8("%d eventi registrati: seguono le posizioni"),song.events);
            tip=wxString::FromUTF8("Eventi registrati sulla ESX-1 (mute, parametri, note, tempo). Inserendo, eliminando o spostando una posizione restano sulla loro posizione; eliminando una posizione si eliminano anche i suoi eventi.");
        } else {note=wxString::FromUTF8("Nessun evento registrato");tip=note+".";}
        if(eventNote_->GetLabel()!=note) {eventNote_->SetLabel(note);Layout();}
        eventNote_->SetToolTip(tip);
        updating_=false;
    }
    void choosePosition() {
        if(updating_ || !doc_) return;
        const int row=positions_->GetSelectedRow();
        if(row<0) return;
        if(!commit()) return;
        halt();position_=row;update();
    }
    void changePosition() {
        if(updating_ || !doc_ || pattern_->GetSelection()<0 || offset_->GetSelection()<0) return;
        const esx::SongPosition value{pattern_->GetSelection(),offset_->GetSelection()-24};
        apply([&]{return doc_->setSongPosition(std::size_t(selected_),position_,value);},
              wxString::Format(wxS("Song %s, posizione %d: %s, trasposizione %s."),text(doc_->songs()[std::size_t(selected_)].slot()),position_+1,patternLabel(value.pattern),offsetText(value.noteOffset)));
    }
    void changeSwitch(esx::SongParameter parameter,wxCheckBox* box) {
        if(updating_ || !doc_) return;
        const bool on=box->GetValue();
        apply([&]{return doc_->setSongParameter(std::size_t(selected_),parameter,on?1:0);},
              wxString::Format(wxS("Song %s: %s %s."),text(doc_->songs()[std::size_t(selected_)].slot()),parameter==esx::SongParameter::TempoLock?"Tempo lock":"Mute hold",on?"attivo":"disattivato"));
    }
    void changeNext() {
        if(updating_ || !doc_) return;
        const int item=next_->GetSelection();
        if(item<0 || std::size_t(item)>=nextValues_.size()) return;
        const int value=nextValues_[std::size_t(item)];
        if(value>esx::songCount) {update();return;} // existing out-of-range value kept
        apply([&]{return doc_->setSongParameter(std::size_t(selected_),esx::SongParameter::NextSong,value);},
              wxString::Format(wxS("Song %s: song successiva %s."),text(doc_->songs()[std::size_t(selected_)].slot()),value?text(doc_->songs()[std::size_t(value-1)].slot()):wxString("Off")));
    }
public:
    explicit SongPanel(wxWindow* parent):wxPanel(parent,wxID_ANY) {
        SetName("Song");
        auto* main=new wxBoxSizer(wxHORIZONTAL);
        auto* browser=new wxPanel(this);auto* left=new wxBoxSizer(wxVERTICAL);auto* transport=new wxBoxSizer(wxHORIZONTAL);
        play_=new wxButton(browser,wxID_ANY,"Play Song");play_->SetName("Play Song");
        play_->SetToolTip(wxString::FromUTF8("Riproduce la Song selezionata dalla prima posizione, con gli eventi registrati e le Song successive. Le modifiche interrompono l'ascolto."));
        loop_=new wxCheckBox(browser,wxID_ANY,"Loop");loop_->SetName("Loop Song");
        loop_->SetToolTip(wxString::FromUTF8("Ripete la catena quando l'ultima Song ha Song successiva Off. I collegamenti ciclici fra Song si ripetono anche con Loop disattivato."));
        transport->Add(play_,0,wxRIGHT,8);transport->Add(loop_,0,wxALIGN_CENTER_VERTICAL);left->Add(transport,0,wxEXPAND|wxBOTTOM,5);
        playhead_=label(browser,wxString::FromUTF8("—"),false,true);playhead_->SetName("Posizione di ascolto Song");
        left->Add(playhead_,0,wxEXPAND|wxBOTTOM,8);
        list_=new wxDataViewListCtrl(browser,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxDV_SINGLE|wxDV_ROW_LINES|wxBORDER_THEME);list_->SetName("Elenco song");
        for(const auto& [title,width]:std::vector<std::pair<const char*,int>>{{"Slot",48},{"Nome",100},{"BPM",64},{"Pos.",44},{"Eventi",56}})
            list_->AppendTextColumn(wxString::FromUTF8(title),wxDATAVIEW_CELL_INERT,FromDIP(width));
        list_->SetMinSize(wxSize(FromDIP(200),FromDIP(120)));
        left->Add(list_,1,wxEXPAND);browser->SetSizer(left);main->Add(browser,1,wxEXPAND|wxRIGHT,14);
        auto* inspector=new wxPanel(this);inspector->SetMinSize(wxSize(FromDIP(380),-1));
        auto* right=new wxBoxSizer(wxVERTICAL);
        auto* title=new wxBoxSizer(wxHORIZONTAL);
        slot_=label(inspector,"",true);title->Add(slot_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);
        name_=new wxTextCtrl(inspector,wxID_ANY,"",wxDefaultPosition,wxDefaultSize,wxTE_PROCESS_ENTER|wxBORDER_NONE);name_->SetMaxLength(8);name_->SetName("Nome song");
        name_->SetFont(name_->GetFont().Bold().MakeLarger());name_->SetMinSize(wxSize(0,-1));
        name_->SetToolTip(wxString::FromUTF8("Nome della song: fino a 8 caratteri stampabili senza accenti; vuoto per una song senza nome. Invio o cambio focus confermano; Esc annulla."));
        title->Add(name_,1,wxALIGN_CENTER_VERTICAL);right->Add(title,0,wxEXPAND|wxBOTTOM,10);
        auto* grid=new wxFlexGridSizer(2,6,10);grid->AddGrowableCol(1);
        auto add=[&](const char* caption,wxWindow* control,const char* tip,int flags=wxEXPAND) {
            auto* l=label(inspector,wxString::FromUTF8(caption));l->SetToolTip(wxString::FromUTF8(tip));control->SetToolTip(wxString::FromUTF8(tip));
            grid->Add(l,0,wxALIGN_CENTER_VERTICAL);grid->Add(control,1,flags|wxALIGN_CENTER_VERTICAL);
        };
        tempo_=new wxTextCtrl(inspector,wxID_ANY,"",wxDefaultPosition,FromDIP(wxSize(80,-1)),wxTE_PROCESS_ENTER);tempo_->SetName("Tempo song");
        add("BPM",tempo_,"Tempo della song, 20,0–300,0 BPM con un decimale. Invio o cambio focus confermano; Esc annulla.",0);
        tempoLock_=new wxCheckBox(inspector,wxID_ANY,"");tempoLock_->SetName("Tempo lock");
        add("Tempo lock",tempoLock_,"Attivo: la song suona sempre al suo tempo. Disattivo: ogni pattern usa il proprio tempo.",0);
        muteHold_=new wxCheckBox(inspector,wxID_ANY,"");muteHold_->SetName("Mute hold");
        add("Mute hold",muteHold_,"Attivo: lo stato di mute resta da un pattern al successivo invece di tornare a quello salvato nel pattern.",0);
        next_=new wxChoice(inspector,wxID_ANY);next_->SetName("Song successiva");next_->SetMinSize(wxSize(0,-1));
        add("Song successiva",next_,"Song che parte al termine di questa, oppure Off.");
        right->Add(grid,0,wxEXPAND|wxBOTTOM,10);
        right->Add(label(inspector,"Posizioni",true),0,wxBOTTOM,3);
        eventNote_=label(inspector,"",false,true);eventNote_->SetName("Eventi della song");eventNote_->SetWindowVariant(wxWINDOW_VARIANT_SMALL);right->Add(eventNote_,0,wxEXPAND|wxBOTTOM,6);
        positions_=new wxDataViewListCtrl(inspector,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxDV_SINGLE|wxDV_ROW_LINES|wxBORDER_THEME);positions_->SetName("Posizioni della song");
        for(const auto& [caption,width]:std::vector<std::pair<const char*,int>>{{"Pos.",44},{"Pattern",160},{"Trasp.",56},{"Eventi",56}})
            positions_->AppendTextColumn(wxString::FromUTF8(caption),wxDATAVIEW_CELL_INERT,FromDIP(width));
        positions_->SetMinSize(wxSize(-1,FromDIP(90)));right->Add(positions_,1,wxEXPAND|wxBOTTOM,8);
        auto* edit=new wxFlexGridSizer(2,6,10);edit->AddGrowableCol(1);
        pattern_=new wxChoice(inspector,wxID_ANY);pattern_->SetName("Pattern della posizione");pattern_->SetMinSize(wxSize(0,-1));
        pattern_->SetToolTip(wxString::FromUTF8("Pattern suonato nella posizione selezionata."));
        offset_=new wxChoice(inspector,wxID_ANY);offset_->SetName("Trasposizione della posizione");
        offset_->SetToolTip(wxString::FromUTF8("Trasposizione delle parti Keyboard nella posizione selezionata, da −24 a +24 semitoni."));
        for(int v=-24;v<=24;++v) offset_->Append(offsetText(v));
        edit->Add(label(inspector,"Pattern"),0,wxALIGN_CENTER_VERTICAL);edit->Add(pattern_,1,wxEXPAND);
        edit->Add(label(inspector,"Trasposizione"),0,wxALIGN_CENTER_VERTICAL);edit->Add(offset_,0);
        right->Add(edit,0,wxEXPAND|wxBOTTOM,8);
        auto* buttons=new wxBoxSizer(wxHORIZONTAL);
        insert_=new wxButton(inspector,wxID_ANY,"Inserisci");insert_->SetName("Inserisci posizione");
        insert_->SetToolTip(wxString::FromUTF8("Inserisce dopo la posizione selezionata una copia del suo pattern e della trasposizione, senza eventi."));
        remove_=new wxButton(inspector,wxID_ANY,"Elimina");remove_->SetName("Elimina posizione");
        remove_->SetToolTip(wxString::FromUTF8("Elimina la posizione selezionata con i suoi eventi registrati (Canc)."));
        up_=new wxButton(inspector,wxID_ANY,wxString::FromUTF8("↑"),wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);up_->SetName("Sposta posizione su");
        up_->SetToolTip(wxString::FromUTF8("Sposta la posizione selezionata, con i suoi eventi, prima della precedente."));
        down_=new wxButton(inspector,wxID_ANY,wxString::FromUTF8("↓"),wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);down_->SetName("Sposta posizione giù");
        down_->SetToolTip(wxString::FromUTF8("Sposta la posizione selezionata, con i suoi eventi, dopo la successiva."));
        buttons->Add(insert_,0,wxRIGHT,6);buttons->Add(remove_,0,wxRIGHT,12);buttons->Add(up_,0,wxRIGHT,6);buttons->Add(down_,0);
        right->Add(buttons,0);
        inspector->SetSizer(right);main->Add(inspector,0,wxEXPAND);
        auto* outer=new wxBoxSizer(wxVERTICAL);outer->Add(main,1,wxEXPAND|wxALL,16);SetSizer(outer);
        list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[this](wxDataViewEvent&){
            if(updating_ || !doc_) return;
            const int row=list_->GetSelectedRow();
            if(row<0 || row==selected_) return;
            if(!commit()) {update();return;}
            halt();selected_=row;position_=0;update();
        });
        list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,[this](wxDataViewEvent&){name_->SetFocus();name_->SelectAll();});
        positions_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[this](wxDataViewEvent&){choosePosition();});
        positions_->Bind(wxEVT_KEY_DOWN,[this](wxKeyEvent& e){
            if((e.GetKeyCode()==WXK_DELETE || e.GetKeyCode()==WXK_BACK) && remove_->IsEnabled()) removePosition();
            else if(e.AltDown() && e.GetKeyCode()==WXK_UP && up_->IsEnabled()) movePosition(-1);
            else if(e.AltDown() && e.GetKeyCode()==WXK_DOWN && down_->IsEnabled()) movePosition(1);
            else e.Skip();
        });
        name_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!updating_) {if(!externalStatus_) halt();nameDirty_=true;}});
        tempo_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){if(!updating_) {if(!externalStatus_) halt();tempoDirty_=true;}});
        for(auto* field:{name_,tempo_}) {
            field->Bind(wxEVT_TEXT_ENTER,[this](wxCommandEvent&){commit();});
            field->Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){commit();e.Skip();});
            field->Bind(wxEVT_KEY_DOWN,[this,field](wxKeyEvent& e){
                if(e.GetKeyCode()!=WXK_ESCAPE || !doc_) {e.Skip();return;}
                const auto& song=doc_->songs()[std::size_t(selected_)];
                if(field==name_) {nameDirty_=false;name_->ChangeValue(text(song.name));} else {tempoDirty_=false;tempo_->ChangeValue(bpm(song.tempo));}
            });
        }
        tempoLock_->Bind(wxEVT_CHECKBOX,[this](wxCommandEvent&){changeSwitch(esx::SongParameter::TempoLock,tempoLock_);});
        muteHold_->Bind(wxEVT_CHECKBOX,[this](wxCommandEvent&){changeSwitch(esx::SongParameter::MuteHold,muteHold_);});
        next_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){changeNext();});
        pattern_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){changePosition();});
        offset_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){changePosition();});
        insert_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){insertPosition();});
        remove_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){removePosition();});
        up_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){movePosition(-1);});
        down_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){movePosition(1);});
        play_->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){togglePlayback();});
        Bind(wxEVT_TIMER,[this](wxTimerEvent&){pollPlayback();},playbackTimer_.GetId());
        update();
    }
    void callbacks(std::function<void()> changed,std::function<void(const std::string&)> error={},std::function<void(const std::string&)> activity={},std::function<bool(const wxString&)> confirm={}) {
        changed_=std::move(changed);error_=std::move(error);activity_=std::move(activity);confirm_=std::move(confirm);
    }
    void playbackCallbacks(std::function<void(int,bool)> start,std::function<void()> stop,std::function<esx::SongPlayhead()> cursor) {
        startSong_=std::move(start);stopSong_=std::move(stop);songCursor_=std::move(cursor);play_->Enable(doc_ && bool(startSong_));
    }
    void externalPlaybackStatus(std::function<std::optional<std::string>()> status={}) {
        externalStatus_=std::move(status);
        play_->SetToolTip(externalStatus_?wxString::FromUTF8("Riproduce la Song con le modifiche non salvate. Step aggiornati durante l’ascolto; altri cambiamenti riavviano il trasporto."):wxString::FromUTF8("Riproduce la Song selezionata dalla prima posizione, con gli eventi registrati e le Song successive. Le modifiche interrompono l'ascolto."));
    }
    void resetSongPlayback() {
        playback_=false;playbackTimer_.Stop();play_->SetLabel("Play Song");loop_->Enable(doc_!=nullptr);playhead_->SetLabel(wxString::FromUTF8("—"));
    }
    void halt() {if(playback_ && stopSong_) stopSong_();resetSongPlayback();}
    void togglePlayback() {
        if(playback_) {halt();return;}
        if(!doc_ || !startSong_ || !commit()) return;
        try {
            startSong_(selected_,loop_->GetValue());playback_=true;loop_->Disable();play_->SetLabel("Stop Song");playbackTimer_.Start(30);pollPlayback();
        } catch(const std::exception& e) {halt();report(e.what());}
    }
    void pollPlayback() {
        if(!playback_) return;
        if(externalStatus_) if(auto status=externalStatus_()) {playhead_->SetLabel(wxString::FromUTF8(*status));return;}
        const auto head=songCursor_?songCursor_():esx::SongPlayhead{};
        if(!doc_ || head.song<0 || head.song>=int(doc_->songs().size()) || head.position<0 || head.position>=doc_->songs()[head.song].length || head.step<0) {halt();return;}
        if(head.song!=selected_ || head.position!=position_) {selected_=head.song;position_=head.position;nameDirty_=tempoDirty_=false;update();}
        playhead_->SetLabel(wxString::Format(wxS("Song %02d · pos. %d · batt. %d · step %d"),head.song+1,head.position+1,head.step/16+1,head.step%16+1));
    }
    // Shows the document (nullptr clears the panel), keeping the selected song.
    void refresh(esx::Document* doc) {
        if(doc_!=doc) {halt();doc_=doc;selected_=0;position_=0;nameDirty_=tempoDirty_=false;patternLabels_.clear();nextValues_.clear();}
        update();
    }
    void selectSong(int song) {if(doc_ && song>=0 && song<esx::songCount && commit()) {halt();selected_=song;position_=0;update();}}
    void selectPosition(int position) {if(doc_ && commit()) {halt();position_=position;update();}}
    int selectedSong() const {return selected_;}
    int selectedPosition() const {return position_;}
    bool listFocused() const {return list_->HasFocus() || positions_->HasFocus();}
    // Writes a pending name or tempo; false when the input is invalid.
    bool commit() {
        if(committing_ || updating_ || !doc_ || (!nameDirty_ && !tempoDirty_)) return true;
        if(!externalStatus_) halt();committing_=true;
        const auto previous=doc_->songs()[std::size_t(selected_)];
        try {
            int tenths=0;
            if(tempoDirty_) {
                auto input=tempo_->GetValue();input.Trim(true).Trim(false);input.Replace(",",".");double value=0;
                if(!input.ToCDouble(&value) || !std::isfinite(value) || value<20 || value>300 || std::abs(value*10-std::round(value*10))>.00001)
                    throw std::runtime_error("Tempo della song: da 20,0 a 300,0 BPM, con un solo decimale.");
                tenths=static_cast<int>(std::lround(value*10));
            }
            bool changed=false;
            if(nameDirty_) {auto value=name_->GetValue().utf8_string();while(!value.empty() && value.back()==' ') value.pop_back();changed=doc_->renameSong(std::size_t(selected_),value);}
            if(tempoDirty_) changed=doc_->setSongTempo(std::size_t(selected_),tenths)||changed;
            nameDirty_=tempoDirty_=false;committing_=false;update();
            if(changed) {if(changed_) changed_();notifyActivity(wxString::Format(wxS("Song %s aggiornata. Salva una copia ESX per conservare la modifica."),text(previous.slot())));}
            return true;
        } catch(const std::exception& e) {
            nameDirty_=tempoDirty_=false;name_->ChangeValue(text(previous.name));tempo_->ChangeValue(bpm(previous.tempo));committing_=false;report(e.what());return false;
        }
    }
    // Same paths as the buttons.
    bool insertPosition() {
        if(!doc_) return false;
        const auto song=doc_->songs()[std::size_t(selected_)];const auto value=song.positions[std::size_t(position_)];const int at=position_+1;
        const bool done=apply([&]{return doc_->insertSongPosition(std::size_t(selected_),at,value);},
                              wxString::Format(wxS("Song %s: posizione %d inserita con %s."),text(song.slot()),at+1,patternLabel(value.pattern)));
        if(done) {position_=at;update();}
        return done;
    }
    bool removePosition() {
        if(!doc_) return false;
        const auto song=doc_->songs()[std::size_t(selected_)];const int at=position_;
        const int events=doc_->songPositionEvents(std::size_t(selected_))[std::size_t(at)];
        if(events>0 && !confirm(wxString::Format(wxString::FromUTF8("La posizione %d ha %d eventi registrati, che verranno eliminati con la posizione. Continuare?"),at+1,events))) return false;
        return apply([&]{return doc_->removeSongPosition(std::size_t(selected_),at);},
                     events?wxString::Format(wxS("Song %s: posizione %d eliminata con %d eventi."),text(song.slot()),at+1,events):wxString::Format(wxS("Song %s: posizione %d eliminata."),text(song.slot()),at+1));
    }
    bool movePosition(int delta) {
        if(!doc_) return false;
        const auto song=doc_->songs()[std::size_t(selected_)];const int from=position_,to=position_+delta;
        if(to<0 || to>=song.length) return false;
        const bool done=apply([&]{return doc_->moveSongPosition(std::size_t(selected_),from,to);},
                              wxString::Format(wxS("Song %s: posizione %d spostata in %d."),text(song.slot()),from+1,to+1));
        if(done) {position_=to;update();}
        return done;
    }
};
