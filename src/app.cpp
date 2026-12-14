#include "esx.hpp"
#include "audio.hpp"
#ifdef ESX_ENABLE_EMULATOR
#include "emulator_player.hpp"
#endif
#include "pattern_playback.hpp"
#include "wave_view.hpp"
#include "slice_panel.hpp"
#include "pattern_panel.hpp"
#include "song_panel.hpp"
#include "global_panel.hpp"
#include "file_dialog.hpp"
#include <wx/wx.h>
#ifdef __WXMAC__
#include "document_window.hpp"
#endif
#include <wx/dataview.h>
#include <wx/cmdline.h>
#include <wx/dnd.h>
#include <wx/display.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/notebook.h>
#include <wx/scrolwin.h>
#include <wx/srchctrl.h>
#include <wx/stopwatch.h>
#include <wx/textdlg.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <set>

namespace {
// Keep source text independent of the process locale: UTF-8 conversions for
// visible literals and wxS for printf formats. wxGTK startup is tested in C locale.
enum { idExportWav=wxID_HIGHEST+1, idRenameSample, idImportWav, idReplaceWav, idDeleteSamples, idCopySample, idMoveSample, idRenameLibrary, idMoveLibrary, idSwapSample };
enum { idContextCut=idSwapSample+1, idContextCopy, idContextPaste, idContextSelectAll, idEditSlices };
enum { idCopyPattern=idEditSlices+1, idCutPattern, idPastePattern, idCopyPatternTo, idMovePatternTo, idSwapPattern, idRenamePattern, idResetPattern, idCopyPart, idCutPart, idPastePart, idSwapPart, idResetPart };
#ifdef ESX_ENABLE_EMULATOR
enum {idNativeBackend=idResetPart+1,idEmulatorBackend};
#endif
constexpr const char* sampleFilters[]={"Tutti i campioni","Mono","Stereo","Senza assegnazioni"};
wxString text(const std::string& s) { return wxString::From8BitData(s.data(),s.size()); }
wxString number(double value,int decimals=2) {
    auto s=wxString::Format(wxS("%.*f"),decimals,value); s.Replace(".",","); return s;
}
std::filesystem::path pathOf(const wxString& p) { return std::filesystem::u8path(p.utf8_string()); }
wxString sampleCount(std::size_t count) {return count==1?"1 campione":wxString::Format(wxS("%zu campioni"),count);}
wxStaticText* label(wxWindow* p,const wxString& value,int size=0,bool bold=false,bool muted=false,long style=0) {
    auto* w=new wxStaticText(p,wxID_ANY,value,wxDefaultPosition,wxDefaultSize,style);
    auto f=w->GetFont(); if(size) f.SetPointSize(size); if(bold) f.SetWeight(wxFONTWEIGHT_BOLD); w->SetFont(f);
    if(muted) w->SetForegroundColour(wxSystemSettings::GetAppearance().IsDark()?wxColour(162,166,172):wxColour(88,94,103));
    return w;
}

// A comparison preview owns its player and temporary file for the dialog's
// entire lifetime, including cancellation and failures.
class PreviewPlayer {
    AudioPlayer player_;
    wxString path_;
    std::optional<double> oneShotSeconds_;
public:
    ~PreviewPlayer() { stop(); }
    void stop() {
        player_.stop();
        oneShotSeconds_.reset();
        if(!path_.empty()) { wxRemoveFile(path_); path_.clear(); }
    }
    bool playing() const {return player_.isPlaying() && (!oneShotSeconds_ || player_.elapsedSeconds()<*oneShotSeconds_);}
    void play(const std::vector<std::uint8_t>& bytes,std::optional<std::uint32_t> loop={},double duration=0) {
        stop();
        if(!loop && duration>0) oneShotSeconds_=duration;
        auto stem=wxFileName::CreateTempFileName("electribe-preview-");
        path_=stem+".wav"; wxRemoveFile(stem);
        wxFFile file(path_,"wb");
        if(!file.IsOpened() || file.Write(bytes.data(),bytes.size())!=bytes.size())
            throw std::runtime_error("Impossibile preparare l'audio per l'ascolto.");
        file.Close();
        std::string error;
        if(!player_.play(pathOf(path_),error,loop)) throw std::runtime_error(error);
    }
};

class Editor;
class DropTarget : public wxFileDropTarget {
    Editor* editor_;
public:
    explicit DropTarget(Editor* editor):editor_(editor) {}
    bool OnDropFiles(wxCoord,wxCoord,const wxArrayString& files) override;
};

class Editor final : public wxFrame {
    std::unique_ptr<esx::Document> doc_;
#ifdef __WXMAC__
    std::unique_ptr<DocumentWindow> documentWindow_;
#endif
    wxString source_;
    wxString savedPath_;
    wxString activity_;
    std::vector<std::size_t> visible_;
    std::optional<std::size_t> selected_;
    // Survives opening another library, so samples can move between files.
    std::vector<esx::SampleClip> sampleClipboard_;
    wxNotebook* tabs_{};
    wxDataViewListCtrl *list_{};
    SongPanel* songPanel_{};
    GlobalPanel* globalPanel_{};
    PatternPanel* patternPanel_{};
    PreviewPlayer patternPreview_;
    PatternAudioPlayer patternAudio_;
    SongAudioPlayer songAudio_;
#ifdef ESX_ENABLE_EMULATOR
    EmulatorPlayer emulatorAudio_;
    bool useEmulator_=false,preserveEmulatorSong_=false;
#endif
    wxSearchCtrl* search_{};
    wxChoice* filter_{};
    wxStaticText *sampleSlot_{},*sampleMeta_{},*playTime_{},*usage_{},*usageDetail_{},*memoryLabel_{},*memoryText_{};
    wxPanel* memoryPanel_{};
    wxTextCtrl *sampleTitle_{};
    wxChoice *stretch_{},*level_{};
    std::optional<int> titleSample_;
    bool committingTitle_=false,titleDirty_=false;
    wxGauge* memory_{};
    WaveView* wave_{};
    wxTimer timer_;
    AudioPlayer audio_;
    wxString temp_;
    bool populating_=false;
    bool fileDialogPending_=false;
    bool closing_=false;
public:
    Editor():wxFrame(nullptr,wxID_ANY,"Open Electribe",wxDefaultPosition,wxDefaultSize),timer_(this) {
        SetMinSize(FromDIP(wxSize(760,520)));
        auto* menu=new wxMenuBar;
        auto* file=new wxMenu;
        file->Append(wxID_NEW,wxString::FromUTF8("Nuova libreria…\tCtrl+N"));
        file->Append(wxID_OPEN,wxString::FromUTF8("Apri…\tCtrl+O"));
        file->Append(wxID_SAVE,wxString::FromUTF8("Salva copia ESX…\tCtrl+S"));
        file->Append(wxID_SAVEAS,wxString::FromUTF8("Salva copia ESX con nome…\tCtrl+Shift+S"));
#ifdef __WXMAC__
        file->Append(idRenameLibrary,wxString::FromUTF8("Rinomina libreria…"));
        file->Append(idMoveLibrary,wxString::FromUTF8("Sposta libreria…"));
#endif
        file->Append(idReplaceWav,wxString::FromUTF8("Sostituisci campione WAV…\tCtrl+Shift+I"));
        file->AppendSeparator(); file->Append(wxID_EXIT,"Chiudi\tCtrl+W");
        menu->Append(file,"File");
        auto* edit=new wxMenu;
        edit->Append(wxID_UNDO,"Annulla modifica\tCtrl+Z");
#ifdef __WXMAC__
        edit->Append(wxID_REDO,"Ripristina modifica\tCtrl+Shift+Z");
#else
        edit->Append(wxID_REDO,"Ripristina modifica\tCtrl+Y");
#endif
        edit->AppendSeparator();
        edit->Append(idImportWav,wxString::FromUTF8("Importa WAV…\tCtrl+I"));
        edit->Append(idExportWav,wxString::FromUTF8("Esporta WAV…\tCtrl+Shift+E"));
        edit->Append(idDeleteSamples,wxString::FromUTF8("Elimina campioni…"));
        edit->AppendSeparator(); edit->Append(idRenameSample,wxString::FromUTF8("Rinomina campione…\tF2"));
        edit->Append(idCopySample,wxString::FromUTF8("Copia campione…\tCtrl+Shift+C"));
        edit->Append(idMoveSample,wxString::FromUTF8("Sposta campione…\tCtrl+Shift+M"));
        edit->Append(idEditSlices,wxString::FromUTF8("Modifica slice…"));
        edit->Append(idSwapSample,wxString::FromUTF8("Scambia campione con…"));
        edit->AppendSeparator();
        edit->Append(wxID_CUT,"Taglia\tCtrl+X"); edit->Append(wxID_COPY,"Copia\tCtrl+C");
        edit->Append(wxID_PASTE,"Incolla\tCtrl+V"); edit->Append(wxID_SELECTALL,"Seleziona tutto\tCtrl+A");
        menu->Append(edit,"Modifica");
        auto* patternMenu=new wxMenu;
        patternMenu->Append(idCopyPattern,"Copia pattern");
        patternMenu->Append(idCutPattern,"Taglia pattern");
        patternMenu->Append(idPastePattern,"Incolla pattern");
        patternMenu->AppendSeparator();
        patternMenu->Append(idCopyPatternTo,wxString::FromUTF8("Copia pattern in…"));
        patternMenu->Append(idMovePatternTo,wxString::FromUTF8("Sposta pattern in…"));
        patternMenu->Append(idSwapPattern,wxString::FromUTF8("Scambia pattern con…"));
        patternMenu->AppendSeparator();
        patternMenu->Append(idRenamePattern,"Rinomina pattern");
        patternMenu->Append(idResetPattern,wxString::FromUTF8("Inizializza pattern…"));
        patternMenu->AppendSeparator();
        patternMenu->Append(idCopyPart,"Copia parte");
        patternMenu->Append(idCutPart,"Taglia parte");
        patternMenu->Append(idPastePart,"Incolla parte");
        patternMenu->Append(idSwapPart,wxString::FromUTF8("Scambia parte con…"));
        patternMenu->Append(idResetPart,"Inizializza parte");
        menu->Append(patternMenu,"Pattern");
#ifdef ESX_ENABLE_EMULATOR
        auto* listening=new wxMenu;
        listening->AppendRadioItem(idNativeBackend,"Renderer integrato");
        listening->AppendRadioItem(idEmulatorBackend,"Emulatore ESX-1","Ascolta Pattern e Song con le modifiche del documento.");
        listening->Check(idNativeBackend,true);menu->Append(listening,"Ascolto");
        auto backend=[this](bool external) {
            if(external) {auto reason=emulatorAudio_.unavailableReason();if(!reason.empty()) {wxMessageBox(wxString::FromUTF8(reason),"Emulatore non disponibile",wxOK|wxICON_ERROR,this);GetMenuBar()->Check(useEmulator_?idEmulatorBackend:idNativeBackend,true);return;}}
            stopPatternPlayback();stop();emulatorAudio_.close();useEmulator_=external;
            if(external) {
                patternPanel_->externalPlaybackStatus([this]{return emulatorAudio_.status();});
                songPanel_->externalPlaybackStatus([this]{return emulatorAudio_.status();});
            } else {patternPanel_->externalPlaybackStatus();songPanel_->externalPlaybackStatus();}
            showActivity(external?"Emulatore ESX-1: Step aggiornati durante l’ascolto; altri cambiamenti riavviano il trasporto senza riavviare l’emulatore.":"Renderer integrato selezionato.");
        };
        Bind(wxEVT_MENU,[backend](wxCommandEvent&){backend(false);},idNativeBackend);
        Bind(wxEVT_MENU,[backend](wxCommandEvent&){backend(true);},idEmulatorBackend);
        emulatorAudio_.onChange([this](EmulatorPlayer::State state,const std::string& message) {
            if(state==EmulatorPlayer::State::Failed) {
                if(patternPanel_) patternPanel_->resetPatternPlayback();if(songPanel_) songPanel_->resetSongPlayback();
                showActivity("Emulatore: "+wxString::FromUTF8(message));
                CallAfter([this,message]{if(!closing_ && !IsBeingDeleted()) wxMessageBox(wxString::FromUTF8(message),"Ascolto emulatore",wxOK|wxICON_ERROR,this);});
            }
        });
#endif
        auto* help=new wxMenu; help->Append(wxID_ABOUT,"Informazioni su Open Electribe"); menu->Append(help,"Aiuto");
        SetMenuBar(menu);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){newLibrary();},wxID_NEW);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueFileDialog(FilePurpose::OpenEsx);},wxID_OPEN);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueFileDialog(FilePurpose::SaveEsx);},wxID_SAVE);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueFileDialog(FilePurpose::SaveEsx);},wxID_SAVEAS);
#ifdef __WXMAC__
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(documentWindow_) documentWindow_->rename();},idRenameLibrary);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(documentWindow_) documentWindow_->move();},idMoveLibrary);
        for(int id:{idRenameLibrary,idMoveLibrary}) Bind(wxEVT_UPDATE_UI,[this](wxUpdateUIEvent& e){e.Enable(!fileDialogPending_ && !closing_ && bool(doc_));},id);
