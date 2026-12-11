// Optional native widget integration test. Dispatches wx events in its own
// window, uses an in-memory document and never saves or changes its fixture.
#include "wave_view.hpp"
#include <iostream>
#include <stdexcept>

namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
class TestApp final : public wxApp {
    int result_=0,plays_=0;
    std::unique_ptr<esx::Document> doc_;
    std::size_t sample_=0;
    wxFrame* frame_=nullptr;
    WaveView* wave_=nullptr;
    wxScrollBar* scrollbar_=nullptr;
    wxButton *plus_=nullptr,*minus_=nullptr,*fit_=nullptr;
    wxStaticText *zoom_=nullptr,*selection_=nullptr;
    void key(int code,bool shift=false) {
        wxKeyEvent e(wxEVT_KEY_DOWN);e.m_keyCode=code;e.SetShiftDown(shift);wave_->GetEventHandler()->ProcessEvent(e);
    }
    void mouse(wxEventType type,int x,int y) {
        wxMouseEvent e(type);e.SetPosition(wxPoint(x,y));wave_->GetEventHandler()->ProcessEvent(e);
    }
    void click(int x,int y) {mouse(wxEVT_LEFT_DOWN,x,y);mouse(wxEVT_LEFT_UP,x,y);}
    void button(wxButton* b) {wxCommandEvent e(wxEVT_BUTTON,b->GetId());b->GetEventHandler()->ProcessEvent(e);}
    void scroll(wxEventType type,int pos=0) {wxScrollEvent e(type,scrollbar_->GetId(),pos,wxHORIZONTAL);scrollbar_->GetEventHandler()->ProcessEvent(e);}
    void refresh(bool markersOnly=false) {wave_->set(*doc_,doc_->samples()[sample_],markersOnly);}
    void run() {
        const auto snapshot=doc_->serialize(),pcm=doc_->wav(doc_->samples()[0]),preview=doc_->previewWav(doc_->samples()[0]);
        const auto loop=doc_->samples()[0].previewLoopStart();
        check(!scrollbar_->IsEnabled() && plus_->IsEnabled() && !minus_->IsEnabled() && !fit_->IsEnabled(),"Whole-sample controls must have correct enabled states");
        check(selection_->GetLabel().Contains("8064 frame"),"Selection readout must count inclusive endpoints");
        wxMouseEvent wheel(wxEVT_MOUSEWHEEL);wheel.SetPosition(wxPoint(160,130));wheel.m_wheelRotation=120;wheel.m_wheelDelta=120;wheel.SetControlDown(true);
        wave_->GetEventHandler()->ProcessEvent(wheel);
        check(scrollbar_->IsEnabled() && scrollbar_->GetThumbPosition()>0 && scrollbar_->GetThumbSize()<scrollbar_->GetRange(),"Pointer zoom event must expose a movable viewport");
        check(zoom_->GetLabel().Contains("1,4x") && minus_->IsEnabled() && fit_->IsEnabled(),"Zoom readout and controls must reflect wheel zoom");
        button(plus_);const auto zoom=zoom_->GetLabel();const auto beforePan=scrollbar_->GetThumbPosition();
        mouse(wxEVT_LEFT_DOWN,160,130);mouse(wxEVT_MOTION,100,130);mouse(wxEVT_LEFT_UP,100,130);
        check(scrollbar_->GetThumbPosition()>beforePan && plays_==0,"Dragging audio must pan right without toggling playback");
        check(zoom_->GetLabel()==zoom,"Panning must preserve zoom");
        click(160,130);click(160,130);check(plays_==2,"Stationary waveform clicks must still toggle playback callbacks");
        mouse(wxEVT_LEFT_DOWN,160,130);mouse(wxEVT_MOTION,160,160);mouse(wxEVT_LEFT_UP,160,160);
        check(plays_==2,"A vertical drag must not be mistaken for a playback click");
        const auto beforeCancel=scrollbar_->GetThumbPosition();
        mouse(wxEVT_LEFT_DOWN,160,130);mouse(wxEVT_MOTION,220,130);key(WXK_ESCAPE);
        check(scrollbar_->GetThumbPosition()==beforeCancel && !wave_->HasCapture() && plays_==2,"Escape must cancel pan and release mouse without playback");
        mouse(wxEVT_LEFT_DOWN,160,130);mouse(wxEVT_MOTION,100,130);wave_->ReleaseMouse();
        wxMouseCaptureLostEvent lost(wave_->GetId());wave_->GetEventHandler()->ProcessEvent(lost);
        check(scrollbar_->GetThumbPosition()==beforeCancel && plays_==2,"Capture loss must restore both viewport and scrollbar without playback");
        scroll(wxEVT_SCROLL_BOTTOM);check(scrollbar_->GetThumbPosition()+scrollbar_->GetThumbSize()==scrollbar_->GetRange(),"Native scrollbar must reach the exact last frame");
        check(doc_->serialize()==snapshot && !doc_->isModified() && doc_->wav(doc_->samples()[0])==pcm && doc_->previewWav(doc_->samples()[0])==preview,"Zoom, pan and click dispatch must leave ESX and audio unchanged");
        check(doc_->samples()[0].previewLoopStart()==loop,"Navigation must preserve intro/loop offsets");
        const auto farRight=scrollbar_->GetThumbPosition();click(40,10);
        check(scrollbar_->GetThumbPosition()<farRight && doc_->serialize()==snapshot,"Clicking offscreen start label must reveal it without moving it");
        click(40,10);check(doc_->serialize()==snapshot && !doc_->isModified(),"A stationary marker click must not round its frame or create an edit");
        key(WXK_RIGHT);check(doc_->samples()[0].start==129 && doc_->isModified(),"Native right-arrow event must move start by one frame");
        check(zoom_->GetLabel()==zoom,"Marker commit must preserve zoom");
        const auto beforeDrag=doc_->serialize();
        const auto expectedDrag=static_cast<std::uint32_t>(std::llround(129+5*(8487/(2*std::sqrt(2.)))/(wave_->GetClientSize().x-24)));
        mouse(wxEVT_LEFT_DOWN,40,10);mouse(wxEVT_MOTION,45,10);
        check(doc_->serialize()==beforeDrag,"Zoomed marker motion must not commit before release");
        mouse(wxEVT_LEFT_UP,45,10);
        check(doc_->samples()[0].start==expectedDrag && zoom_->GetLabel()==zoom,"Dragging a zoomed marker must use visible frame coordinates");
        check(doc_->undo() && doc_->samples()[0].start==129,"One undo must restore the whole zoomed marker drag");refresh(true);
        key(WXK_LEFT,true);check(doc_->samples()[0].start==119,"Shift-left must move start by ten frames");
        key(WXK_DOWN);key(WXK_RIGHT);check(doc_->samples()[0].end==8192,"Down must select End and right must nudge End");
        key(WXK_DOWN);key(WXK_RIGHT);check(doc_->samples()[0].loop==513,"Down must select Loop and right must nudge Loop");
        check(doc_->undo(),"Keyboard marker edit must be undoable");refresh();check(doc_->samples()[0].loop==512 && zoom_->GetLabel()==zoom,"Undo refresh must restore Loop without resetting zoom");
        check(doc_->redo(),"Keyboard marker edit must be redoable");refresh();check(doc_->samples()[0].loop==513 && zoom_->GetLabel()==zoom,"Redo refresh must restore Loop without resetting zoom");
        button(fit_);check(!scrollbar_->IsEnabled() && zoom_->GetLabel()=="1,0x","Tutto must restore the whole sample");
        button(plus_);key(WXK_HOME);check(!scrollbar_->IsEnabled(),"Home must restore the whole sample");
        button(plus_);key('0');check(!scrollbar_->IsEnabled(),"Zero must restore the whole sample");
        button(plus_);scroll(wxEVT_SCROLL_BOTTOM);const auto thumb=scrollbar_->GetThumbPosition();key(WXK_PAGEUP);
        check(scrollbar_->GetThumbPosition()<thumb && plays_==2,"Page Up must pan without playback");
        key(WXK_SPACE);check(plays_==3,"Space with waveform focus must invoke playback");
        const auto clean=doc_->serialize();doc_->markSaved();
        // Deep zoom redraws exact PCM; navigation and painting must stay clean.
        for(int i=0;i<20;++i) key('+');wave_->Refresh();wave_->Update();
        check(!plus_->IsEnabled() && doc_->serialize()==clean && !doc_->isModified(),"Maximum zoom and redraw must remain finite and non-destructive");
        key('0');scroll(wxEVT_SCROLL_THUMBTRACK,0);check(!doc_->isModified(),"Reset navigation must not add document edits");
        frame_->SetClientSize(320,430);frame_->Layout();
        check(wave_->GetClientSize().x>=296 && wave_->GetClientSize().x<=320,"Navigation must fit a narrow inspector");
        esx::WavAudio stereo{44100,2,{}};for(int i=0;i<64;++i) {stereo.pcm.push_back(i*100);stereo.pcm.push_back(-i*100);}
        const auto imported=doc_->importWav(stereo,"STEREO");
        for(sample_=0;sample_<doc_->samples().size();++sample_) if(doc_->samples()[sample_].number==imported) break;
        refresh();check(!doc_->samples()[sample_].loop && !scrollbar_->IsEnabled(),"Changing sample must fit stereo audio with no loop marker");
        key(WXK_DOWN);key(WXK_DOWN);key(WXK_RIGHT);
        check(doc_->samples()[sample_].start==1 && !doc_->samples()[sample_].loop,"Up/down marker cycling must skip unavailable stereo Loop");
        wave_->clear();check(!plus_->IsEnabled() && !minus_->IsEnabled() && !fit_->IsEnabled() && !scrollbar_->IsEnabled(),"Empty selection must disable navigation controls");
        const auto calls=plays_;click(160,130);key(WXK_SPACE);check(plays_==calls,"An empty waveform must not invoke playback");
        wave_->set(esx::WavAudio{44100,1,{1234}});wave_->Refresh();wave_->Update();
        check(!plus_->IsEnabled() && !scrollbar_->IsEnabled(),"Single-frame audio must render without enabling invalid zoom");
        std::cout<<checks<<" native wx waveform event checks passed; fixture was never written\n";
    }
public:
    bool OnInit() override {
        if(argc!=2) {std::cerr<<"Usage: esx-wave-view-tests fixture.esx\n";return false;}
        try {
            doc_=std::make_unique<esx::Document>(esx::Document::load(std::filesystem::u8path(argv[1].utf8_string())));
            doc_->setSampleRange(0,128,8191);doc_->setSampleLoop(0,512);doc_->markSaved();
            frame_=new wxFrame(nullptr,wxID_ANY,"Waveform widget tests",wxDefaultPosition,wxSize(360,450));
            auto* box=new wxBoxSizer(wxVERTICAL);wave_=new WaveView(frame_);
            wave_->editMarkers([]{},[this](auto a,auto z){doc_->setSampleRange(sample_,a,z);refresh(true);},[this](auto loop){doc_->setSampleLoop(sample_,loop);refresh(true);},[this]{++plays_;});
            box->Add(wave_,0,wxEXPAND);box->Add(wave_->navigation(frame_),0,wxEXPAND);frame_->SetSizer(box);
            for(auto* child:frame_->GetChildren()) {
                if(auto* s=dynamic_cast<wxScrollBar*>(child)) scrollbar_=s;
                if(auto* b=dynamic_cast<wxButton*>(child)) {if(b->GetLabel()=="+") plus_=b;else if(b->GetLabel()=="Tutto") fit_=b;else minus_=b;}
                if(auto* s=dynamic_cast<wxStaticText*>(child)) {if(s->GetName()=="Ingrandimento della forma d'onda") zoom_=s;else selection_=s;}
            }
            refresh();frame_->Show();
            CallAfter([this]{try {run();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';result_=1;}frame_->Destroy();});
            return true;
        } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return false;}
    }
    int OnRun() override {wxApp::OnRun();return result_;}
};
}
wxIMPLEMENT_APP(TestApp);
