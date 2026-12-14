#pragma once
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <cmath>
#include <memory>

// wxWidgets turns every wheel or trackpad event into one scroll per "line",
// and on macOS each scroll step moves every child window of the scrolled
// window one by one. A swipe over a panel with dozens of native controls
// therefore repositions hundreds of views per frame and scrolling stutters.
//
// coalesceWheel() scrolls once per wheel event, by the full distance, with
// sub-unit remainders carried over so slow trackpad motion is not lost.
inline void coalesceWheel(wxScrolledWindow* window) {
    auto remainder=std::make_shared<double>(0.);
    window->Bind(wxEVT_MOUSEWHEEL,[window,remainder](wxMouseEvent& e){
        if(e.GetWheelDelta()<=0 || e.IsPageScroll()) {e.Skip();return;}
        const bool vertical=e.GetWheelAxis()==wxMOUSE_WHEEL_VERTICAL;
        int ppuX=0,ppuY=0;window->GetScrollPixelsPerUnit(&ppuX,&ppuY);
        const int unit=vertical?ppuY:ppuX;
        if(unit<=0) {e.Skip();return;}
        // Same distance as wxWidgets' line scrolling (macOS: 1 point per
        // trackpad point; elsewhere 3 lines of 10 pixels per notch).
        const double pixels=double(e.GetWheelRotation())/e.GetWheelDelta()*e.GetLinesPerAction()*window->FromDIP(10);
        const double units=pixels/unit+*remainder;
        const int whole=int(std::trunc(units));*remainder=units-whole;
        if(whole==0) return;
        int x=0,y=0;window->GetViewStart(&x,&y);
        // Positive rotation scrolls up, or right for the horizontal axis.
        if(vertical) window->Scroll(-1,y-whole);else window->Scroll(x+whole,-1);
    });
}

// A vertically scrolling panel whose controls live in one content panel, so
// each scroll moves a single native view; wheel events are coalesced.
// Create the controls with content() as parent and give content() a sizer.
class ScrollPanel : public wxScrolledWindow {
    wxPanel* content_;
public:
    explicit ScrollPanel(wxWindow* parent,wxWindowID id=wxID_ANY)
        :wxScrolledWindow(parent,id,wxDefaultPosition,wxDefaultSize,wxVSCROLL) {
        content_=new wxPanel(this);
        auto* box=new wxBoxSizer(wxVERTICAL);box->Add(content_,1,wxEXPAND);SetSizer(box);
        SetScrollRate(0,1);
        coalesceWheel(this);
    }
    wxPanel* content() const {return content_;}
    // After the content changed size (controls shown, hidden or resized):
    // recompute the scrollable height and lay the content out again.
    void refit() {content_->InvalidateBestSize();FitInside();Layout();content_->Layout();}
};
