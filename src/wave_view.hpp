#pragma once
#include "esx.hpp"
#include "waveform.hpp"
#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <wx/scrolbar.h>
#include <functional>

class WaveView final : public wxPanel {
    esx::WaveformPeaks peaks_;
    esx::WaveformViewport view_,panOrigin_;
    const esx::Document* document_=nullptr;
    int sampleNumber_=-1,selectedMarker_=1,dragMarker_=0,pressX_=0,pressY_=0;
    double seconds_=0,position_=0,dragOffset_=0;
    std::uint32_t frames_=0,start_=0,end_=0,originalStart_=0,originalEnd_=0;
    std::optional<std::uint32_t> loop_,originalLoop_;
    std::vector<esx::SampleSlice> regions_;
    int selectedRegion_=-1;
    std::uint32_t regionLow_=0,regionHigh_=0;
    std::function<void(std::uint32_t)> regionClick_;
    bool bodyPressed_=false,bodyMoved_=false,panOnly_=false;
    wxScrollBar* scrollbar_=nullptr;
    wxButton *zoomIn_=nullptr,*zoomOut_=nullptr,*fit_=nullptr;
    wxStaticText *zoomText_=nullptr,*selectionText_=nullptr;
    std::function<void()> editBegin_,play_;
    std::function<void(std::uint32_t,std::uint32_t)> rangeChanged_;
    std::function<void(std::uint32_t)> loopChanged_;
public:
    explicit WaveView(wxWindow* parent):wxPanel(parent,wxID_ANY,wxDefaultPosition,wxSize(-1,152),wxWANTS_CHARS) {
        SetMinSize(wxSize(-1,152));SetBackgroundStyle(wxBG_STYLE_PAINT);SetName("Forma d'onda del campione");
        Bind(wxEVT_PAINT,&WaveView::paint,this);
        Bind(wxEVT_LEFT_DOWN,&WaveView::mouseDown,this);Bind(wxEVT_LEFT_UP,&WaveView::mouseUp,this);
        Bind(wxEVT_MIDDLE_DOWN,&WaveView::mouseDown,this);Bind(wxEVT_MIDDLE_UP,&WaveView::mouseUp,this);
        Bind(wxEVT_MOTION,&WaveView::motion,this);Bind(wxEVT_MOUSEWHEEL,&WaveView::wheel,this);
        Bind(wxEVT_MOUSE_CAPTURE_LOST,[this](wxMouseCaptureLostEvent&){cancelInteraction();navigationChanged();});
        Bind(wxEVT_KEY_DOWN,&WaveView::keyDown,this);
        Bind(wxEVT_SET_FOCUS,[this](wxFocusEvent& e){Refresh();e.Skip();});
        Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){Refresh();e.Skip();});
        Bind(wxEVT_SIZE,[this](wxSizeEvent& e){Refresh();e.Skip();});
    }
    bool AcceptsFocus() const override {return bool(rangeChanged_);}
    bool AcceptsFocusFromKeyboard() const override {return AcceptsFocus();}
    void editMarkers(std::function<void()> begin,std::function<void(std::uint32_t,std::uint32_t)> changed,std::function<void(std::uint32_t)> loopChanged,std::function<void()> play) {
        editBegin_=std::move(begin);rangeChanged_=std::move(changed);loopChanged_=std::move(loopChanged);play_=std::move(play);
        SetMinSize(wxSize(-1,218));
    }
    wxSizer* navigation(wxWindow* parent) {
        auto* box=new wxBoxSizer(wxVERTICAL);
        scrollbar_=new wxScrollBar(parent,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxSB_HORIZONTAL);
        scrollbar_->SetName("Scorrimento della forma d'onda");box->Add(scrollbar_,0,wxEXPAND|wxBOTTOM,4);
        scrollbar_->Bind(wxEVT_SCROLL_THUMBTRACK,&WaveView::scroll,this);
        scrollbar_->Bind(wxEVT_SCROLL_THUMBRELEASE,&WaveView::scroll,this);
        scrollbar_->Bind(wxEVT_SCROLL_LINEUP,&WaveView::scroll,this);scrollbar_->Bind(wxEVT_SCROLL_LINEDOWN,&WaveView::scroll,this);
        scrollbar_->Bind(wxEVT_SCROLL_PAGEUP,&WaveView::scroll,this);scrollbar_->Bind(wxEVT_SCROLL_PAGEDOWN,&WaveView::scroll,this);
        scrollbar_->Bind(wxEVT_SCROLL_TOP,&WaveView::scroll,this);scrollbar_->Bind(wxEVT_SCROLL_BOTTOM,&WaveView::scroll,this);
        auto* row=new wxBoxSizer(wxHORIZONTAL);
        auto button=[&](const wxString& title,const wxString& help,auto action) {
            auto* b=new wxButton(parent,wxID_ANY,title,wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);
            b->SetToolTip(help);b->Bind(wxEVT_BUTTON,[this,action](wxCommandEvent&){action();SetFocus();});row->Add(b,0,wxRIGHT,5);return b;
        };
        zoomOut_=button(wxString::FromUTF8("−"),"Riduci zoom (-)",[this]{zoom(.5);});
        zoomIn_=button("+","Aumenta zoom (+)",[this]{zoom(2);});
        zoomText_=new wxStaticText(parent,wxID_ANY,"1x",wxDefaultPosition,wxDefaultSize,wxST_NO_AUTORESIZE);
        zoomText_->SetName("Ingrandimento della forma d'onda");
        zoomText_->SetMinSize(FromDIP(wxSize(65,-1)));row->Add(zoomText_,0,wxALIGN_CENTER_VERTICAL);row->AddStretchSpacer();
        fit_=button("Tutto","Mostra tutto il campione (Home o 0)",[this]{view_.fit();navigationChanged();});
        box->Add(row,0,wxEXPAND|wxBOTTOM,4);
        selectionText_=new wxStaticText(parent,wxID_ANY,"",wxDefaultPosition,wxDefaultSize,wxST_ELLIPSIZE_END);
        selectionText_->SetName("Durata della selezione");
        selectionText_->SetMinSize(wxSize(0,-1));selectionText_->SetFont(selectionText_->GetFont().Smaller());
        box->Add(selectionText_,0,wxEXPAND);navigationChanged();return box;
    }
    void sliceRegions(std::vector<esx::SampleSlice> regions,int selected,std::function<void(std::uint32_t)> clicked) {
        regions_=std::move(regions);selectedRegion_=selected;regionClick_=std::move(clicked);
        if(selected>=0 && std::size_t(selected)<regions_.size()) {
            const auto& region=regions_[selected];start_=region.start;end_=region.start+region.length-1;loop_.reset();
            regionLow_=selected>0?regions_[selected-1].start+regions_[selected-1].length:0;
            regionHigh_=std::size_t(selected+1)<regions_.size()?regions_[selected+1].start-1:frames_-1;
            if(selectedMarker_==3) selectedMarker_=1;
        }
        navigationChanged();
    }
    void set(const esx::Document& doc,const esx::Sample& s,bool markersOnly=false) {
        cancelInteraction();if(HasCapture()) ReleaseMouse();
        const bool same=document_==&doc && sampleNumber_==s.number;
        const bool reuse=markersOnly && same && frames_==s.frames && peaks_.channels()==s.channels;
        regions_.clear();regionClick_={};selectedRegion_=-1;document_=&doc;sampleNumber_=s.number;frames_=s.frames;start_=s.start;end_=s.end;loop_=s.loop;seconds_=s.seconds();position_=0;
        view_.reset(frames_,same);if(!same) selectedMarker_=1;
        if(!reuse) peaks_.assign(s.channels,s.frames,[&](std::size_t frame,int ch){return doc.amplitude(s,frame,ch);});
        navigationChanged();
    }
    void set(const esx::WavAudio& audio) {
        cancelInteraction();regions_.clear();regionClick_={};selectedRegion_=-1;document_=nullptr;sampleNumber_=-1;frames_=static_cast<std::uint32_t>(audio.frames());
        seconds_=double(audio.frames())/audio.rate;position_=0;view_.reset(frames_);
        peaks_.assign(audio.channels,audio.frames(),[&](std::size_t frame,int ch){return audio.pcm[frame*audio.channels+ch];});
        navigationChanged();
    }
    void clear() {
        cancelInteraction();if(HasCapture()) ReleaseMouse();peaks_.clear();document_=nullptr;sampleNumber_=-1;
        regions_.clear();regionClick_={};selectedRegion_=-1;frames_=0;loop_.reset();seconds_=0;position_=0;view_.reset(0);navigationChanged();
    }
    void position(double value) {position_=value;Refresh();}
    void playbackHint(bool playing) {
        SetToolTip(wxString::FromUTF8(playing?
            "Clic: ferma. Il loop attivo si ripete fino allo stop. Cmd/Ctrl+rotella: zoom; rotella o trascinamento sull'onda: scorri. Lo zoom non cambia il tratto riprodotto.":
            "Clic: ascolta/ferma. Cmd/Ctrl+rotella: zoom sul puntatore; rotella o trascinamento sull'onda: scorri. Marker: frecce sinistra/destra ±1 frame, Maiusc ±10; su/giù cambia marker. Home: tutto. Inizio loop su Fine = Off; solo mono."));
    }