#endif
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueFileDialog(FilePurpose::SaveWav);},idExportWav);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){renameSample();},idRenameSample);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueFileDialog(FilePurpose::OpenWav);},idImportWav);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueFileDialog(FilePurpose::ReplaceWav);},idReplaceWav);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueDeletion();},idDeleteSamples);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueTransfer(false);},idCopySample);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueTransfer(true);},idMoveSample);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){queueSwap();},idSwapSample);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){editSlices();},idEditSlices);
        Bind(wxEVT_UPDATE_UI,[this](wxUpdateUIEvent& e){e.Enable(!fileDialogPending_ && !closing_ && doc_ && tabs_ && tabs_->GetSelection()==0 && selected_ && doc_->samples()[*selected_].channels==1);},idEditSlices);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){copySamplesToClipboard(true);},idContextCut);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){copySamplesToClipboard(false);},idContextCopy);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){pasteSamplesFromClipboard();},idContextPaste);
        Bind(wxEVT_MENU,[this](wxCommandEvent& e){if(list_->HasFocus()) {list_->SelectAll(); updateSelection();} else if(patternPanel_ && patternPanel_->stepsFocused()) patternPanel_->selectAllSteps();else e.Skip();},wxID_SELECTALL);
        auto clipboardTarget=[this] {
            if(!doc_ || !tabs_ || fileDialogPending_ || closing_) return 0;
            const int tab=tabs_->GetSelection();
            if(tab==0 && list_ && list_->HasFocus()) return 4;
            if(tab==1 && patternPanel_) {
                if(patternPanel_->stepsFocused()) return 5;
                if(patternPanel_->partsFocused()) return 3;
                if(patternPanel_->patternsFocused()) return 2;
            }
            if(tab==2 && songPanel_ && songPanel_->listFocused()) return 1;
            return 0;
        };
        Bind(wxEVT_MENU,[this,clipboardTarget](wxCommandEvent& e){
            const int target=clipboardTarget();
            if(target==5) patternPanel_->copySteps(true);
            else if(target==4) copySamplesToClipboard(true);
            else if(target==2) patternPanel_->cutPattern();
            else if(target==3) patternPanel_->cutPart();
            else if(target==0) e.Skip();
        },wxID_CUT);
        Bind(wxEVT_MENU,[this,clipboardTarget](wxCommandEvent& e){
            const int target=clipboardTarget();
            if(target==5) patternPanel_->copySteps(false);
            else if(target==4) copySamplesToClipboard(false);
            else if(target==2) patternPanel_->copyPattern();
            else if(target==3) patternPanel_->copyPart();
            else if(target==0) e.Skip();
        },wxID_COPY);
        Bind(wxEVT_MENU,[this,clipboardTarget](wxCommandEvent& e){
            const int target=clipboardTarget();
            if(target==5) patternPanel_->pasteSteps();
            else if(target==4) pasteSamplesFromClipboard();
            else if(target==2) patternPanel_->pastePattern();
            else if(target==3) patternPanel_->pastePart();
            else if(target==0) e.Skip();
        },wxID_PASTE);
        for(int id:{wxID_CUT,wxID_COPY,wxID_PASTE}) {
            Bind(wxEVT_UPDATE_UI,[this,clipboardTarget,id](wxUpdateUIEvent& e){
                const int target=clipboardTarget();
                if(target==0) {e.Skip();return;}
                if(target==1) {e.Enable(false);return;}
                if(target==5) {e.Enable(id==wxID_PASTE?patternPanel_->canPasteSteps():patternPanel_->canCopySteps());return;}
                if(target==4) {e.Enable(id==wxID_PASTE?!sampleClipboard_.empty():!selectedNumbers().empty());return;}
                if(target==2) e.Enable(id==wxID_PASTE?patternPanel_->canPastePattern():patternPanel_->selectedPattern().has_value());
                else e.Enable(id==wxID_PASTE?patternPanel_->canPastePart():patternPanel_->selectedPattern().has_value());
            },id);
        }
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->copyPattern();},idCopyPattern);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->cutPattern();},idCutPattern);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->pastePattern();},idPastePattern);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->transferPatternDialog(esx::PatternTransferMode::Copy);},idCopyPatternTo);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->transferPatternDialog(esx::PatternTransferMode::Move);},idMovePatternTo);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->transferPatternDialog(esx::PatternTransferMode::Swap);},idSwapPattern);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->renamePatternFocus();},idRenamePattern);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->resetPattern(true);},idResetPattern);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->copyPart();},idCopyPart);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->cutPart();},idCutPart);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->pastePart();},idPastePart);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->swapPartDialog();},idSwapPart);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){if(patternPanel_) patternPanel_->resetPart();},idResetPart);
        auto patternMenuEnabled=[this](int id) {
            if(fileDialogPending_ || closing_ || !doc_ || !tabs_ || tabs_->GetSelection()!=1 || !patternPanel_ || !patternPanel_->selectedPattern()) return false;
            if(id==idPastePattern) return patternPanel_->canPastePattern();
            if(id==idResetPattern) return !doc_->isInitPattern(static_cast<std::size_t>(*patternPanel_->selectedPattern()));
            if(id==idPastePart) return patternPanel_->canPastePart();
            if(id==idSwapPart) return patternPanel_->canSwapPart();
            return true;
        };
        for(int id:{idCopyPattern,idCutPattern,idPastePattern,idCopyPatternTo,idMovePatternTo,idSwapPattern,idRenamePattern,idResetPattern,idCopyPart,idCutPart,idPastePart,idSwapPart,idResetPart})
            Bind(wxEVT_UPDATE_UI,[patternMenuEnabled,id](wxUpdateUIEvent& e){e.Enable(patternMenuEnabled(id));},id);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){undoEdit(false);},wxID_UNDO);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){undoEdit(true);},wxID_REDO);
        Bind(wxEVT_UPDATE_UI,[this](wxUpdateUIEvent& e){e.Enable(!fileDialogPending_ && !closing_ && doc_ && doc_->canUndo());},wxID_UNDO);
        Bind(wxEVT_UPDATE_UI,[this](wxUpdateUIEvent& e){e.Enable(!fileDialogPending_ && !closing_ && doc_ && doc_->canRedo());},wxID_REDO);
        for(int id:std::vector<int>{wxID_SAVE,wxID_SAVEAS,idImportWav}) Bind(wxEVT_UPDATE_UI,[this](wxUpdateUIEvent& e){e.Enable(!fileDialogPending_ && !closing_ && bool(doc_));},id);
        for(int id:{idCopySample,idMoveSample}) Bind(wxEVT_UPDATE_UI,[this](wxUpdateUIEvent& e){e.Enable(!fileDialogPending_ && !closing_ && tabs_ && tabs_->GetSelection()==0 && !selectedNumbers().empty());},id);
        for(int id:{idExportWav,idRenameSample,idReplaceWav,idSwapSample}) Bind(wxEVT_UPDATE_UI,[this](wxUpdateUIEvent& e){e.Enable(!fileDialogPending_ && !closing_ && tabs_ && tabs_->GetSelection()==0 && bool(selected_));},id);
        Bind(wxEVT_UPDATE_UI,[this](wxUpdateUIEvent& e){e.Enable(!fileDialogPending_ && !closing_ && tabs_ && tabs_->GetSelection()==0 && !selectedNumbers().empty());},idDeleteSamples);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){Close();},wxID_EXIT);
        Bind(wxEVT_MENU,[this](wxCommandEvent&){wxMessageBox(wxString::FromUTF8("Open Electribe 0.7\nC++ e wxWidgets\n\nImportazione, sostituzione, eliminazione, copia e spostamento campioni.\nEditor Pattern: nome, BPM e campioni assegnati.\nAnnulla/ripristina e salvataggio di copie ESX.\nIl collaudo hardware è ancora da effettuare."),"Open Electribe",wxOK|wxICON_INFORMATION,this);},wxID_ABOUT);
        Bind(wxEVT_TIMER,&Editor::tick,this);
        Bind(wxEVT_CLOSE_WINDOW,[this](wxCloseEvent& e){
            if(!e.CanVeto()) { stopPatternPlayback(); stop(); cleanup(); Destroy(); return; }
            e.Veto();
            if(closing_ || fileDialogPending_) return;
            closing_=true;
            CallAfter([this]{confirmAbandon([this](bool proceed){
                closing_=false;
                if(proceed) { stopPatternPlayback(); stop(); cleanup(); Destroy(); }
            });});
        });

        auto* root=new wxPanel(this); auto* box=new wxBoxSizer(wxVERTICAL); root->SetSizer(box);
        auto* header=new wxPanel(root); auto* hs=new wxBoxSizer(wxHORIZONTAL); auto* titles=new wxBoxSizer(wxVERTICAL);
        titles->Add(label(header,"Open Electribe",22,true),0,wxBOTTOM,3);
        titles->Add(label(header,"Librerie e campioni per Korg ESX-1",0,false,true)); hs->Add(titles,1,wxALIGN_CENTER_VERTICAL);
        header->SetSizer(hs); box->Add(header,0,wxEXPAND|wxALL,20);
        tabs_=new wxNotebook(root,wxID_ANY); makeSamples(); makePatterns(); makeSongs(); makeGlobals();
        tabs_->Bind(wxEVT_NOTEBOOK_PAGE_CHANGING,[this](wxBookCtrlEvent& e){if(!commitEdits()) {e.Veto();return;}stop();e.Skip();});
        tabs_->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED,[this](wxBookCtrlEvent& e){if(patternPanel_ && tabs_->GetSelection()==1) fillPatterns();if(songPanel_ && tabs_->GetSelection()==2) fillSongs();if(globalPanel_ && tabs_->GetSelection()==3) fillGlobals();e.Skip();});
        auto* tabsItem=box->Add(tabs_,1,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,20);
        root->Bind(wxEVT_SIZE,[root,header,tabsItem](wxSizeEvent& event){
            // The title bar already identifies the app and document. Reclaim
            // the decorative header's space when the window is short.
            const bool compact=event.GetSize().y<root->FromDIP(700);
            bool changed=header->Show(!compact);
            const int border=compact?12:20;
            if(tabsItem->GetBorder()!=border) {
                tabsItem->SetBorder(border);
                changed=true;
            }
            if(changed) root->Layout();
            event.Skip();
        });
        auto* documentBar=CreateStatusBar(2,wxSTB_DEFAULT_STYLE & ~wxSTB_SHOW_TIPS);
        // These fields contain persistent document information, not menu help.
        SetStatusBarPane(-1);
        documentBar->SetStatusText(wxString::FromUTF8("0.7 · EDITOR LIBRERIE"),1);
        memoryPanel_=new wxPanel(documentBar);
        memoryPanel_->SetBackgroundColour(documentBar->GetBackgroundColour());
        auto* ms=new wxBoxSizer(wxHORIZONTAL);
        memoryLabel_=label(memoryPanel_,"Memoria campioni",10);
        ms->Add(memoryLabel_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,10);
        memory_=new wxGauge(memoryPanel_,wxID_ANY,100,wxDefaultPosition,FromDIP(wxSize(140,10)));
        ms->Add(memory_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,10);
        memoryText_=label(memoryPanel_,wxString::FromUTF8("—"),10,false,true,wxST_ELLIPSIZE_END);
        memoryText_->SetMinSize(wxSize(0,-1)); ms->Add(memoryText_,1,wxALIGN_CENTER_VERTICAL);
        memoryPanel_->SetSizer(ms);
        documentBar->SetMinHeight(FromDIP(30));
        documentBar->Bind(wxEVT_SIZE,[this](wxSizeEvent& event){layoutMemoryFooter();event.Skip();});
        layoutMemoryFooter();
        showActivity("Apri un file .esx dal menu File o trascinalo nella finestra.");
        SetDropTarget(new DropTarget(this)); fitStartupWindow(true);
        // Native window placement can be adjusted when the frame is shown.
        // Check once after Show(), without interfering with later user moves.
        CallAfter([this]{if(!IsBeingDeleted()) fitStartupWindow(false);});
    }
    void load(const wxString& path) {
        CallAfter([this,path]{
            if(fileDialogPending_ || closing_ || IsBeingDeleted()) return;
            confirmAbandon([this,path](bool proceed){if(proceed) loadNow(path);});
        });
    }