private:
    static wxString decimal(double value,int digits=3) {auto s=wxString::Format(wxS("%.*f"),digits,value);s.Replace(".",",");return s;}
    bool rangeEditable() const {return rangeChanged_ && (!regionClick_ || selectedRegion_>=0);}
    int markerBand() const {return rangeEditable()?(regionClick_?44:66):0;}
    int plotWidth() const {return std::max(1,GetClientSize().x-24);}
    double fractionX(int x) const {return double(x-12)/plotWidth();}
    int frameX(double frame) const {return 12+int(std::lround(std::clamp(view_.fraction(frame),0.,1.)*plotWidth()));}
    double rate() const {return seconds_>0?frames_/seconds_:1.;}
    std::uint32_t markerFrame(int marker) const {
        if(marker==1) return start_;
        if(marker==2 || !loop_ || *loop_>=end_) return end_;
        return *loop_;
    }
    wxString markerText(int marker) const {
        wxString value;
        if(marker==3) {
            if(!loop_) return wxString::FromUTF8("Inizio loop —");
            value=*loop_>=end_?"Inizio loop Off":"Inizio loop "+wxString::Format(wxS("%u"),*loop_);
        } else value=(marker==1?"Inizio ":"Fine ")+wxString::Format(wxS("%u"),markerFrame(marker));
        if(markerFrame(marker)<view_.first()) value=wxString::FromUTF8("‹ ")+value;
        if(markerFrame(marker)>view_.last()) value+=wxString::FromUTF8(" ›");
        return value;
    }
    wxRect markerRect(int marker) const {
        int width=std::min(GetClientSize().x,GetTextExtent(markerText(marker)).x+16);
        int x=std::clamp((marker==3 && !loop_?12:frameX(markerFrame(marker)))-width/2,0,std::max(0,GetClientSize().x-width));
        return wxRect(x,(marker-1)*22,width,20);
    }
    void navigationChanged() {
        if(scrollbar_) {
            constexpr int range=1000000;
            const int thumb=view_.extent()>0?std::clamp(int(std::lround(range*view_.span()/view_.extent())),1,range):range;
            const double travel=view_.extent()-view_.span();
            const int pos=travel>0?int(std::lround(view_.first()/travel*(range-thumb))):0;
            scrollbar_->SetScrollbar(pos,thumb,range,std::max(1,thumb*4/5));scrollbar_->Enable(frames_>1 && !view_.full());
            zoomIn_->Enable(frames_>1 && view_.span()>1);zoomOut_->Enable(frames_>1 && !view_.full());fit_->Enable(frames_>1 && !view_.full());
            zoomText_->SetLabel(decimal(view_.zoomFactor(),view_.zoomFactor()<10?1:0)+"x");
            wxString selection=frames_ && start_<=end_ && end_<frames_?
                wxString::Format(wxS("Selezione: %u frame"),end_-start_+1)+wxString::FromUTF8(" · ")+decimal((end_-start_+1)/rate(),6)+" s":wxString::FromUTF8("Selezione: —");
            selectionText_->SetLabel(selection);selectionText_->SetToolTip(selection);
        }
        Refresh();
    }
    void zoom(double factor,double anchor=-1) {
        if(!frames_ || dragMarker_ || bodyPressed_) return;
        if(anchor<0) anchor=view_.contains(markerFrame(selectedMarker_))?view_.fraction(markerFrame(selectedMarker_)):.5;
        view_.zoom(factor,anchor);navigationChanged();
    }
    void scroll(wxScrollEvent& event) {
        if(dragMarker_ || bodyPressed_) return;
        const auto type=event.GetEventType();
        if(type==wxEVT_SCROLL_LINEUP) view_.pan(-view_.span()*.1);
        else if(type==wxEVT_SCROLL_LINEDOWN) view_.pan(view_.span()*.1);
        else if(type==wxEVT_SCROLL_PAGEUP) view_.pan(-view_.span()*.8);
        else if(type==wxEVT_SCROLL_PAGEDOWN) view_.pan(view_.span()*.8);
        else {
            const int travel=scrollbar_->GetRange()-scrollbar_->GetThumbSize();
            const double fraction=type==wxEVT_SCROLL_TOP?0.:type==wxEVT_SCROLL_BOTTOM?1.:travel>0?double(event.GetPosition())/travel:0.;
            view_.pan(fraction*(view_.extent()-view_.span())-view_.first());
        }
        navigationChanged();
    }
    void wheel(wxMouseEvent& event) {
        if(!rangeChanged_ || !frames_) {event.Skip();return;}
        if(dragMarker_ || bodyPressed_) return;
        const double steps=double(event.GetWheelRotation())/std::max(1,event.GetWheelDelta());
        if(event.CmdDown() || event.ControlDown()) zoom(std::pow(2.,std::clamp(steps,-4.,4.)*.5),fractionX(event.GetX()));
        else {view_.pan(-steps*view_.span()*.12);navigationChanged();}
    }
    void cancelInteraction() {
        if(dragMarker_) {start_=originalStart_;end_=originalEnd_;loop_=originalLoop_;}
        if(bodyPressed_ && bodyMoved_) view_=panOrigin_;
        dragMarker_=0;bodyPressed_=false;bodyMoved_=false;panOnly_=false;Refresh();
    }
    void snapshotMarkers() {originalStart_=start_;originalEnd_=end_;originalLoop_=loop_;}
    void applyMarker(int marker,std::uint32_t value) {
        if(marker==1) start_=std::clamp(value,regionClick_?regionLow_:0,end_);
        else if(marker==2) end_=std::clamp(value,start_,regionClick_?regionHigh_:frames_-1);
        else loop_=std::clamp(value,start_,end_);
        if(marker!=3 && originalLoop_) loop_=*originalLoop_<originalEnd_?std::clamp(*originalLoop_,start_,end_):end_;
    }
    void commitMarker(int marker) {
        if(marker==3) {if(loop_!=originalLoop_ && loop_ && loopChanged_) loopChanged_(*loop_);}
        else if((start_!=originalStart_ || end_!=originalEnd_) && rangeChanged_) rangeChanged_(start_,end_);
        navigationChanged();
    }
    void dragTo(int x) {
        const double fraction=fractionX(x);
        if(fraction<0 || fraction>1) view_.pan((fraction<0?fraction:fraction-1)*view_.span()*.25);
        applyMarker(dragMarker_,view_.roundedFrame(fraction-dragOffset_));navigationChanged();
    }
    void mouseDown(wxMouseEvent& event) {
        if(!frames_ || !rangeChanged_ || HasCapture()) {event.Skip();return;}
        SetFocus();
        if(event.LeftDown() && event.GetY()<markerBand()) {
            int marker=0;
            for(int m:{1,2,3}) if((m!=3 || (loop_ && loopChanged_)) && markerRect(m).Contains(event.GetPosition())) {marker=m;break;}
            if(!marker) return;
            selectedMarker_=marker;
            if(!view_.contains(markerFrame(marker))) {view_.reveal(markerFrame(marker));navigationChanged();return;}
            if(editBegin_) editBegin_();
            snapshotMarkers();end_=std::min(end_,frames_-1);start_=std::min(start_,end_);dragMarker_=marker;
            dragOffset_=fractionX(event.GetX())-view_.fraction(markerFrame(marker));CaptureMouse();Refresh();return;
        }
        if(event.GetY()>=markerBand()) {
            bodyPressed_=true;bodyMoved_=false;panOnly_=event.MiddleDown();pressX_=event.GetX();pressY_=event.GetY();panOrigin_=view_;CaptureMouse();
        }
    }
    void motion(wxMouseEvent& event) {
        if(dragMarker_) {dragTo(event.GetX());return;}
        if(bodyPressed_) {
            if(std::abs(event.GetX()-pressX_)>3 || std::abs(event.GetY()-pressY_)>3) bodyMoved_=true;
            if(bodyMoved_) {view_=panOrigin_;view_.pan(double(pressX_-event.GetX())/plotWidth()*view_.span());navigationChanged();}
        } else event.Skip();
    }
    void mouseUp(wxMouseEvent& event) {
        if(dragMarker_) {
            dragTo(event.GetX());const int marker=dragMarker_;dragMarker_=0;if(HasCapture()) ReleaseMouse();commitMarker(marker);return;
        }
        bodyMoved_=bodyMoved_ || std::abs(event.GetX()-pressX_)>3 || std::abs(event.GetY()-pressY_)>3;
        const bool play=bodyPressed_ && !bodyMoved_ && !panOnly_ && event.LeftUp() && GetClientRect().Contains(event.GetPosition()) && event.GetY()>=markerBand();
        bodyPressed_=false;bodyMoved_=false;panOnly_=false;if(HasCapture()) ReleaseMouse();
        // Region selection may replace regionClick_ while refreshing this view.
        const auto clicked=regionClick_;
        if(play && clicked) clicked(view_.roundedFrame(fractionX(event.GetX())));else if(play && play_) play_();
    }
    void keyDown(wxKeyEvent& event) {
        const int key=event.GetKeyCode();
        if(key==WXK_ESCAPE && (dragMarker_ || bodyPressed_)) {cancelInteraction();if(HasCapture()) ReleaseMouse();navigationChanged();return;}
        if(!frames_ || !rangeChanged_ || dragMarker_ || bodyPressed_) {event.Skip();return;}
        if(key=='+' || key=='=' || key==WXK_ADD || key==WXK_NUMPAD_ADD) {zoom(2);return;}
        if(key=='-' || key==WXK_SUBTRACT || key==WXK_NUMPAD_SUBTRACT) {zoom(.5);return;}
        if(key==WXK_HOME || key=='0' || key==WXK_NUMPAD0) {view_.fit();navigationChanged();return;}
        if(key==WXK_PAGEUP || key==WXK_PAGEDOWN) {view_.pan(view_.span()*(key==WXK_PAGEUP?-.8:.8));navigationChanged();return;}
        if(key==WXK_SPACE) {if(play_) play_();return;}
        if(!rangeEditable()) {event.Skip();return;}
        if(key==WXK_UP || key==WXK_DOWN) {
            const int count=loop_?3:2;selectedMarker_=(selectedMarker_-1+(key==WXK_UP?count-1:1))%count+1;
            view_.reveal(markerFrame(selectedMarker_));navigationChanged();return;
        }
        if(key==WXK_LEFT || key==WXK_RIGHT) {
            if(selectedMarker_==3 && (!loop_ || !loopChanged_)) return;
            const auto low=selectedMarker_==1?(regionClick_?regionLow_:0):start_,high=selectedMarker_==2?(regionClick_?regionHigh_:frames_-1):std::min(end_,frames_-1);
            const auto value=esx::shiftedFrame(markerFrame(selectedMarker_),(key==WXK_LEFT?-1:1)*(event.ShiftDown()?10:1),std::min(low,high),high);
            if(value==markerFrame(selectedMarker_)) {view_.reveal(value);navigationChanged();return;}
            if(editBegin_) editBegin_();snapshotMarkers();end_=std::min(end_,frames_-1);start_=std::min(start_,end_);
            const int marker=selectedMarker_;applyMarker(marker,value);view_.reveal(value);commitMarker(marker);return;
        }
        event.Skip();
    }
    void paint(wxPaintEvent&) {
        wxAutoBufferedPaintDC dc(this);dc.SetBackground(wxBrush(wxColour(28,34,39)));dc.Clear();
        const int w=GetClientSize().x,h=GetClientSize().y,top=markerBand(),bottom=h-24,width=plotWidth();
        if(w<25 || bottom<=top) return;
        dc.SetPen(wxPen(wxColour(49,57,64)));for(int i=1;i<8;++i) dc.DrawLine(12+width*i/8,top,12+width*i/8,bottom);
        const int lanes=std::max(1,peaks_.channels()),laneHeight=(bottom-top)/lanes;
        dc.SetClippingRegion(12,top,width+1,bottom-top);
        for(std::size_t i=0;i<regions_.size();++i) {
            auto region=regions_[i];
            if(int(i)==selectedRegion_) {region.start=start_;region.length=end_-start_+1;}
            if(!region.length || region.start>view_.last() || double(region.start)+region.length<view_.first()) continue;
            const int a=frameX(region.start),z=frameX(double(region.start)+region.length-1);
            dc.SetPen(wxPen(wxColour(85,109,120)));dc.SetBrush(wxBrush(int(i)==selectedRegion_?wxColour(44,82,85):(i%2?wxColour(35,45,54):wxColour(39,51,60))));
            dc.DrawRectangle(a,top,std::max(1,z-a+1),bottom-top);
            dc.SetTextForeground(wxColour(215,225,230));dc.SetFont(GetFont().Smaller());
            if(z-a>16) dc.DrawText(wxString::Format(wxS("%zu"),i+1),a+3,top+2);
        }
        for(int ch=0;ch<lanes;++ch) {
            const int mid=top+ch*laneHeight+laneHeight/2;const double height=(laneHeight-12)*.48;
            dc.SetPen(wxPen(wxColour(63,73,81)));dc.DrawLine(12,mid,w-12,mid);
            if(!peaks_.frames()) continue;
            dc.SetPen(wxPen(wxColour(109,199,186)));dc.SetBrush(wxBrush(wxColour(109,199,186)));
            if(view_.span()<=width/3.) {
                wxPoint previous;bool havePrevious=false;
                const auto a=static_cast<std::uint32_t>(std::floor(view_.first())),z=static_cast<std::uint32_t>(std::ceil(view_.last()));
                for(auto frame=a;frame<=z && frame<frames_;++frame) {
                    const auto peak=peaks_.query(ch,frame,frame);
                    wxPoint point(12+int(std::lround(view_.fraction(frame)*width)),mid-int(peak.high/32768.*height));
                    if(havePrevious) dc.DrawLine(previous,point);
                    if(view_.span()==0 || width/std::max(1.,view_.span())>=5) dc.DrawCircle(point,2);
                    previous=point;havePrevious=true;
                }
            } else for(int x=0;x<=width;++x) {
                const auto a=static_cast<std::size_t>(std::floor(view_.frame(double(x)/width)));
                const auto z=static_cast<std::size_t>(std::max(double(a),std::ceil(view_.frame(double(x+1)/width))-1));
                const auto peak=peaks_.query(ch,a,z);
                dc.DrawLine(12+x,mid-int(std::max<int>(0,peak.high)/32768.*height),12+x,mid-int(std::min<int>(0,peak.low)/32768.*height)+1);
            }
        }
        if(rangeEditable() && frames_ && !regionClick_) {
            const int a=frameX(start_),z=frameX(end_);dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(wxColour(18,23,27),wxBRUSHSTYLE_BDIAGONAL_HATCH));
            dc.DrawRectangle(12,top,a-12,bottom-top);dc.DrawRectangle(z+1,top,std::max(0,w-12-z),bottom-top);
        }
        if(position_>0 && view_.contains(position_*std::max<std::uint32_t>(1,frames_-1))) {
            const int x=frameX(position_*std::max<std::uint32_t>(1,frames_-1));dc.SetPen(*wxWHITE_PEN);dc.DrawLine(x,top,x,bottom);
        }
        dc.DestroyClippingRegion();
        if(rangeEditable() && frames_) for(int marker:{1,2,3}) {
            if(marker==3 && regionClick_) continue;
            const auto color=marker==1?wxColour(109,199,186):marker==2?wxColour(240,185,100):loop_?wxColour(183,160,240):wxColour(120,126,133);
            const int x=frameX(markerFrame(marker));const auto rect=markerRect(marker);
            dc.SetPen(wxPen(color,1,marker==3 && loop_ && *loop_>=end_?wxPENSTYLE_SHORT_DASH:wxPENSTYLE_SOLID));
            if((marker!=3 || loop_) && view_.contains(markerFrame(marker))) dc.DrawLine(x,rect.GetBottom(),x,bottom);
            dc.SetPen(wxPen(HasFocus() && selectedMarker_==marker?*wxWHITE:color,HasFocus() && selectedMarker_==marker?2:1));
            dc.SetBrush(wxBrush(color));dc.DrawRoundedRectangle(rect,3);dc.SetTextForeground(wxColour(18,23,27));dc.SetFont(GetFont().Smaller());
            dc.DrawText(markerText(marker),rect.x+8,rect.y+2);
        }
        dc.SetTextForeground(wxColour(163,177,187));dc.SetFont(GetFont().Smaller());
        const int digits=view_.span()<32?6:3;
        dc.DrawText((peaks_.channels()==2?wxString::FromUTF8("L/R · "):wxString{})+decimal(view_.first()/rate(),digits)+" s",12,h-20);
        const auto end=decimal(frames_?std::min(seconds_,(view_.last()+1)/rate()):0,digits)+" s";const auto ts=dc.GetTextExtent(end);dc.DrawText(end,w-ts.x-12,h-20);
    }
};