private:
    void fitStartupWindow(bool center) {
        if(!wxDisplay::GetCount()) return;
        int display=center?wxDisplay::GetFromPoint(wxGetMousePosition()):wxDisplay::GetFromWindow(this);
        if(display==wxNOT_FOUND) display=0;
        auto area=wxDisplay(static_cast<unsigned>(display)).GetClientArea();
        if(area.width<=0 || area.height<=0) return;
        // Coordinates are in the same logical units as the native frame,
        // including monitors placed above or to the left of the main screen.
        int margin=std::min(FromDIP(16),std::max(0,(std::min(area.width,area.height)-1)/2));
        area.Deflate(margin);
        auto preferred=center?FromDIP(wxSize(1380,900)):GetSize();
        wxSize size(std::min(preferred.x,area.width),std::min(preferred.y,area.height));
        auto minimum=FromDIP(wxSize(760,520));
        SetMinSize(wxSize(std::min(minimum.x,area.width),std::min(minimum.y,area.height)));
        auto position=center?wxPoint(area.x+(area.width-size.x)/2,area.y+(area.height-size.y)/2):GetPosition();
        position.x=std::clamp(position.x,area.x,area.x+area.width-size.x);
        position.y=std::clamp(position.y,area.y,area.y+area.height-size.y);
        if(GetPosition()!=position || GetSize()!=size)
            SetSize(position.x,position.y,size.x,size.y,wxSIZE_ALLOW_MINUS_ONE);
    }
    bool loadNow(const wxString& path) {
#ifdef ESX_ENABLE_EMULATOR
        emulatorAudio_.close();
#endif
        try {
            auto next=std::make_unique<esx::Document>(esx::Document::load(pathOf(path)));
            stop(); cleanup();
            titleSample_.reset(); titleDirty_=false;
            patternPanel_->refresh(nullptr);songPanel_->refresh(nullptr);globalPanel_->refresh(nullptr);
            doc_=std::move(next); source_=path; savedPath_.clear(); selected_.reset();
            search_->ChangeValue(""); filter_->SetSelection(0);
            fillSongs(); refreshLibrary();
            updateDocumentState();
            showActivity(wxString::Format(wxS("Libreria caricata · %zu campioni · Ascolto tra Inizio e Fine, senza gli effetti del pattern."),doc_->samples().size()));
            if(!doc_->warnings().empty()) {
                wxString message;
                for(const auto& w:doc_->warnings()) message+=text(w)+"\n";
                wxMessageBox(message,"Avvisi sulla libreria",wxOK|wxICON_WARNING,this);
            }
            Layout(); return true;
        } catch(const std::exception& e) {
            wxMessageBox(wxString::FromUTF8(e.what()),"Impossibile aprire la libreria",wxOK|wxICON_ERROR,this); return false;
        }
    }
private:
    void refreshLibrary(int selectedNumber=-1) {
        memory_->SetValue(int(std::round(doc_->audioBytes()*100./esx::maxAudioBytes)));
        layoutMemoryFooter(); fillPatterns(); fillSongs(); fillGlobals(); populate(false);
        if(selectedNumber>=0) selectNumbers({selectedNumber});
    }
    void undoEdit(bool redo) {
        if(fileDialogPending_ || closing_) return;
        if(!commitEdits()) return;
        if(!doc_ || (redo?!doc_->canRedo():!doc_->canUndo())) return;
#ifdef ESX_ENABLE_EMULATOR
        // The selection refresh below stops sample previews several times. Keep
        // an external Song active throughout undo/redo so its snapshot refreshes.
        preserveEmulatorSong_=useEmulator_ && emulatorAudio_.status().has_value() && !patternPanel_->patternPlaying();
        struct RestoreSongPreview {bool& value;~RestoreSongPreview(){value=false;}} restoreSong{preserveEmulatorSong_};
#endif
        auto selection=selectedNumbers();
        std::set<int> before;
        for(const auto& s:doc_->samples()) before.insert(s.number);
        stop(); cleanup(); selected_.reset();
        if(redo) doc_->redo(); else doc_->undo();
        std::vector<int> restored;
        for(const auto& s:doc_->samples()) if(!before.count(s.number)) restored.push_back(s.number);
        if(!restored.empty()) {search_->ChangeValue(""); filter_->SetSelection(0); selection=restored;}
        refreshLibrary(); selectNumbers(selection); updateDocumentState();
        showActivity(redo?"Modifica ripristinata.":"Modifica annullata.");
    }
    void importWav() {
        if(!doc_) { fileDialogPending_=false; return; }
        chooseFile(this,FilePurpose::OpenWav,[this](FileSelection file){
            fileDialogPending_=false;
            if(!file) return;
            try {
                auto audio=esx::WavAudio::load(*file);
                auto filename=wxString::FromUTF8(file->u8string());
                auto slots=doc_->freeSlots(audio.channels);
                if(slots.empty()) throw std::runtime_error("Non ci sono slot liberi per questo tipo di campione.");
                if(audio.pcm.size()*2>esx::maxAudioBytes-doc_->audioBytes()) throw std::runtime_error("Memoria campioni insufficiente per questo WAV.");
                wxDialog dialog(this,wxID_ANY,"Importa campione WAV",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE);
                auto* box=new wxBoxSizer(wxVERTICAL);
                auto format=(audio.channels==1?wxString("Mono"):wxString("Stereo"))+wxString::FromUTF8(" · ")+wxString::Format(wxS("%u Hz"),audio.rate)+wxString::FromUTF8(" · ")+number(double(audio.frames())/audio.rate,3)+" s";
                box->Add(label(&dialog,wxFileName(filename).GetFullName(),13,true),0,wxALL,16);
                box->Add(label(&dialog,format),0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                box->Add(label(&dialog,"Memoria richiesta: "+number(audio.pcm.size()*2/1048576.,2)+wxString::FromUTF8(" MiB · disponibile: ")+number((esx::maxAudioBytes-doc_->audioBytes())/1048576.,2)+" MiB",10,false,true),0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                wxString suggested;
                for(auto ch:wxFileName(filename).GetName()) { if(suggested.size()==8) break; suggested+=ch>=32 && ch<=126?wxString(ch):wxString("_"); }
                if(suggested.Strip().empty()) suggested="Sample";
                auto* grid=new wxFlexGridSizer(2,12,16); grid->AddGrowableCol(1);
                grid->Add(label(&dialog,"Nome (max. 8 caratteri)"),0,wxALIGN_CENTER_VERTICAL);
                auto* name=new wxTextCtrl(&dialog,wxID_ANY,suggested); name->SetMaxLength(8); grid->Add(name,1,wxEXPAND);
                grid->Add(label(&dialog,"Slot libero"),0,wxALIGN_CENTER_VERTICAL);
                wxArrayString choices; int preferred=0; bool foundUnused=false;
                for(std::size_t i=0;i<slots.size();++i) {
                    esx::Sample sample; sample.number=slots[i]; sample.channels=audio.channels;
                    auto count=doc_->assignmentCount(slots[i]);
                    choices.Add(text(sample.slot())+wxString::Format(wxS(" · assegnato in %d pattern"),count));
                    if(!count && !foundUnused) { preferred=i; foundUnused=true; }
                }
                auto* slot=new wxChoice(&dialog,wxID_ANY,wxDefaultPosition,wxSize(300,-1),choices); slot->SetSelection(preferred); grid->Add(slot,1,wxEXPAND);
                box->Add(grid,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* hint=label(&dialog,wxString::FromUTF8("Il campione verrà usato dai pattern già assegnati allo slot scelto."),10,false,true);
                hint->Wrap(470); box->Add(hint,0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                box->Add(dialog.CreateButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,16);
                dialog.SetSizerAndFit(box); dialog.SetMinSize(wxSize(520,-1)); dialog.CentreOnParent();
                if(dialog.ShowModal()!=wxID_OK) return;
                stop(); cleanup();
                int imported=doc_->importWav(std::move(audio),name->GetValue().utf8_string(),slots[slot->GetSelection()]);
                selected_.reset(); search_->ChangeValue(""); filter_->SetSelection(0);
                refreshLibrary(imported); updateDocumentState();
                showActivity("WAV importato. Salva una copia ESX per conservare la modifica.");
            } catch(const std::exception& e) { wxMessageBox(wxString::FromUTF8(e.what()),"Importazione WAV non riuscita",wxOK|wxICON_ERROR,this); }
        });
    }
    void replaceWav() {
        if(!doc_ || !selected_) { fileDialogPending_=false; return; }
        int target=doc_->samples()[*selected_].number;
        chooseFile(this,FilePurpose::ReplaceWav,[this,target](FileSelection file){
            struct PendingReset { bool& flag; ~PendingReset(){flag=false;} } reset{fileDialogPending_};
            if(!file) return;
            try {
                auto audio=esx::WavAudio::load(*file);
                auto afterBytes=doc_->replacementAudioBytes(target,audio);
                auto found=std::find_if(doc_->samples().begin(),doc_->samples().end(),[target](const auto& s){return s.number==target;});
                auto current=*found;
                stop(); cleanup();
                wxDialog dialog(this,wxID_ANY,"Sostituisci campione "+text(current.slot()),wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
                PreviewPlayer preview;
                auto* box=new wxBoxSizer(wxVERTICAL);
                box->Add(label(&dialog,"Sostituisci "+text(current.slot())+wxString::FromUTF8(" · ")+text(current.name),16,true),0,wxALL,16);
                auto* comparison=new wxBoxSizer(wxHORIZONTAL);
                auto column=[&](const wxString& heading,const wxString& title,int channels,std::uint32_t rate,double seconds,bool original) {
                    auto* panel=new wxPanel(&dialog); auto* items=new wxBoxSizer(wxVERTICAL);
                    items->Add(label(panel,heading,12,true),0,wxBOTTOM,6);
                    auto* filenameLabel=label(panel,title); filenameLabel->Wrap(360);
                    items->Add(filenameLabel,0,wxBOTTOM,6);
                    items->Add(label(panel,(channels==1?"Mono":"Stereo")+wxString::FromUTF8(" · ")+wxString::Format(wxS("%u Hz · "),rate)+number(seconds,3)+" s",10,false,true),0,wxBOTTOM,8);
                    auto* wave=new WaveView(panel);
                    if(original) wave->set(*doc_,current); else wave->set(audio);
                    items->Add(wave,1,wxEXPAND|wxBOTTOM,10);
                    auto* listen=new wxButton(panel,wxID_ANY,original?wxString::FromUTF8("▶  Ascolta attuale"):wxString::FromUTF8("▶  Ascolta nuovo"));
                    listen->Bind(wxEVT_BUTTON,[&,original](wxCommandEvent&){
                        try {
                            auto full=current; full.start=0; full.end=full.frames-1;
                            preview.play(original?doc_->previewWav(full):audio.encodePreview(current.level));
                        }
                        catch(const std::exception& e){wxMessageBox(wxString::FromUTF8(e.what()),"Ascolto",wxOK|wxICON_ERROR,&dialog);}
                    });
                    items->Add(listen); panel->SetSizer(items);
                    comparison->Add(panel,1,wxEXPAND|wxRIGHT,original?16:0);
                };
                column("ATTUALE",text(current.name),current.channels,current.rate,current.seconds(),true);
                column("NUOVO WAV",wxFileName(wxString::FromUTF8(file->u8string())).GetFullName(),audio.channels,audio.rate,double(audio.frames())/audio.rate,false);
                box->Add(comparison,1,wxEXPAND|wxLEFT|wxRIGHT,16);
                auto* stopPreview=new wxButton(&dialog,wxID_ANY,wxString::FromUTF8("■  Ferma ascolto"));
                stopPreview->Bind(wxEVT_BUTTON,[&](wxCommandEvent&){preview.stop();});
                box->Add(stopPreview,0,wxLEFT|wxTOP,16);
                box->Add(label(&dialog,"Memoria libreria: "+number(doc_->audioBytes()/1048576.,2)+wxString::FromUTF8(" → ")+number(afterBytes/1048576.,2)+" MiB / 24 MiB",10),0,wxALL,16);
                wxString patterns;
                for(int p:current.patterns) { if(!patterns.empty()) patterns+=wxString::FromUTF8(" · "); patterns+=text(doc_->patterns()[p].slot()); }
                box->Add(label(&dialog,wxString::Format(wxS("Pattern assegnati: %zu · lo slot rimane invariato"),current.patterns.size()),11,true),0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* assignments=new wxTextCtrl(&dialog,wxID_ANY,patterns.empty()?"Nessuna assegnazione":patterns,wxDefaultPosition,wxSize(-1,58),wxTE_MULTILINE|wxTE_READONLY);
                box->Add(assignments,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* hint=label(&dialog,wxString::FromUTF8("Nome e livello conservati. Inizio/fine sull'intero WAV; loop, stretch e slice disattivati. Se l'audio è identico non viene modificato nulla."),10,false,true);
                hint->Wrap(780); box->Add(hint,0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* buttons=new wxStdDialogButtonSizer;
                auto* apply=new wxButton(&dialog,wxID_OK,"Sostituisci"); buttons->AddButton(apply);
                buttons->AddButton(new wxButton(&dialog,wxID_CANCEL,"Annulla")); buttons->Realize();
                box->Add(buttons,0,wxEXPAND|wxALL,16);
                dialog.SetSizerAndFit(box); dialog.SetMinSize(wxSize(860,-1)); dialog.CentreOnParent();
                if(dialog.ShowModal()!=wxID_OK) return;
                preview.stop();
                if(doc_->replaceWav(target,std::move(audio))) {
                    selected_.reset(); search_->ChangeValue(""); filter_->SetSelection(0);
                    refreshLibrary(target); updateDocumentState();
                    showActivity("Campione "+text(current.slot())+" sostituito. Salva una copia ESX per conservare la modifica.");
                } else showActivity("Audio identico: nessuna modifica al campione.");
            } catch(const std::exception& e) { wxMessageBox(wxString::FromUTF8(e.what()),"Sostituzione WAV non riuscita",wxOK|wxICON_ERROR,this); }
        });
    }
    void queueDeletion() {
        if(fileDialogPending_ || closing_ || !doc_) return;
        if(!commitEdits()) return;
        auto targets=selectedNumbers();
        if(targets.empty()) return;
        fileDialogPending_=true;
        CallAfter([this,targets] {
            if(IsBeingDeleted()) return;
            struct PendingReset {bool& flag; ~PendingReset(){flag=false;}} reset{fileDialogPending_};
            try {
                auto preview=doc_->previewDeletion(targets);
                stop(); cleanup();
                wxDialog dialog(this,wxID_ANY,"Elimina campioni",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
                auto* box=new wxBoxSizer(wxVERTICAL);
                box->Add(label(&dialog,"Elimina "+sampleCount(preview.numbers.size()),16,true),0,wxALL,16);
                box->Add(label(&dialog,"Audio liberato: "+number(preview.audioBytes/1048576.,3)+wxString::FromUTF8(" MiB · spazio nel file: ")+number(preview.storageBytes/1024.,2)+" KiB",11),0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                box->Add(label(&dialog,"Memoria libreria: "+number(doc_->audioBytes()/1048576.,2)+wxString::FromUTF8(" → ")+number((doc_->audioBytes()-preview.audioBytes)/1048576.,2)+" MiB / 24 MiB",10,false,true),0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* rows=new wxDataViewListCtrl(&dialog,wxID_ANY,wxDefaultPosition,wxSize(740,std::min<int>(240,52+preview.numbers.size()*24)),wxDV_ROW_LINES|wxBORDER_THEME);
                for(const auto& col:std::vector<std::pair<wxString,int>>{{"Slot",70},{"Nome",190},{"Tipo",90},{"Audio recuperato",160},{"Pattern",90}})
                    rows->AppendTextColumn(col.first,wxDATAVIEW_CELL_INERT,col.second);
                for(int number:preview.numbers) {
                    auto s=std::find_if(doc_->samples().begin(),doc_->samples().end(),[number](const auto& s){return s.number==number;});
                    wxVector<wxVariant> row;
                    row.push_back(text(s->slot())); row.push_back(text(s->name)); row.push_back(s->channels==1?"Mono":"Stereo");
                    row.push_back(::number(std::size_t(s->frames)*s->channels*2/1024.,2)+" KiB"); row.push_back(wxString::Format(wxS("%zu"),s->patterns.size())); rows->AppendItem(row);
                }
                box->Add(rows,1,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                box->Add(label(&dialog,wxString::Format(wxS("Pattern coinvolti: %zu"),preview.patterns.size()),11,true),0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                wxString patterns;
                for(int number:preview.patterns) {
                    const auto& p=doc_->patterns()[number];
                    if(!patterns.empty()) patterns+="\n";
                    patterns+=text(p.slot())+wxString::FromUTF8(" · ")+text(p.name);
                }
                auto* assignments=new wxTextCtrl(&dialog,wxID_ANY,patterns.empty()?"Nessuna assegnazione":patterns,wxDefaultPosition,wxSize(-1,80),wxTE_MULTILINE|wxTE_READONLY);
                box->Add(assignments,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                wxCheckBox* consent=nullptr;
                if(!preview.patterns.empty()) {
                    auto* warning=label(&dialog,"Questi pattern resteranno collegati agli slot eliminati, che saranno vuoti. Le assegnazioni non vengono modificate.",11);
                    warning->Wrap(740); box->Add(warning,0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                    consent=new wxCheckBox(&dialog,wxID_ANY,"Confermo di lasciare vuoti gli slot assegnati ai pattern.");
                    box->Add(consent,0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                }
                auto* hint=label(&dialog,wxString::FromUTF8("Gli altri campioni conservano i loro slot. L'intera eliminazione si recupera con un solo Annulla finché la libreria è aperta."),10,false,true);
                hint->Wrap(740); box->Add(hint,0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* buttons=new wxStdDialogButtonSizer;
                auto* apply=new wxButton(&dialog,wxID_OK,preview.numbers.size()==1?"Elimina campione":"Elimina campioni"); buttons->AddButton(apply);
                auto* cancel=new wxButton(&dialog,wxID_CANCEL,"Annulla"); buttons->AddButton(cancel); buttons->Realize(); cancel->SetDefault();
                if(consent) {
                    apply->Disable();
                    consent->Bind(wxEVT_CHECKBOX,[=](wxCommandEvent&){apply->Enable(consent->GetValue());});
                }
                box->Add(buttons,0,wxEXPAND|wxALL,16);
                dialog.SetSizerAndFit(box); dialog.SetMinSize(wxSize(800,-1)); dialog.CentreOnParent();
                if(dialog.ShowModal()!=wxID_OK) return;
                if(doc_->deleteSamples(preview.numbers,consent && consent->GetValue())) {
                    selected_.reset();
                    refreshLibrary(); updateDocumentState();
                    showActivity((preview.numbers.size()==1?wxString("Eliminato "):wxString("Eliminati "))+sampleCount(preview.numbers.size())+". Annulla recupera l'intera selezione; salva una copia ESX per conservare la modifica.");
                }
            } catch(const std::exception& e) {wxMessageBox(wxString::FromUTF8(e.what()),"Eliminazione non riuscita",wxOK|wxICON_ERROR,this);}
        });
    }
    wxString slotName(int number) const {
        esx::Sample s; s.number=number; s.channels=number<256?1:2; return text(s.slot());
    }
    wxString patternLines(const std::vector<int>& patterns) const {
        if(patterns.empty()) return "Nessuno\n";
        wxString rows;
        for(int n:patterns) rows+=text(doc_->patterns()[n].slot())+wxString::FromUTF8(" · ")+text(doc_->patterns()[n].name)+"\n";
        return rows;
    }
    const esx::Sample& sampleAt(int number) const {
        return *std::find_if(doc_->samples().begin(),doc_->samples().end(),[number](const auto& s){return s.number==number;});
    }
    void queueTransfer(bool move) {
        if(fileDialogPending_ || closing_ || !doc_) return;
        if(!commitEdits()) return;
        const auto sources=selectedNumbers();
        if(sources.empty()) return;
        fileDialogPending_=true;
        CallAfter([this,sources,move] {
            if(IsBeingDeleted()) return;
            struct PendingReset {bool& flag; ~PendingReset(){flag=false;}} reset{fileDialogPending_};
            const auto mode=move?esx::SampleTransferMode::Move:esx::SampleTransferMode::Copy;
            try {
                const bool mono=sources.front()<256;
                if((sources.back()<256)!=mono) throw std::runtime_error("Seleziona campioni dello stesso tipo: soltanto mono oppure soltanto stereo.");
                auto slots=doc_->freeSlots(mono?1:2);
                if(slots.size()<sources.size()) throw std::runtime_error(wxString::Format(wxS("Il banco %s ha %zu slot liberi per %zu campioni. Libera altri slot per copiare o spostare."),mono?"mono":"stereo",slots.size(),sources.size()).utf8_string());
                stop(); cleanup();
                const bool single=sources.size()==1;
                const wxString title=single?(move?"Sposta campione":"Copia campione"):(move?"Sposta campioni":"Copia campioni");
                wxDialog dialog(this,wxID_ANY,title,wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
                auto* box=new wxBoxSizer(wxVERTICAL);
                const auto& first=sampleAt(sources.front());
                box->Add(label(&dialog,single?(move?"Sposta ":"Copia ")+slotName(first.number)+wxString::FromUTF8(" · ")+text(first.name):(move?"Sposta ":"Copia ")+sampleCount(sources.size()),16,true),0,wxALL,16);
                auto* description=label(&dialog,move?
                    wxString::FromUTF8(single?"Il campione lascia lo slot di origine. Tutte le sue assegnazioni nei pattern seguiranno il nuovo slot.":"I campioni lasciano gli slot di origine. Tutte le loro assegnazioni nei pattern seguiranno i nuovi slot."):
                    wxString::FromUTF8(single?"Il campione viene duplicato. Le assegnazioni dell'originale restano sullo slot di origine.":"I campioni vengono duplicati. Le assegnazioni degli originali restano sugli slot di origine."),11);
                description->Wrap(600); box->Add(description,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* grid=new wxBoxSizer(wxHORIZONTAL); grid->Add(label(&dialog,single?"Destinazione libera":"Primo slot libero",11,true),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,12);
                wxArrayString choices; int preferred=-1;
                for(std::size_t i=0;i<slots.size();++i) {
                    int assignments=doc_->assignmentCount(slots[i]);
                    choices.Add(slotName(slots[i])+wxString::Format(wxS(" · %d pattern assegnati"),assignments));
                    if(preferred<0 && assignments==0 && slots.size()-i>=sources.size()) preferred=static_cast<int>(i);
                }
                auto* destination=new wxChoice(&dialog,wxID_ANY,wxDefaultPosition,wxDefaultSize,choices); destination->SetSelection(std::max(preferred,0)); grid->Add(destination,1,wxEXPAND);
                box->Add(grid,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                wxDataViewListCtrl* rows=nullptr;
                if(!single) {
                    rows=new wxDataViewListCtrl(&dialog,wxID_ANY,wxDefaultPosition,FromDIP(wxSize(600,std::min<int>(200,40+int(sources.size())*24))),wxDV_ROW_LINES|wxBORDER_THEME);
                    for(const auto& col:std::vector<std::pair<wxString,int>>{{"Origine",80},{"Nome",150},{"Destinazione",110},{"Pattern",80},{wxString::FromUTF8("Già assegnati"),120}})
                        rows->AppendTextColumn(col.first,wxDATAVIEW_CELL_INERT,FromDIP(col.second));
                    box->Add(rows,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                }
                auto* details=label(&dialog,"",11); details->SetMinSize(FromDIP(wxSize(600,50))); box->Add(details,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* assignments=new wxTextCtrl(&dialog,wxID_ANY,"",wxDefaultPosition,FromDIP(wxSize(600,110)),wxTE_MULTILINE|wxTE_READONLY);
                box->Add(assignments,1,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* warning=label(&dialog,"",10); warning->SetMinSize(FromDIP(wxSize(600,36))); box->Add(warning,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* consent=new wxCheckBox(&dialog,wxID_ANY,single?"Confermo l'uso del nuovo suono nei pattern della destinazione.":"Confermo l'uso dei nuovi suoni nei pattern delle destinazioni.");
                box->Add(consent,0,wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* hint=label(&dialog,"Audio completo, nome, loop, stretch, slice, livello e dati riservati conservati. Un solo Annulla recupera l'intera operazione.",10,false,true);
                hint->Wrap(600); box->Add(hint,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* buttons=new wxStdDialogButtonSizer; auto* apply=new wxButton(&dialog,wxID_OK,move?"Sposta":"Copia");
                buttons->AddButton(apply); auto* cancel=new wxButton(&dialog,wxID_CANCEL,"Annulla");buttons->AddButton(cancel);buttons->Realize();cancel->SetDefault();
                box->Add(buttons,0,wxEXPAND|wxALL,16);
                std::vector<std::pair<int,int>> plan;
                auto refresh=[&] {
                    plan.clear(); if(rows) rows->DeleteAllItems();
                    try {
                        plan=doc_->planSampleTransfer(sources,slots.at(destination->GetSelection()));
                        auto p=doc_->previewSampleBatch(plan,mode);
                        if(rows) for(const auto& item:plan) {
                            const auto& s=sampleAt(item.first); wxVector<wxVariant> row;
                            row.push_back(slotName(item.first)); row.push_back(text(s.name)); row.push_back(slotName(item.second));
                            row.push_back(wxString::Format(wxS("%zu"),s.patterns.size())); row.push_back(wxString::Format(wxS("%d"),doc_->assignmentCount(item.second)));
                            rows->AppendItem(row);
                        }
                        details->SetLabel("Memoria audio: "+number(p.audioBytesBefore/1048576.,3)+wxString::FromUTF8(" → ")+number(p.audioBytesAfter/1048576.,3)+" MiB / 24 MiB\n"+
                            (move?wxString::Format(wxS("%zu assegnazioni aggiornate in %zu pattern."),p.assignmentsToUpdate,p.sourcePatterns.size()):wxString::Format(single?wxS("%zu pattern restano assegnati all'originale."):wxS("%zu pattern restano assegnati agli originali."),p.sourcePatterns.size())));
                        details->Wrap(600);
                        assignments->ChangeValue(wxString(move?(single?"Pattern che seguiranno il nuovo slot:\n":"Pattern che seguiranno i nuovi slot:\n"):(single?"Pattern dell'originale (assegnazioni invariate):\n":"Pattern degli originali (assegnazioni invariate):\n"))+patternLines(p.sourcePatterns)+
                            (single?"\nPattern dello slot di destinazione:\n":"\nPattern che puntano agli slot di destinazione:\n")+patternLines(p.destinationPatterns));
                        bool assigned=!p.destinationPatterns.empty(); consent->Enable(assigned);
                        warning->SetLabel(assigned?wxString::Format(single?wxS("Attenzione: %zu pattern puntano già allo slot vuoto di destinazione. Inizieranno a usare questo suono."):wxS("Attenzione: %zu pattern puntano già a slot vuoti di destinazione. Inizieranno a usare i nuovi suoni."),p.destinationPatterns.size()):wxString(single?"Lo slot di destinazione non ha assegnazioni: nessuna conferma aggiuntiva richiesta.":"Gli slot di destinazione non hanno assegnazioni: nessuna conferma aggiuntiva richiesta."));warning->Wrap(600);
                        apply->Enable(!assigned || consent->GetValue());
                    } catch(const std::exception& e) {plan.clear();details->SetLabel(wxString::FromUTF8(e.what()));details->Wrap(600);assignments->Clear();warning->SetLabel("");consent->Disable();apply->Disable();}
                    dialog.Layout();
                };
                destination->Bind(wxEVT_CHOICE,[&](wxCommandEvent&){consent->SetValue(false);refresh();});
                consent->Bind(wxEVT_CHECKBOX,[&](wxCommandEvent&){refresh();});
                dialog.SetSizer(box);refresh();dialog.Fit();dialog.SetMinSize(dialog.GetSize());dialog.CentreOnParent();
                if(dialog.ShowModal()!=wxID_OK || plan.empty()) return;
                doc_->transferSamples(plan,mode,consent->GetValue());
                std::vector<int> targets; for(const auto& item:plan) targets.push_back(item.second);
                selected_.reset();search_->ChangeValue("");filter_->SetSelection(0);
                refreshLibrary();selectNumbers(targets);updateDocumentState();
                showActivity(single?(move?"Spostato ":"Copiato ")+slotName(plan[0].first)+wxString::FromUTF8(" → ")+slotName(plan[0].second)+". Annulla recupera l'operazione; salva una copia ESX per conservarla."
                    :(move?"Spostati ":"Copiati ")+sampleCount(plan.size())+wxString::FromUTF8(" in ")+slotName(plan.front().second)+wxString::FromUTF8("–")+slotName(plan.back().second)+". Un solo Annulla recupera l'operazione.");
            } catch(const std::exception& e) {wxMessageBox(wxString::FromUTF8(e.what()),move?"Spostamento non riuscito":"Copia non riuscita",wxOK|wxICON_ERROR,this);}
        });
    }
    void queueSwap() {
        if(fileDialogPending_ || closing_ || !doc_ || !selected_) return;
        if(!commitEdits()) return;
        const int source=doc_->samples()[*selected_].number;
        fileDialogPending_=true;
        CallAfter([this,source] {
            if(IsBeingDeleted()) return;
            struct PendingReset {bool& flag; ~PendingReset(){flag=false;}} reset{fileDialogPending_};
            try {
                const auto current=sampleAt(source);
                std::vector<int> others;
                for(const auto& s:doc_->samples()) if(s.channels==current.channels && s.number!=source) others.push_back(s.number);
                if(others.empty()) throw std::runtime_error("Nel banco non ci sono altri campioni con cui scambiare.");
                stop(); cleanup();
                wxDialog dialog(this,wxID_ANY,"Scambia campione",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
                auto* box=new wxBoxSizer(wxVERTICAL);
                box->Add(label(&dialog,"Scambia "+slotName(source)+wxString::FromUTF8(" · ")+text(current.name),16,true),0,wxALL,16);
                auto* description=label(&dialog,wxString::FromUTF8("I due campioni si scambiano di slot, con audio, nome, loop, stretch, slice e livello. Le assegnazioni nei pattern seguono i suoni: ogni pattern continua a suonare come prima."),11);
                description->Wrap(560); box->Add(description,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* grid=new wxBoxSizer(wxHORIZONTAL); grid->Add(label(&dialog,"Scambia con",11,true),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,12);
                wxArrayString choices;
                for(int n:others) {const auto& s=sampleAt(n); choices.Add(slotName(n)+wxString::FromUTF8(" · ")+text(s.name)+wxString::Format(wxS(" · %zu pattern"),s.patterns.size()));}
                auto* target=new wxChoice(&dialog,wxID_ANY,wxDefaultPosition,wxDefaultSize,choices); target->SetSelection(0); grid->Add(target,1,wxEXPAND);
                box->Add(grid,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* details=label(&dialog,"",11); details->SetMinSize(FromDIP(wxSize(560,24))); box->Add(details,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* assignments=new wxTextCtrl(&dialog,wxID_ANY,"",wxDefaultPosition,FromDIP(wxSize(560,130)),wxTE_MULTILINE|wxTE_READONLY);
                box->Add(assignments,1,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* hint=label(&dialog,"Memoria invariata. Un solo Annulla recupera lo scambio.",10,false,true);
                box->Add(hint,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,16);
                auto* buttons=new wxStdDialogButtonSizer; auto* apply=new wxButton(&dialog,wxID_OK,"Scambia");
                buttons->AddButton(apply); auto* cancel=new wxButton(&dialog,wxID_CANCEL,"Annulla");buttons->AddButton(cancel);buttons->Realize();cancel->SetDefault();
                box->Add(buttons,0,wxEXPAND|wxALL,16);
                auto refresh=[&] {
                    const int other=others.at(target->GetSelection());
                    try {
                        auto p=doc_->previewSampleBatch({{source,other}},esx::SampleTransferMode::Swap);
                        details->SetLabel(wxString::Format(wxS("%zu assegnazioni aggiornate in %zu pattern."),p.assignmentsToUpdate,p.sourcePatterns.size()));
                        assignments->ChangeValue("Pattern di "+slotName(source)+" (useranno "+slotName(other)+"):\n"+patternLines(current.patterns)+
                            "\nPattern di "+slotName(other)+" (useranno "+slotName(source)+"):\n"+patternLines(sampleAt(other).patterns));
                        apply->Enable();
                    } catch(const std::exception& e) {details->SetLabel(wxString::FromUTF8(e.what()));assignments->Clear();apply->Disable();}
                    details->Wrap(560); dialog.Layout();
                };
                target->Bind(wxEVT_CHOICE,[&](wxCommandEvent&){refresh();});
                dialog.SetSizer(box);refresh();dialog.Fit();dialog.SetMinSize(dialog.GetSize());dialog.CentreOnParent();
                if(dialog.ShowModal()!=wxID_OK) return;
                const int other=others.at(target->GetSelection());
                doc_->transferSamples({{source,other}},esx::SampleTransferMode::Swap);
                selected_.reset();search_->ChangeValue("");filter_->SetSelection(0);
                refreshLibrary();selectNumbers({other});updateDocumentState();
                showActivity("Scambiati "+slotName(source)+wxString::FromUTF8(" ↔ ")+slotName(other)+". Annulla recupera lo scambio; salva una copia ESX per conservarlo.");
            } catch(const std::exception& e) {wxMessageBox(wxString::FromUTF8(e.what()),"Scambio non riuscito",wxOK|wxICON_ERROR,this);}
        });
    }
    void copySamplesToClipboard(bool cut) {
        if(fileDialogPending_ || closing_ || !doc_) return;
        if(!commitEdits()) return;
        const auto numbers=selectedNumbers();
        if(numbers.empty()) return;
        try {
            std::vector<esx::SampleClip> clips;
            for(int n:numbers) clips.push_back(doc_->copySample(n));
            sampleClipboard_=std::move(clips);
            showActivity((cut?"Tagliati ":"Copiati negli appunti ")+sampleCount(sampleClipboard_.size())+(cut?wxString::FromUTF8(": conferma l'eliminazione per completare il taglio."):wxString::FromUTF8(". Incolla li inserisce negli slot liberi, anche in un'altra libreria.")));
            if(cut) queueDeletion();
        } catch(const std::exception& e) {wxMessageBox(wxString::FromUTF8(e.what()),"Copia non riuscita",wxOK|wxICON_ERROR,this);}
    }
    void pasteSamplesFromClipboard() {
        if(fileDialogPending_ || closing_ || !doc_ || sampleClipboard_.empty()) return;
        if(!commitEdits()) return;
        try {
            const auto selection=selectedNumbers();
            auto targets=doc_->planPaste(sampleClipboard_,selection.empty()?0:selection.front());
            stop(); cleanup();
            doc_->pasteSamples(sampleClipboard_,targets);
            selected_.reset();search_->ChangeValue("");filter_->SetSelection(0);
            refreshLibrary();selectNumbers(targets);updateDocumentState();
            wxString where;
            for(int n:targets) where+=(where.empty()?"":", ")+slotName(n);
            showActivity("Incollati "+sampleCount(targets.size())+" in "+where+". Un solo Annulla recupera l'operazione.");
        } catch(const std::exception& e) {wxMessageBox(wxString::FromUTF8(e.what()),"Incolla non riuscito",wxOK|wxICON_ERROR,this);}
    }
    void layoutMemoryFooter() {
        auto* bar=GetStatusBar();
        const int width=bar->GetClientSize().x;
        if(!memoryPanel_ || width<=0) return;
        const int widths[]={-1,FromDIP(150)};
        bar->SetStatusWidths(2,widths);
        wxRect field;
        if(!bar->GetFieldRect(0,field)) return;
        const int available=std::max(1,field.width-FromDIP(12));
        auto fullText=doc_?number(doc_->audioBytes()/88200.,1)+" / 285,3 s mono equivalenti":wxString::FromUTF8("—");
        const int fullWidth=memoryLabel_->GetBestSize().x+FromDIP(164)+memoryText_->GetTextExtent(fullText).x;
        const bool compact=available<fullWidth;
        memoryLabel_->Show(!compact);
        memory_->SetMinSize(FromDIP(wxSize(compact?90:140,10)));
        memoryText_->SetLabel(doc_?number(doc_->audioBytes()/88200.,1)+
            (compact?" / 285,3 s":" / 285,3 s mono equivalenti"):wxString::FromUTF8("—"));
        auto wanted=memoryPanel_->GetSizer()->CalcMin();
        // The text has a zero minimum for ellipsizing, so include its natural
        // width explicitly when calculating the memory group's width.
        int groupWidth=std::min(wanted.x+memoryText_->GetTextExtent(memoryText_->GetLabel()).x+FromDIP(4),
            available);
        memoryPanel_->SetSize(field.x+FromDIP(8),field.y,groupWidth,field.height);
        memoryPanel_->Layout();
    }
    void refreshFooterTooltip() {
        auto* bar=GetStatusBar();
        auto memory=doc_?"Memoria campioni: "+number(doc_->audioBytes()/88200.,1)+" / 285,3 s mono equivalenti":"Memoria campioni";
        auto tip=memory+"\n"+bar->GetStatusText(1)+"\n\n"+activity_;
        bar->SetToolTip(tip); memoryPanel_->SetToolTip(tip);
        memoryLabel_->SetToolTip(tip); memory_->SetToolTip(tip); memoryText_->SetToolTip(tip);
    }
    void showActivity(const wxString& message) {
        activity_=message; refreshFooterTooltip();
    }
    void updateDocumentState() {
        if(!doc_) return;
#ifdef ESX_ENABLE_EMULATOR
        if(useEmulator_ && emulatorAudio_.status()) {
            std::string error;emulatorAudio_.refresh(*doc_,patternPanel_->tubeGain(),error);
            if(!error.empty()) showActivity(wxString::FromUTF8(error));
        }
#endif
        // Edits made outside the Pattern tab (markers, loop, Play level...)
        // reach the playing pattern here; a no-op when nothing plays.
        if(patternPanel_) patternPanel_->syncPatternPlayback();
        wxFileName file(savedPath_.empty()?source_:savedPath_);
        bool dirty=doc_->isModified();
#ifdef __WXMAC__
        file.MakeAbsolute();
        if(!documentWindow_) documentWindow_=DocumentWindow::create(this,pathOf(file.GetFullPath()),
            [this]{return doc_ && !fileDialogPending_ && !closing_;},
            [this](const std::filesystem::path& path){
                auto next=wxString::FromUTF8(path.u8string());
                if(savedPath_.empty()) {doc_->relocateOrigin(path);source_=next;}
                else savedPath_=next;
                showActivity("Libreria rinominata o spostata: "+next);
            },[this]{queueFileDialog(FilePurpose::SaveEsx);});
        documentWindow_->update(pathOf(file.GetFullPath()),dirty);
#else
        SetTitle((dirty?"* ":"")+wxString::FromUTF8("Open Electribe — ")+file.GetFullName());
#endif
        refreshFooterTooltip();
    }
    void confirmAbandon(std::function<void(bool)> done) {
        if(!commitEdits()) {done(false);return;}
        flushMetadata([this,done](bool ok){if(ok) confirmSampleChanges(done); else done(false);});
    }
    void flushMetadata(std::function<void(bool)> done) {
#ifdef __WXMAC__
        if(documentWindow_) {documentWindow_->flushMetadata(std::move(done)); return;}
#endif
        done(true);
    }
    void confirmSampleChanges(std::function<void(bool)> done) {
        if(!doc_ || !doc_->isModified()) { done(true); return; }
        wxMessageDialog dialog(this,"La libreria contiene modifiche non salvate.","Salvare prima di continuare?",wxYES_NO|wxCANCEL|wxICON_QUESTION);
        dialog.SetYesNoCancelLabels(wxString::FromUTF8("Salva una copia…"),"Scarta modifiche","Annulla");
        int answer=dialog.ShowModal();
        if(answer==wxID_YES) { saveCopyDialog(std::move(done)); return; }
        done(answer==wxID_NO);
    }
    void saveCopyDialog(std::function<void(bool)> done={}) {
        if(!done) done=[](bool){};
        if(!doc_) { fileDialogPending_=false; done(false); return; }
        fileDialogPending_=true;
        flushMetadata([this,done](bool ok){
            if(ok) chooseSaveCopy(done);
            else {fileDialogPending_=false;done(false);}
        });
    }
    void chooseSaveCopy(std::function<void(bool)> done) {
        wxFileName original(source_);
        auto suggested=savedPath_.empty()?original.GetName()+"-edit.esx":wxFileName(savedPath_).GetFullName();
        auto directory=savedPath_.empty()?original.GetPath():wxFileName(savedPath_).GetPath();
        chooseFile(this,FilePurpose::SaveEsx,[this,done](FileSelection destination){
            fileDialogPending_=false;
            if(!destination) { done(false); return; }
            bool saved=false;
            try {
                auto path=wxString::FromUTF8(destination->u8string());
                if(wxFileName(path).GetExt().Lower()!="esx") throw std::runtime_error("Usa l'estensione .esx per la copia della libreria.");
                doc_->saveCopy(pathOf(path),true);
                savedPath_=path; doc_->markSaved(); updateDocumentState();
                showActivity("Copia ESX salvata e verificata: "+path); saved=true;
            } catch(const std::exception& e) {
                wxMessageBox(wxString::FromUTF8(e.what()),"Salvataggio ESX non riuscito",wxOK|wxICON_ERROR,this);
            }
            done(saved);
        },pathOf(directory),suggested.utf8_string());
    }
    void renameSample() {
        if(fileDialogPending_ || closing_) return;
        if(!doc_ || !selected_) return;
        sampleTitle_->SetFocus(); sampleTitle_->SelectAll();
    }
    bool commitEdits() {return commitSampleTitle(false) && (!patternPanel_ || patternPanel_->commit()) && (!songPanel_ || songPanel_->commit());}
    bool commitSampleTitle(bool refresh=true) {
        if(committingTitle_ || !titleDirty_ || !doc_ || !titleSample_ || !sampleTitle_) return true;
        auto found=std::find_if(doc_->samples().begin(),doc_->samples().end(),[this](const auto& s){return s.number==*titleSample_;});
        if(found==doc_->samples().end() || sampleTitle_->GetValue()==text(found->name)) {titleDirty_=false;return true;}
        const auto previous=text(found->name);
        struct Guard {bool& value; Guard(bool& v):value(v){value=true;} ~Guard(){value=false;}} guard(committingTitle_);
        try {
            if(doc_->renameSample(static_cast<std::size_t>(found-doc_->samples().begin()),sampleTitle_->GetValue().utf8_string())) {
                sampleTitle_->ChangeValue(text(found->name)); sampleTitle_->DiscardEdits(); titleDirty_=false;
                if(refresh) populate();
                else for(std::size_t row=0;row<visible_.size();++row) list_->SetTextValue(text(doc_->samples()[visible_[row]].name),row,1);
                updateDocumentState(); showActivity("Campione rinominato. Salva una copia ESX per conservare la modifica.");
            }
            return true;
        } catch(const std::exception& e) {
            sampleTitle_->ChangeValue(previous); sampleTitle_->DiscardEdits(); titleDirty_=false;
            const auto message=wxString::FromUTF8(e.what());
            CallAfter([this,message]{if(!IsBeingDeleted()) wxMessageBox(message,"Nome del campione non valido",wxOK|wxICON_ERROR,this);});
            return false;
        }
    }
    void editSlices() {
        if(fileDialogPending_ || closing_ || !doc_ || !selected_ || !commitEdits()) return;
        const auto number=doc_->samples()[*selected_].number;
        if(doc_->samples()[*selected_].channels!=1) return;
        stopPatternPlayback();stop();cleanup();
        wxDialog dialog(this,wxID_ANY,"Editor slice",wxDefaultPosition,wxSize(850,740),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
        PreviewPlayer preview;
        auto* box=new wxBoxSizer(wxVERTICAL);
        auto* panel=new SlicePanel(&dialog,*doc_,number,[this,number]{refreshLibrary(number);updateDocumentState();},
            [&preview](const auto& bytes,double duration){preview.play(bytes,{},duration);},[&preview]{preview.stop();});
        box->Add(panel,1,wxEXPAND|wxALL,12);
        auto* close=new wxButton(&dialog,wxID_CLOSE,"Chiudi");auto* buttons=new wxBoxSizer(wxHORIZONTAL);buttons->AddStretchSpacer();buttons->Add(close,0,wxALL,12);box->Add(buttons,0,wxEXPAND);
        close->Bind(wxEVT_BUTTON,[&dialog](wxCommandEvent&){dialog.EndModal(wxID_OK);});
        wxAcceleratorEntry accelerators[2];accelerators[0].Set(wxACCEL_CMD,'Z',wxID_UNDO);
#ifdef __WXMAC__
        accelerators[1].Set(wxACCEL_CMD|wxACCEL_SHIFT,'Z',wxID_REDO);
#else
        accelerators[1].Set(wxACCEL_CMD,'Y',wxID_REDO);
#endif
        dialog.SetAcceleratorTable(wxAcceleratorTable(2,accelerators));
        dialog.Bind(wxEVT_MENU,[panel](wxCommandEvent&){panel->undo(false);},wxID_UNDO);
        dialog.Bind(wxEVT_MENU,[panel](wxCommandEvent&){panel->undo(true);},wxID_REDO);
        dialog.Bind(wxEVT_UPDATE_UI,[panel](wxUpdateUIEvent& e){e.Enable(panel->canUndo());},wxID_UNDO);
        dialog.Bind(wxEVT_UPDATE_UI,[panel](wxUpdateUIEvent& e){e.Enable(panel->canRedo());},wxID_REDO);
        dialog.SetSizer(box);dialog.SetMinSize(wxSize(760,520));dialog.CentreOnParent();
        fileDialogPending_=true;dialog.ShowModal();fileDialogPending_=false;preview.stop();
    }
    void makeSamples() {
        auto* page=new wxPanel(tabs_); auto* outer=new wxBoxSizer(wxVERTICAL);
        auto* main=new wxBoxSizer(wxHORIZONTAL); auto* browser=new wxPanel(page); auto* bs=new wxBoxSizer(wxVERTICAL); auto* filters=new wxBoxSizer(wxHORIZONTAL);
        search_=new wxSearchCtrl(browser,wxID_ANY); search_->SetDescriptiveText("Cerca nome o slot campione"); search_->ShowCancelButton(true);
        search_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){populate();});
        search_->Bind(wxEVT_SEARCH_CANCEL,[this](wxCommandEvent&){search_->SetValue("");});
        filters->Add(search_,1,wxRIGHT,10);
        wxArrayString choices; for(const auto* s:sampleFilters) choices.Add(wxString::FromUTF8(s)+" (0)");
        filter_=new wxChoice(browser,wxID_ANY,wxDefaultPosition,FromDIP(wxSize(215,-1)),choices); filter_->SetSelection(0);
        filter_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){populate();}); filters->Add(filter_);
        bs->Add(filters,0,wxEXPAND|wxBOTTOM,12);
        list_=new wxDataViewListCtrl(browser,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxDV_ROW_LINES|wxDV_MULTIPLE|wxBORDER_THEME);
        for(const auto& col:std::vector<std::pair<wxString,int>>{{"Slot",55},{"Nome",220},{"Tipo",75},{"Durata",82},{"Pattern",70}})
            list_->AppendTextColumn(col.first,wxDATAVIEW_CELL_INERT,col.second);
        list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[this](wxDataViewEvent&){
            if(!populating_) updateSelection();
        });
        list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,[this](wxDataViewEvent&){renameSample();});
        list_->Bind(wxEVT_DATAVIEW_ITEM_CONTEXT_MENU,[this](wxDataViewEvent& event){sampleContextMenu(event);});
        bs->Add(list_,1,wxEXPAND);
        browser->SetSizer(bs);
        browser->Bind(wxEVT_SIZE,[this,browser,filters](wxSizeEvent& event){
            const bool narrow=event.GetSize().x<browser->FromDIP(420);
            const int orientation=narrow?wxVERTICAL:wxHORIZONTAL;
            if(filters->GetOrientation()!=orientation) {
                filters->SetOrientation(orientation);
                auto* searchItem=filters->GetItem(search_);
                searchItem->SetProportion(narrow?0:1);
                searchItem->SetFlag(narrow?wxEXPAND|wxBOTTOM:wxRIGHT);
                searchItem->SetBorder(narrow?8:10);
                filters->GetItem(filter_)->SetFlag(narrow?wxEXPAND:0);
                browser->Layout();
            }
            event.Skip();
        });
        main->Add(browser,1,wxEXPAND|wxRIGHT,18);
        auto* inspector=new wxScrolledWindow(page,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxVSCROLL);
        // The contents keep their natural height; the viewport can shrink.
        inspector->SetMinSize(FromDIP(wxSize(320,0))); inspector->SetScrollRate(0,FromDIP(12));
        auto* ins=new wxBoxSizer(wxVERTICAL);
        auto* titleRow=new wxBoxSizer(wxHORIZONTAL);
        sampleSlot_=label(inspector,"",15,true); titleRow->Add(sampleSlot_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,6);
        sampleTitle_=new wxTextCtrl(inspector,wxID_ANY,"Seleziona un campione",wxDefaultPosition,wxDefaultSize,wxTE_PROCESS_ENTER|wxBORDER_NONE);
        sampleTitle_->SetFont(sampleTitle_->GetFont().Bold().MakeLarger()); sampleTitle_->SetMinSize(wxSize(0,-1));
        sampleTitle_->SetName("Nome del campione"); sampleTitle_->SetMaxLength(8); sampleTitle_->Disable();
        sampleTitle_->SetToolTip("Nome del campione: massimo 8 caratteri senza accenti. Invio conferma, Esc annulla.");
        sampleTitle_->Bind(wxEVT_TEXT,[this](wxCommandEvent&){titleDirty_=true;});
        sampleTitle_->Bind(wxEVT_TEXT_ENTER,[this](wxCommandEvent&){if(commitSampleTitle()) list_->SetFocus();});
        sampleTitle_->Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){commitSampleTitle();e.Skip();});
        sampleTitle_->Bind(wxEVT_KEY_DOWN,[this](wxKeyEvent& e){
            if(e.GetKeyCode()==WXK_ESCAPE && titleSample_ && doc_) {
                auto found=std::find_if(doc_->samples().begin(),doc_->samples().end(),[this](const auto& s){return s.number==*titleSample_;});
                if(found!=doc_->samples().end()) sampleTitle_->ChangeValue(text(found->name));
                sampleTitle_->DiscardEdits(); titleDirty_=false; list_->SetFocus();
            } else e.Skip();
        });
        titleRow->Add(sampleTitle_,1,wxALIGN_CENTER_VERTICAL); ins->Add(titleRow,0,wxEXPAND|wxBOTTOM,6);
        sampleMeta_=label(inspector,"Apri una libreria per iniziare",10,false,true); ins->Add(sampleMeta_,0,wxBOTTOM,14);
        wave_=new WaveView(inspector); ins->Add(wave_,0,wxEXPAND|wxBOTTOM,4);
        wave_->playbackHint(false);
        wave_->editMarkers([this]{commitSampleTitle(false);stop(); cleanup();},[this](std::uint32_t start,std::uint32_t end){
            if(!doc_ || !selected_) return;
            try {
                if(doc_->setSampleRange(*selected_,start,end)) {
                    select(*selected_,true); updateDocumentState();
                    showActivity("Marker aggiornati. Salva una copia ESX per conservare la modifica.");
                }
            } catch(const std::exception& e) {
                select(*selected_,true); wxMessageBox(wxString::FromUTF8(e.what()),"Marker del campione",wxOK|wxICON_ERROR,this);
            }
        },[this](std::uint32_t loop){
            if(!doc_ || !selected_) return;
            try {
                if(doc_->setSampleLoop(*selected_,loop)) {
                    select(*selected_,true); updateDocumentState();
                    showActivity("Inizio loop aggiornato. Salva una copia ESX per conservare la modifica.");
                }
            } catch(const std::exception& e) {
                select(*selected_,true); wxMessageBox(wxString::FromUTF8(e.what()),"Marker Inizio loop",wxOK|wxICON_ERROR,this);
            }
        },[this]{if(commitSampleTitle(false)) play();});
        ins->Add(wave_->navigation(inspector),0,wxEXPAND|wxBOTTOM,6);
        auto* playback=new wxBoxSizer(wxHORIZONTAL); playback->AddStretchSpacer();
        playTime_=label(inspector,wxString::FromUTF8("—"),10,false,true); playback->Add(playTime_,0,wxALIGN_CENTER_VERTICAL); ins->Add(playback,0,wxEXPAND|wxBOTTOM,18);
        auto* properties=new wxStaticBoxSizer(wxVERTICAL,inspector,wxString::FromUTF8("Proprietà del campione")); auto* parent=properties->GetStaticBox(); auto* grid=new wxFlexGridSizer(2,10,14); grid->AddGrowableCol(1);
        auto field=[&](const wxString& title,const wxArrayString& values) {
            grid->Add(label(parent,title,11),0,wxALIGN_CENTER_VERTICAL);
            auto* control=new wxChoice(parent,wxID_ANY,wxDefaultPosition,wxDefaultSize,values); control->Disable();
            grid->Add(control,1,wxEXPAND); return control;
        };
        wxArrayString stretchValues; stretchValues.Add("Off");
        for(int step=1;step<=128;++step) stretchValues.Add(wxString::Format(wxS("%d"),step));
        wxArrayString levelValues; levelValues.Add("0 dB"); levelValues.Add("+12 dB");
        stretch_=field("Stretch step",stretchValues); level_=field("Play level",levelValues);
        stretch_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){changeSampleParameter(true);});
        level_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&){changeSampleParameter(false);});
        stretch_->SetToolTip(wxString::FromUTF8("Lunghezza per lo stretch ESX: Off oppure 1–128 sedicesimi. I valori grezzi 128–254 equivalgono a Off e restano invariati finché non scegli un altro valore. L'ascolto del campione non applica lo stretch; il playback del pattern sì, con un'approssimazione software."));
        level_->SetToolTip("Livello di ascolto e del campione ESX: 0 dB oppure +12 dB. Il PCM originale resta invariato.");
        properties->Add(grid,1,wxEXPAND|wxALL,12); ins->Add(properties,0,wxEXPAND|wxBOTTOM,14);
        usage_=label(inspector,"Assegnazioni nei pattern",11,true); ins->Add(usage_,0,wxBOTTOM,5);
        usageDetail_=label(inspector,wxString::FromUTF8("—"),10,false,true); usageDetail_->SetMinSize(FromDIP(wxSize(300,48))); ins->Add(usageDetail_,0,wxEXPAND);
        inspector->SetSizer(ins); inspector->FitInside(); main->Add(inspector,0,wxEXPAND); outer->Add(main,1,wxEXPAND|wxALL,16);
        page->SetSizer(outer); tabs_->AddPage(page,"Campioni");
    }
    void makePatterns() {
        patternPanel_=new PatternPanel(tabs_);
        patternPanel_->callbacks([this]{
            stop();cleanup();const auto selection=selectedNumbers();refreshLibrary();selectNumbers(selection);updateDocumentState();
            showActivity("Pattern aggiornato. Salva una copia ESX per conservare la modifica.");
        },[this](int number){
            if(!doc_) return;stopPatternPlayback();stop();cleanup();
            const auto found=std::find_if(doc_->samples().begin(),doc_->samples().end(),[&](const auto& s){return s.number==number;});
            if(found!=doc_->samples().end()) patternPreview_.play(doc_->previewWav(*found),found->previewLoopStart(),found->rangeSeconds());
        },[this]{patternPreview_.stop();},[this]{return patternPreview_.playing();},[this](int number){
            if(!commitEdits()) return;
            search_->ChangeValue("");filter_->SetSelection(0);populate(false);selectNumbers({number});tabs_->SetSelection(0);
        },{},[this](const std::string& msg){showActivity(wxString::FromUTF8(msg));});
        patternPanel_->playbackCallbacks([this](int index,bool loop){
            if(!doc_) throw std::runtime_error("Apri una libreria ESX.");
            stop();cleanup();
#ifdef ESX_ENABLE_EMULATOR
            if(useEmulator_) {
                std::string error;if(!emulatorAudio_.play(*doc_,index,false,loop,patternPanel_->tubeGain(),error)) throw std::runtime_error(error);
                showActivity("Ascolto emulato del pattern. Step aggiornati durante l’ascolto; altri cambiamenti riavviano il trasporto.");return;
            }
#endif
            auto playback=esx::PatternPlayback::prepare(*doc_,std::size_t(index));
            playback.tubeGain=patternPanel_->tubeGain();
            std::string error;
            if(!patternAudio_.play(std::move(playback),loop,error)) throw std::runtime_error(error);
            showActivity("Anteprima del pattern "+text(doc_->patterns()[std::size_t(index)].slot())+". Le modifiche si sentono subito, senza fermare l'ascolto.");
        },[this]{
#ifdef ESX_ENABLE_EMULATOR
            emulatorAudio_.stop();
#endif
            patternAudio_.stop();
        },[this]{return patternAudio_.currentStep();},[this](int index){
#ifdef ESX_ENABLE_EMULATOR
            if(useEmulator_) {
                if(!doc_) return;std::string error;emulatorAudio_.update(*doc_,index,false,patternPanel_->tubeGain(),error);
                if(!error.empty()) throw std::runtime_error(error);return;
            }
#endif
            if(!doc_) throw std::runtime_error("Apri una libreria ESX.");
            if(!patternAudio_.isPlaying()) return; // a finite run just ended: the panel timer stops it
            auto playback=esx::PatternPlayback::prepare(*doc_,std::size_t(index),48000,patternAudio_.current());
            playback.tubeGain=patternPanel_->tubeGain();
            std::string error;
            if(!patternAudio_.update(std::move(playback),error)) throw std::runtime_error(error);
        });
        tabs_->AddPage(patternPanel_,"Pattern");
    }
    void makeSongs() {
        songPanel_=new SongPanel(tabs_);
        songPanel_->callbacks([this]{updateDocumentState();},{},[this](const std::string& msg){showActivity(wxString::FromUTF8(msg));});
        songPanel_->playbackCallbacks([this](int song,bool loop){
            if(!doc_) throw std::runtime_error("Apri una libreria ESX.");
            stopPatternPlayback();stop();cleanup();
#ifdef ESX_ENABLE_EMULATOR
            if(useEmulator_) {
                std::string error;if(!emulatorAudio_.play(*doc_,song,true,loop,patternPanel_->tubeGain(),error)) throw std::runtime_error(error);
                showActivity("Ascolto emulato della Song. Step aggiornati durante l’ascolto; altri cambiamenti riavviano il trasporto.");return;
            }
#endif
            auto playback=esx::SongPlayback::prepare(*doc_,song,48000,patternPanel_->tubeGain());
            std::string error;if(!songAudio_.play(std::move(playback),loop,error)) throw std::runtime_error(error);
            showActivity("Anteprima Song "+text(doc_->songs()[std::size_t(song)].slot())+". Le modifiche interrompono l'ascolto.");
        },[this]{
#ifdef ESX_ENABLE_EMULATOR
            emulatorAudio_.stop();
#endif
            songAudio_.stop();
        },[this]{return songAudio_.current();});
        tabs_->AddPage(songPanel_,"Song");
    }
    void fillPatterns() {patternPanel_->refresh(doc_.get());}
    void fillSongs() {songPanel_->refresh(doc_.get());}
    void makeGlobals() {
        globalPanel_=new GlobalPanel(tabs_);
        globalPanel_->callbacks([this]{updateDocumentState();},{},[this](const std::string& msg){showActivity(wxString::FromUTF8(msg));});
        tabs_->AddPage(globalPanel_,"Globali");
    }
    void fillGlobals() {globalPanel_->refresh(doc_.get());}
    void sampleContextMenu(wxDataViewEvent& event) {
        if(!doc_ || fileDialogPending_ || closing_) return;
        const auto item=event.GetItem();
        // Keep a multi-selection when opening its menu. An unselected row
        // becomes the sole target; blank space must not target an old sample.
        if(!item.IsOk() || !list_->IsSelected(item)) {
            populating_=true;
            list_->UnselectAll();
            if(item.IsOk()) list_->Select(item);
            populating_=false;
            updateSelection();
        }
        list_->SetFocus();
        const auto numbers=selectedNumbers();
        const bool single=numbers.size()==1;
        wxMenu menu;
        auto add=[&](int id,const wxString& title,bool enabled){menu.Append(id,title);menu.Enable(id,enabled);};
        add(idExportWav,wxString::FromUTF8("Esporta WAV…"),single);
        add(idReplaceWav,wxString::FromUTF8("Sostituisci WAV…"),single);
        add(idDeleteSamples,wxString::FromUTF8("Elimina campioni…"),!numbers.empty());
        menu.AppendSeparator();
        add(idEditSlices,wxString::FromUTF8("Modifica slice…"),single && selected_ && doc_->samples()[*selected_].channels==1);
        add(idRenameSample,wxString::FromUTF8("Rinomina campione…"),single);
        add(idCopySample,wxString::FromUTF8(single?"Copia campione…":"Copia campioni…"),!numbers.empty());
        add(idMoveSample,wxString::FromUTF8(single?"Sposta campione…":"Sposta campioni…"),!numbers.empty());
        add(idSwapSample,wxString::FromUTF8("Scambia campione con…"),single);
        menu.AppendSeparator();
        // Sample clipboard commands. Dedicated IDs never reach a search/text
        // field that had focus earlier, and keep Cocoa from enabling its
        // standard text-edit selectors against another responder.
        add(idContextCut,"Taglia",!numbers.empty()); add(idContextCopy,"Copia",!numbers.empty()); add(idContextPaste,"Incolla",!sampleClipboard_.empty());
        add(idContextSelectAll,"Seleziona tutto",!visible_.empty());
        // Dispatch only after the native popup closes, so modal dialogs and
        // file panels use the same handlers as the main menu without overlap.
        const int action=list_->GetPopupMenuSelectionFromUser(menu);
        if(action==wxID_NONE || fileDialogPending_ || closing_) return;
        if(action==idContextSelectAll) {list_->SelectAll();updateSelection();return;}
        wxCommandEvent command(wxEVT_MENU,action);
        command.SetEventObject(list_);
        ProcessWindowEvent(command);
    }
    std::vector<int> selectedNumbers() const {
        std::vector<int> numbers;
        if(!doc_ || !list_) return numbers;
        wxDataViewItemArray items; list_->GetSelections(items);
        for(const auto& item:items) {
            int row=list_->ItemToRow(item);
            if(row>=0 && std::size_t(row)<visible_.size() && visible_[row]<doc_->samples().size())
                numbers.push_back(doc_->samples()[visible_[row]].number);
        }
        std::sort(numbers.begin(),numbers.end());
        return numbers;
    }
    void selectNumbers(const std::vector<int>& numbers) {
        wxDataViewItemArray items;
        for(std::size_t row=0;row<visible_.size();++row)
            if(std::find(numbers.begin(),numbers.end(),doc_->samples()[visible_[row]].number)!=numbers.end()) items.push_back(list_->RowToItem(row));
        if(items.empty() && !visible_.empty()) items.push_back(list_->RowToItem(0));
        populating_=true; list_->SetSelections(items); populating_=false;
        if(!items.empty()) list_->EnsureVisible(items[0]);
        updateSelection();
    }
    void populate(bool preserveSelection=true) {
        if(!list_) return;
        auto previous=preserveSelection?selectedNumbers():std::vector<int>{};
        populating_=true; list_->DeleteAllItems(); visible_.clear();
        std::array<std::size_t,4> counts{};
        const int mode=filter_->GetSelection();
        if(doc_) {
            auto query=search_->GetValue().Lower();
            for(std::size_t i=0;i<doc_->samples().size();++i) {
                const auto& s=doc_->samples()[i];
                if(!query.empty() && !text(s.name).Lower().Contains(query) && !text(s.slot()).Lower().Contains(query)) continue;
                ++counts[0]; ++counts[s.channels==1?1:2];
                if(s.patterns.empty()) ++counts[3];
                if((mode==1 && s.channels!=1)||(mode==2 && s.channels!=2)||(mode==3 && !s.patterns.empty())) continue;
                visible_.push_back(i); wxVector<wxVariant> row;
                row.push_back(text(s.slot())); row.push_back(text(s.name)); row.push_back(s.channels==1?"Mono":"Stereo");
                row.push_back(number(s.seconds(),3)+" s"); row.push_back(wxString::Format(wxS("%zu"),s.patterns.size())); list_->AppendItem(row);
            }
        }
        for(std::size_t i=0;i<counts.size();++i) {
            auto title=wxString::FromUTF8(sampleFilters[i])+wxString::Format(wxS(" (%zu)"),counts[i]);
            if(filter_->GetString(i)!=title) filter_->SetString(i,title);
        }
        filter_->SetSelection(mode);
        populating_=false;
        selectNumbers(previous);
    }
    void updateSelection() {
        auto numbers=selectedNumbers();
        commitSampleTitle(false);
        if(numbers.size()==1) {
            auto found=std::find_if(doc_->samples().begin(),doc_->samples().end(),[&](const auto& s){return s.number==numbers[0];});
            select(static_cast<std::size_t>(found-doc_->samples().begin()));
        } else {
            stop(); cleanup(); selected_.reset(); wave_->clear(); wave_->SetCursor(wxCursor(wxCURSOR_ARROW));
            titleSample_.reset(); titleDirty_=false; sampleSlot_->SetLabel(""); sampleTitle_->Disable();
            sampleTitle_->ChangeValue(numbers.empty()?"Nessun campione selezionato":wxString::Format(wxS("%zu campioni selezionati"),numbers.size()));
            if(numbers.empty()) sampleMeta_->SetLabel(doc_ && doc_->samples().empty()?wxString::FromUTF8("Libreria vuota · usa Modifica → Importa WAV per aggiungere campioni"):"Prova un altro filtro o apri una libreria");
            else {
                auto preview=doc_->previewDeletion(numbers);
                sampleMeta_->SetLabel("Audio: "+number(preview.audioBytes/1048576.,2)+wxString::FromUTF8(" MiB · ")+wxString::Format(wxS("%zu pattern coinvolti"),preview.patterns.size()));
            }
            for(auto* field:{stretch_,level_}) {field->SetSelection(wxNOT_FOUND);field->Disable();}
            playTime_->SetLabel(wxString::FromUTF8("—")); usage_->SetLabel("Assegnazioni nei pattern"); usageDetail_->SetLabel(wxString::FromUTF8("—"));
            sampleTitle_->GetParent()->Layout();
        }
    }
    void select(std::size_t i,bool markersOnly=false) {
        stop(); cleanup(); selected_=i; const auto& s=doc_->samples()[i];
        titleSample_=s.number; sampleSlot_->SetLabel(text(s.slot())+wxString::FromUTF8(" ·"));
        sampleTitle_->Enable(); sampleTitle_->ChangeValue(text(s.name)); sampleTitle_->DiscardEdits(); titleDirty_=false;
        sampleMeta_->SetLabel((s.channels==1?"Mono":"Stereo")+wxString::FromUTF8(" · ")+wxString::Format(wxS("%u Hz · 16 bit"),s.rate));
        while(stretch_->GetCount()>129) stretch_->Delete(stretch_->GetCount()-1);
        if(s.stretch==255) stretch_->SetSelection(0);
        else if(s.stretch<128) stretch_->SetSelection(s.stretch+1);
        // 128–254 are negative as a signed byte, like Off (255 = −1). The
        // factory library uses 128 on some phrase loops; Stretch parts reject
        // these samples as with Off. The raw byte is kept until a new choice.
        else stretch_->SetSelection(stretch_->Append(wxString::Format(wxS("Off (valore originale %d)"),s.stretch)));
        while(level_->GetCount()>2) level_->Delete(level_->GetCount()-1);
        level_->SetSelection(s.level<=1?s.level:level_->Append(wxString::Format(wxS("Valore esistente (%d)"),s.level)));
        stretch_->Enable();level_->Enable();
        wave_->set(*doc_,s,markersOnly); wave_->SetCursor(wxCursor(wxCURSOR_HAND));
        playTime_->SetLabel("0,000 / "+number(s.rangeSeconds(),3)+" s");
        usage_->SetLabel(wxString::Format(wxS("Assegnato in %zu pattern"),s.patterns.size()));
        wxString detail;
        for(std::size_t n=0;n<std::min<std::size_t>(8,s.patterns.size());++n) {
            if(n) detail+=wxString::FromUTF8(" · "); detail+=text(doc_->patterns()[s.patterns[n]].slot());
        }
        if(s.patterns.size()>8) detail+=wxString::FromUTF8(" · …");
        usageDetail_->SetLabel(detail.empty()?"Nessuna assegnazione nei 256 slot":detail); usageDetail_->Wrap(FromDIP(300));
        sampleTitle_->GetParent()->Layout();
    }
    void changeSampleParameter(bool stretch) {
        if(fileDialogPending_ || closing_ || !doc_ || !selected_) return;
        const int value=(stretch?stretch_:level_)->GetSelection();
        if((stretch && (value<0 || value>128)) || (!stretch && (value<0 || value>1))) return;
        if(!commitEdits()) {select(*selected_);return;}
        stop(); cleanup();
        try {
            bool changed=stretch?doc_->setSampleStretch(*selected_,value):doc_->setSamplePlayLevel(*selected_,value==1?12:0);
            if(changed) {
                select(*selected_); updateDocumentState();
                showActivity("Parametro del campione aggiornato. Salva una copia ESX per conservare la modifica.");
            }
        } catch(const std::exception& e) {
            select(*selected_); wxMessageBox(wxString::FromUTF8(e.what()),"Parametro del campione",wxOK|wxICON_ERROR,this);
        }
    }
    void queueFileDialog(FilePurpose purpose) {
        if((purpose==FilePurpose::SaveWav || purpose==FilePurpose::ReplaceWav) && tabs_->GetSelection()!=0) return;
        if(fileDialogPending_ || closing_) return;
        if(!commitEdits()) return;
        fileDialogPending_=true;
        // Finish the native button/menu accessibility action before presenting
        // a file panel. Pending work belongs to this wx handler.
        CallAfter([this,purpose] {
            if(IsBeingDeleted()) return;
            try {
                switch(purpose) {
                    case FilePurpose::OpenEsx:openDialog();break;
                    case FilePurpose::OpenWav:importWav();break;
                    case FilePurpose::ReplaceWav:replaceWav();break;
                    case FilePurpose::SaveEsx:saveCopyDialog();break;
                    case FilePurpose::SaveWav:exportWav();break;
                }
            } catch(...) {
                fileDialogPending_=false;
                throw;
            }
        });
    }
    void openDialog() {
        chooseFile(this,FilePurpose::OpenEsx,[this](FileSelection file){
            fileDialogPending_=false;
            if(file) load(wxString::FromUTF8(file->u8string()));
        },source_.empty()?std::filesystem::path{}:pathOf(wxFileName(source_).GetPath()));
    }
    // File > New library: choose the model, then a new file name; the empty
    // library is written and verified there, then opened like any other.
    // Existing files are never replaced.
    void newLibrary() {
        if(fileDialogPending_ || closing_) return;
        CallAfter([this]{
            if(fileDialogPending_ || closing_ || IsBeingDeleted()) return;
            confirmAbandon([this](bool proceed){if(proceed) chooseNewLibrary();});
        });
    }
    void chooseNewLibrary() {
        wxArrayString formats;
        formats.Add(wxString::FromUTF8("ESX-1 (SmartMedia)"));formats.Add(wxString::FromUTF8("ESX-1SD (scheda SD)"));
        wxSingleChoiceDialog dialog(this,wxString::FromUTF8("Una libreria vuota: nessun campione, 256 pattern Init, 64 song vuote e impostazioni globali predefinite.\nScegli il modello: i due formati hanno la stessa struttura e differiscono solo nella firma del file."),"Nuova libreria",formats);
        dialog.SetSelection(doc_ && doc_->format()==esx::LibraryFormat::Esx1Sd?1:0);
        if(dialog.ShowModal()!=wxID_OK) return;
        const auto format=dialog.GetSelection()==1?esx::LibraryFormat::Esx1Sd:esx::LibraryFormat::Esx1;
        fileDialogPending_=true;
        chooseFile(this,FilePurpose::SaveEsx,[this,format](FileSelection destination){
            fileDialogPending_=false;
            if(!destination) return;
            const auto path=wxString::FromUTF8(destination->u8string());
            try {
                if(wxFileName(path).GetExt().Lower()!="esx") throw std::runtime_error("Usa l'estensione .esx per la nuova libreria.");
                if(wxFileName::Exists(path)) throw std::runtime_error("Il file esiste già: la nuova libreria non sostituisce file esistenti. Scegli un altro nome.");
                esx::Document::blank(format).saveCopy(*destination);
            } catch(const std::exception& e) {
                wxMessageBox(wxString::FromUTF8(e.what()),"Nuova libreria non creata",wxOK|wxICON_ERROR,this);return;
            }
            if(loadNow(path)) showActivity("Nuova libreria creata e verificata: "+path);
        },source_.empty()?std::filesystem::path{}:pathOf(wxFileName(source_).GetPath()),"Nuova libreria.esx");
    }
    void cleanup() {
        audio_.stop();
        if(!temp_.empty()) { wxRemoveFile(temp_); temp_.clear(); }
    }
    // Pattern playback survives edits (the panel swaps in each change); it
    // stops only for other audio, a document change or closing.
    void stopPatternPlayback() {
#ifdef ESX_ENABLE_EMULATOR
        emulatorAudio_.stop();
#endif
        patternAudio_.stop();
        if(patternPanel_) patternPanel_->resetPatternPlayback();
    }
    void stop() {
        bool keepSong=false;
#ifdef ESX_ENABLE_EMULATOR
        // Like native Pattern playback, an emulated Pattern survives document edits.
        // Explicit sample audition and transport changes call stopPatternPlayback.
        keepSong=preserveEmulatorSong_;
        if(!keepSong && (!patternPanel_ || !patternPanel_->patternPlaying())) emulatorAudio_.stop();
#endif
        songAudio_.stop();if(songPanel_ && !keepSong) songPanel_->resetSongPlayback();
        timer_.Stop(); audio_.stop();patternPreview_.stop();
        if(wave_) {
            wave_->position(0);
            wave_->playbackHint(false);
        }
        if(selected_ && doc_ && playTime_) {
            playTime_->SetLabel("0,000 / "+number(doc_->samples()[*selected_].rangeSeconds(),3)+" s");
            playTime_->GetParent()->Layout();
        }
    }
    void play() {
        if(timer_.IsRunning()) { stop(); return; }
        if(!selected_ || !doc_) return;
        try {
            stopPatternPlayback();stop();cleanup(); const auto& sample=doc_->samples()[*selected_]; auto bytes=doc_->previewWav(sample);
            auto stem=wxFileName::CreateTempFileName("electribe-"); temp_=stem+".wav"; wxRemoveFile(stem);
            wxFFile f(temp_,"wb"); if(!f.IsOpened() || f.Write(bytes.data(),bytes.size())!=bytes.size()) throw std::runtime_error("Impossibile preparare l'audio per l'ascolto."); f.Close();
            std::string error;
            if(!audio_.play(pathOf(temp_),error,sample.previewLoopStart())) throw std::runtime_error(error);
            timer_.Start(30);
            wave_->position(double(sample.start)/std::max<std::uint32_t>(1,sample.frames-1));
            wave_->playbackHint(true);
        } catch(const std::exception& e) { stop(); cleanup(); wxMessageBox(wxString::FromUTF8(e.what()),"Ascolto",wxOK|wxICON_ERROR,this); }
    }
    void tick(wxTimerEvent&) {
        if(!selected_ || !doc_) { stop(); return; }
        const auto& s=doc_->samples()[*selected_]; double elapsed=audio_.elapsedSeconds();
        if(!audio_.isPlaying() || (!s.previewLoopStart() && elapsed>=s.rangeSeconds())) { stop(); return; }
        elapsed=s.previewElapsed(elapsed);
        wave_->position((s.start+elapsed*s.rate)/std::max<std::uint32_t>(1,s.frames-1)); playTime_->SetLabel(number(elapsed,3)+" / "+number(s.rangeSeconds(),3)+" s");
        if(s.previewLoopStart()) playTime_->SetLabel(playTime_->GetLabel()+wxString::FromUTF8(" · Loop"));
        playTime_->GetParent()->Layout();
    }
    void exportWav() {
        if(!selected_ || !doc_) { fileDialogPending_=false; return; }
        auto sample=doc_->samples()[*selected_];
        wxString filename=text(sample.slot())+"-"+text(sample.name)+".wav";
        for(auto c:wxString("/\\:*?\"<>|")) filename.Replace(wxString(c),"_");
        chooseFile(this,FilePurpose::SaveWav,[this,sample](FileSelection destination){
            fileDialogPending_=false;
            if(!destination) return;
            try {
                auto chosen=wxString::FromUTF8(destination->u8string());
                auto out=*destination,input=pathOf(source_);
                auto ext=wxFileName(chosen).GetExt().Lower();
                if(ext=="esx" || (std::filesystem::exists(out) && std::filesystem::equivalent(out,input)))
                    throw std::runtime_error("Scegli una destinazione WAV diversa dal file ESX.");
                auto bytes=doc_->wav(sample); wxFFile f(chosen,"wb");
                if(!f.IsOpened() || f.Write(bytes.data(),bytes.size())!=bytes.size()) throw std::runtime_error("Esportazione WAV non riuscita.");
                f.Close(); showActivity("Campione "+text(sample.slot())+" esportato in WAV: "+chosen);
            } catch(const std::exception& e) { wxMessageBox(wxString::FromUTF8(e.what()),"Esportazione WAV",wxOK|wxICON_ERROR,this); }
        },{},filename.utf8_string());
    }
};

bool DropTarget::OnDropFiles(wxCoord,wxCoord,const wxArrayString& files) {
    if(files.size()!=1) { wxMessageBox("Trascina una libreria ESX alla volta.","Apri libreria",wxOK|wxICON_INFORMATION,editor_); return false; }
    editor_->load(files[0]); return true;
}

class App final : public wxApp {
    wxString startup_;
    Editor* frame_=nullptr;
public:
    void OnInitCmdLine(wxCmdLineParser& parser) override {
        wxApp::OnInitCmdLine(parser);
        parser.AddParam("libreria.esx",wxCMD_LINE_VAL_STRING,wxCMD_LINE_PARAM_OPTIONAL);
    }
    bool OnCmdLineParsed(wxCmdLineParser& parser) override {
        if(parser.GetParamCount()) startup_=parser.GetParam(0);
        return wxApp::OnCmdLineParsed(parser);
    }
    bool OnInit() override {
        if(!wxApp::OnInit()) return false;
        SetAppName("Open Electribe"); frame_=new Editor; frame_->Show(); SetTopWindow(frame_);
        if(!startup_.empty()) CallAfter([this]{frame_->load(startup_);});
        return true;
    }
#ifdef __WXMAC__
    void MacOpenFile(const wxString& path) override {
        if(frame_) frame_->load(path); else startup_=path;
    }
#endif
};
}
wxIMPLEMENT_APP(App);
