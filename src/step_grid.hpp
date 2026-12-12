#pragma once
#include "esx.hpp"
#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <wx/scrolwin.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>

// Step sequencer grid for one pattern: 16 rows (14 sample parts, Audio In,
// Accent) by the 16 steps of the selected page. Pages are the ESX-1 bars:
// 8 pages of 16 steps; pages past Length and steps past Last step are masked
// on the instrument, shown dimmed here and not editable. A click toggles a
// step; dragging along the same row paints the same value; the whole gesture
// is committed as one edit when the mouse is released.
class StepGrid final : public wxScrolledCanvas {
public:
    // Returns true when the edit was applied (or was a no-op).
    using EditHandler=std::function<bool(int row,const esx::PatternSteps& steps,const std::string& message)>;
private:
    const esx::Document* doc_=nullptr;
    std::optional<int> pattern_;
    int page_=0,focusRow_=0,focusStep_=0,hoverRow_=-1,hoverStep_=-1;
    int dragRow_=-1;bool dragValue_=false;esx::PatternSteps dragSteps_;
    EditHandler edit_;
    bool transparent_=false;
    // Layout in DIP, scaled with FromDIP.
    int labelWidth() const {return FromDIP(86);}
    int stripHeight() const {return FromDIP(26);}
    int headerHeight() const {return FromDIP(18);}
    int rowHeight() const {return FromDIP(19);}
    int accentGap() const {return FromDIP(6);}
    int minCell() const {return FromDIP(14);}
    int cellWidth() const {
        const int available=GetClientSize().x-labelWidth()-FromDIP(4);
        return std::clamp(available/esx::patternStepsPerPage,minCell(),FromDIP(34));
    }
    int gridTop() const {return stripHeight()+headerHeight();}
    int rowTop(int row) const {return gridTop()+row*rowHeight()+(row==15?accentGap():0);}
    int contentHeight() const {return rowTop(15)+rowHeight()+FromDIP(2);}
    int length() const {return valid()?doc_->patternParameter(std::size_t(*pattern_),esx::PatternParameter::Length):8;}
    int lastStep() const {return valid()?doc_->patternParameter(std::size_t(*pattern_),esx::PatternParameter::LastStep):16;}
    bool triplet() const {return valid() && doc_->patternParameter(std::size_t(*pattern_),esx::PatternParameter::Beat)>=2;}
    bool valid() const {return doc_ && pattern_ && *pattern_>=0 && std::size_t(*pattern_)<doc_->patterns().size();}
    bool masked(int page,int step) const {return page>=length() || step>=lastStep();}
    bool editable(int row,int step) const {return valid() && esx::patternStepRowEditable(row) && !masked(page_,step);}
    esx::PatternSteps steps(int row) const {
        if(dragRow_==row) return dragSteps_;
        return valid()?doc_->patternSteps(std::size_t(*pattern_),row):esx::PatternSteps{};
    }
    bool muted(int row) const {
        return valid() && row<esx::patternStatusParts && doc_->patternPartFlag(std::size_t(*pattern_),esx::PatternPartFlag::Mute,row);
    }
    static wxColour blend(const wxColour& a,const wxColour& b,double t) {
        auto mix=[t](int x,int y){return static_cast<unsigned char>(std::lround(x+(y-x)*t));};
        return wxColour(mix(a.Red(),b.Red()),mix(a.Green(),b.Green()),mix(a.Blue(),b.Blue()));
    }
    // Hit testing in unscrolled coordinates. Page strip returns row -2.
    struct Hit {int row=-1,step=-1,page=-1;};
    Hit hit(wxPoint p) const {
        p=CalcUnscrolledPosition(p);Hit h;const int cw=cellWidth(),left=labelWidth();
        if(p.y<stripHeight()) {
            const int box=pageBoxWidth(),x0=left;
            if(p.x>=x0 && p.x<x0+box*8) {h.row=-2;h.page=(p.x-x0)/box;}
            return h;
        }
        if(p.x>=left && p.x<left+cw*esx::patternStepsPerPage) h.step=(p.x-left)/cw;
        for(int row=0;row<esx::patternStepRows;++row) if(p.y>=rowTop(row) && p.y<rowTop(row)+rowHeight()) h.row=row;
        return h;
    }
    int pageBoxWidth() const {return std::max(FromDIP(22),cellWidth()*esx::patternStepsPerPage/8);}
    std::string describe(int row,int count,bool on) const {
        const auto name=esx::patternStepRowName(row);
        if(count==1) return name+": step "+std::to_string(page_*esx::patternStepsPerPage+focusStep_+1)+(on?" attivato.":" disattivato.");
        return name+": "+std::to_string(count)+(on?" step attivati.":" step disattivati.");
    }
    void apply(int row,const esx::PatternSteps& next,const std::string& message) {
        if(!valid() || !edit_) return;
        if(next==doc_->patternSteps(std::size_t(*pattern_),row)) return;
        edit_(row,next,message);Refresh();
    }
    void updateTip(const Hit& h) {
        if(h.row==hoverRow_ && h.step==hoverStep_) return;
        hoverRow_=h.row;hoverStep_=h.step;
        if(!valid()) {UnsetToolTip();return;}
        if(h.row==-2) {SetToolTip(wxString::Format(wxS("Battuta %d%s"),h.page+1,h.page>=length()?wxString::FromUTF8(": oltre la Lunghezza, mascherata sulla ESX-1"):wxString()));return;}
        if(h.row<0 || h.step<0) {
            SetToolTip(h.row>=0?wxString::FromUTF8(esx::patternStepRowName(h.row)):wxString::FromUTF8("Clic: attiva o disattiva uno step. Trascina lungo una riga per ripetere. Frecce e Spazio da tastiera; tasto destro per svuotare o ripetere una battuta."));
            return;
        }
        wxString tip=wxString::FromUTF8(esx::patternStepRowName(h.row))+wxString::Format(wxS(" · battuta %d · step %d"),page_+1,h.step+1);
        if(!esx::patternStepRowEditable(h.row)) tip+=wxString::FromUTF8("\nNote della Keyboard: si modificheranno con l'editor delle note.");
        else if(page_>=length()) tip+=wxString::FromUTF8("\nOltre la Lunghezza del pattern: mascherato sulla ESX-1, conservato nel file.");
        else if(h.step>=lastStep()) tip+=wxString::FromUTF8("\nOltre il Last step: mascherato sulla ESX-1, conservato nel file.");
        if(h.row==15) tip+=wxString::FromUTF8("\nAccent: step attivo = colpo forte.");
        SetToolTip(tip);
    }
    // On macOS controls report a transparent background: use the first opaque
    // ancestor colour so blended cell colours match what is on screen.
    wxColour opaqueBackground() const {
        for(const wxWindow* w=this;w;w=w->GetParent()) {const auto c=w->GetBackgroundColour();if(c.IsOk() && c.Alpha()==wxALPHA_OPAQUE) return c;}
        return wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
    }
    void onPaint(wxPaintEvent&) {
        // Transparent windows (macOS, GTK) draw over the native container and use
        // translucent colours; elsewhere colours are blended over an opaque fill.
        std::unique_ptr<wxDC> owned;
        if(transparent_) owned=std::make_unique<wxPaintDC>(this);else owned=std::make_unique<wxAutoBufferedPaintDC>(this);
        wxDC& dc=*owned;DoPrepareDC(dc);
        const auto bg=opaqueBackground(),fg=wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT),highlight=wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT);
        const auto gray=wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT),accentColour=wxColour(232,140,48);
        const bool dark=wxSystemSettings::GetAppearance().IsDark();
        auto shade=[&](const wxColour& c,double opacity){
            return transparent_?wxColour(c.Red(),c.Green(),c.Blue(),static_cast<unsigned char>(std::lround(255*opacity))):blend(bg,c,opacity);
        };
        const double offOpacity=dark?0.14:0.09,groupOpacity=dark?0.22:0.15;
        if(!transparent_) {dc.SetBackground(wxBrush(bg));dc.Clear();}
        const int cw=cellWidth(),left=labelWidth(),rh=rowHeight(),pad=FromDIP(2);
        auto font=GetFont();dc.SetFont(font);
        // Page strip.
        dc.SetTextForeground(gray);
        const int box=pageBoxWidth();
        dc.DrawText("Battuta",0,(stripHeight()-dc.GetCharHeight())/2-FromDIP(2));
        for(int p=0;p<8;++p) {
            wxRect r(left+p*box+pad,pad,box-2*pad,stripHeight()-3*pad);
            const bool current=p==page_,beyond=p>=length();
            dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(current?highlight:shade(fg,beyond?offOpacity*0.5:offOpacity)));
            dc.DrawRoundedRectangle(r,FromDIP(4));
            dc.SetTextForeground(current?wxColour(*wxWHITE):beyond?gray:fg);
            const auto label=wxString::Format(wxS("%d"),p+1);const auto size=dc.GetTextExtent(label);
            dc.DrawText(label,r.x+(r.width-size.x)/2,r.y+(r.height-size.y)/2);
        }
        if(!valid()) {dc.SetTextForeground(gray);dc.DrawText("Nessun pattern selezionato",left,gridTop()+FromDIP(8));return;}
        // Step numbers; beat groups of 4 steps (3 in triplets).
        const int group=triplet()?3:4;
        auto small=font;small.SetPointSize(std::max(7,font.GetPointSize()-2));dc.SetFont(small);
        for(int s=0;s<esx::patternStepsPerPage;++s) {
            const auto label=wxString::Format(wxS("%d"),s+1);const auto size=dc.GetTextExtent(label);
            dc.SetTextForeground(masked(page_,s)?shade(gray,0.5):gray);
            dc.DrawText(label,left+s*cw+(cw-size.x)/2,stripHeight()+(headerHeight()-size.y)/2);
        }
        dc.SetFont(font);
        for(int row=0;row<esx::patternStepRows;++row) {
            const int y=rowTop(row);const bool keyboard=!esx::patternStepRowEditable(row),mute=muted(row);
            auto rowFont=font;if(keyboard) rowFont=rowFont.Italic();dc.SetFont(rowFont);
            dc.SetTextForeground(keyboard || mute?gray:fg);
            auto name=wxString::FromUTF8(esx::patternStepRowName(row));if(mute) name+=" (M)";
            dc.DrawText(name,FromDIP(2),y+(rh-dc.GetCharHeight())/2);
            const auto bits=steps(row);
            for(int s=0;s<esx::patternStepsPerPage;++s) {
                const bool on=bits[page_*esx::patternStepsPerPage+s],hidden=masked(page_,s);
                const wxColour base=on?(row==15?accentColour:highlight):fg;
                double opacity=on?(keyboard?0.55:1.0):((s/group)%2?groupOpacity:offOpacity);
                if(hidden) opacity*=on?0.45:0.6;
                const auto fill=shade(base,opacity);
                dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(fill));
                const wxRect r(left+s*cw+pad,y+pad,cw-2*pad,rh-2*pad);
                dc.DrawRoundedRectangle(r,FromDIP(3));
                if(HasFocus() && row==focusRow_ && s==focusStep_) {
                    dc.SetBrush(*wxTRANSPARENT_BRUSH);dc.SetPen(wxPen(fg,FromDIP(2)));dc.DrawRoundedRectangle(wxRect(r).Inflate(FromDIP(1)),FromDIP(3));
                }
            }
        }
    }
    void onDown(wxMouseEvent& e) {
        SetFocus();const auto h=hit(e.GetPosition());
        if(h.row==-2) {setPage(h.page);return;}
        if(h.row<0 || h.step<0) return;
        focusRow_=h.row;focusStep_=h.step;
        if(!editable(h.row,h.step)) {Refresh();return;}
        dragRow_=h.row;dragSteps_=doc_->patternSteps(std::size_t(*pattern_),h.row);
        const int index=page_*esx::patternStepsPerPage+h.step;dragValue_=!dragSteps_[index];dragSteps_[index]=dragValue_;
        if(!HasCapture()) CaptureMouse();
        Refresh();
    }
    void onMove(wxMouseEvent& e) {
        const auto h=hit(e.GetPosition());updateTip(h);
        if(dragRow_<0 || !e.LeftIsDown()) return;
        const int cw=cellWidth();const int x=CalcUnscrolledPosition(e.GetPosition()).x-labelWidth();
        const int step=std::clamp(x/cw,0,esx::patternStepsPerPage-1);
        if(!masked(page_,step)) {const int index=page_*esx::patternStepsPerPage+step;if(dragSteps_[index]!=dragValue_) {dragSteps_[index]=dragValue_;focusStep_=step;Refresh();}}
    }
    void finishDrag(bool apply) {
        if(HasCapture()) ReleaseMouse();
        if(dragRow_<0) return;
        const int row=dragRow_;const auto next=dragSteps_;dragRow_=-1;
        if(apply && valid()) {
            const auto before=doc_->patternSteps(std::size_t(*pattern_),row);
            const int count=int((before^next).count());
            if(count>0) this->apply(row,next,describe(row,count,dragValue_));
        }
        Refresh();
    }
    void toggleFocused() {
        if(!editable(focusRow_,focusStep_)) {wxBell();return;}
        auto next=doc_->patternSteps(std::size_t(*pattern_),focusRow_);const int index=page_*esx::patternStepsPerPage+focusStep_;
        next.flip(index);apply(focusRow_,next,describe(focusRow_,1,next[index]));
    }
    void onKey(wxKeyEvent& e) {
        if(!valid()) {e.Skip();return;}
        switch(e.GetKeyCode()) {
        case WXK_LEFT: if(focusStep_>0) --focusStep_;else if(page_>0) {--page_;focusStep_=esx::patternStepsPerPage-1;}break;
        case WXK_RIGHT: if(focusStep_<esx::patternStepsPerPage-1) ++focusStep_;else if(page_<7) {++page_;focusStep_=0;}break;
        case WXK_UP: focusRow_=std::max(0,focusRow_-1);break;
        case WXK_DOWN: focusRow_=std::min(esx::patternStepRows-1,focusRow_+1);break;
        case WXK_PAGEUP: setPage(page_-1);return;
        case WXK_PAGEDOWN: setPage(page_+1);return;
        case WXK_HOME: focusStep_=0;break;
        case WXK_END: focusStep_=esx::patternStepsPerPage-1;break;
        case WXK_SPACE: case WXK_RETURN: case WXK_NUMPAD_ENTER: toggleFocused();return;
        default: e.Skip();return;
        }
        ensureVisible(focusRow_);Refresh();
    }
    void ensureVisible(int row) {
        int ppuX=0,ppuY=0;GetScrollPixelsPerUnit(&ppuX,&ppuY);if(ppuY<=0) return;
        const int top=CalcUnscrolledPosition(wxPoint(0,0)).y,height=GetClientSize().y;
        const int y=rowTop(row);
        if(y<top+gridTop()) Scroll(-1,std::max(0,y-gridTop())/ppuY);
        else if(y+rowHeight()>top+height) Scroll(-1,(y+rowHeight()-height+ppuY-1)/ppuY);
    }
    void onContext(wxContextMenuEvent& e) {
        auto pos=e.GetPosition();pos=pos==wxDefaultPosition?wxPoint(labelWidth(),rowTop(focusRow_)):ScreenToClient(pos);
        const auto h=hit(pos);const int row=h.row>=0?h.row:focusRow_;
        if(!valid() || !esx::patternStepRowEditable(row)) return;
        focusRow_=row;if(h.row>=0 && h.step>=0) focusStep_=h.step;Refresh();
        const auto name=esx::patternStepRowName(row);const auto current=doc_->patternSteps(std::size_t(*pattern_),row);
        const int base=page_*esx::patternStepsPerPage;
        wxMenu menu;
        const int clearPage=wxWindow::NewControlId(),clearAll=wxWindow::NewControlId(),repeat=wxWindow::NewControlId();
        menu.Append(clearPage,wxString::Format(wxS("Svuota %s nella battuta %d"),wxString::FromUTF8(name),page_+1));
        menu.Append(clearAll,wxString::Format(wxS("Svuota tutti gli step di %s"),wxString::FromUTF8(name)));
        menu.Append(repeat,wxString::Format(wxS("Ripeti la battuta %d di %s in tutte le battute"),page_+1,wxString::FromUTF8(name)));
        bool pageHasSteps=false;for(int s=0;s<esx::patternStepsPerPage;++s) pageHasSteps|=current[base+s];
        menu.Enable(clearPage,pageHasSteps);menu.Enable(clearAll,current.any());menu.Enable(repeat,length()>1 && page_<length());
        const int chosen=GetPopupMenuSelectionFromUser(menu,pos);
        auto next=current;
        if(chosen==clearPage) {for(int s=0;s<esx::patternStepsPerPage;++s) next[base+s]=false;apply(row,next,name+": battuta "+std::to_string(page_+1)+" svuotata.");}
        else if(chosen==clearAll) apply(row,esx::PatternSteps{},name+": tutti gli step svuotati.");
        else if(chosen==repeat) {
            for(int p=0;p<length();++p) for(int s=0;s<esx::patternStepsPerPage;++s) next[p*esx::patternStepsPerPage+s]=current[base+s];
            apply(row,next,name+": battuta "+std::to_string(page_+1)+" ripetuta in "+std::to_string(length())+" battute.");
        }
    }
    void updateVirtualSize() {
        SetVirtualSize(labelWidth()+minCell()*esx::patternStepsPerPage+FromDIP(4),contentHeight());
    }
public:
    explicit StepGrid(wxWindow* parent) {
        // The background style must be chosen before the native window exists.
        transparent_=IsTransparentBackgroundSupported();SetBackgroundStyle(transparent_?wxBG_STYLE_TRANSPARENT:wxBG_STYLE_PAINT);
        Create(parent,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxVSCROLL|wxHSCROLL|wxWANTS_CHARS|wxFULL_REPAINT_ON_RESIZE);
        SetName("Griglia step del pattern");
        SetScrollRate(FromDIP(10),FromDIP(10));updateVirtualSize();
        SetMinSize(wxSize(0,FromDIP(120)));
        Bind(wxEVT_PAINT,&StepGrid::onPaint,this);
        Bind(wxEVT_LEFT_DOWN,&StepGrid::onDown,this);
        Bind(wxEVT_LEFT_DCLICK,&StepGrid::onDown,this);
        Bind(wxEVT_MOTION,&StepGrid::onMove,this);
        Bind(wxEVT_LEFT_UP,[this](wxMouseEvent&){finishDrag(true);});
        Bind(wxEVT_MOUSE_CAPTURE_LOST,[this](wxMouseCaptureLostEvent&){finishDrag(false);});
        Bind(wxEVT_LEAVE_WINDOW,[this](wxMouseEvent&){hoverRow_=hoverStep_=-1;});
        Bind(wxEVT_KEY_DOWN,&StepGrid::onKey,this);
        Bind(wxEVT_CONTEXT_MENU,&StepGrid::onContext,this);
        Bind(wxEVT_SET_FOCUS,[this](wxFocusEvent& e){Refresh();e.Skip();});
        Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){Refresh();e.Skip();});
        Bind(wxEVT_SIZE,[this](wxSizeEvent& e){updateVirtualSize();Refresh();e.Skip();});
        Bind(wxEVT_SYS_COLOUR_CHANGED,[this](wxSysColourChangedEvent& e){Refresh();e.Skip();});
    }
    void onEdit(EditHandler handler) {edit_=std::move(handler);}
    void setPattern(const esx::Document* doc,std::optional<int> pattern) {
        if(dragRow_>=0) finishDrag(false);
        const bool changed=doc!=doc_ || pattern!=pattern_;
        doc_=doc;pattern_=pattern;
        if(changed) {page_=0;focusStep_=0;}
        hoverRow_=hoverStep_=-1;Refresh();
    }
    int page() const {return page_;}
    void setPage(int page) {
        if(page<0 || page>7 || page==page_) return;
        if(dragRow_>=0) finishDrag(false);
        page_=page;hoverRow_=hoverStep_=-1;Refresh();
    }
    int focusRow() const {return focusRow_;}
    int focusStep() const {return focusStep_;}
    void focusCell(int row,int step) {focusRow_=std::clamp(row,0,esx::patternStepRows-1);focusStep_=std::clamp(step,0,esx::patternStepsPerPage-1);Refresh();}
    // Test and accessibility entry points: same paths as mouse and keyboard.
    void toggleCell(int row,int step) {focusCell(row,step);toggleFocused();}
    void paintCells(int row,int fromStep,int toStep) {
        if(!valid() || !esx::patternStepRowEditable(row)) return;
        const int cw=cellWidth();const int y=rowTop(row)+rowHeight()/2;
        auto at=[&](int step){return CalcScrolledPosition(wxPoint(labelWidth()+step*cw+cw/2,y));};
        wxMouseEvent down(wxEVT_LEFT_DOWN);down.SetPosition(at(fromStep));down.m_leftDown=true;onDown(down);
        const int dir=toStep>=fromStep?1:-1;
        for(int s=fromStep;s!=toStep+dir;s+=dir) {wxMouseEvent move(wxEVT_MOTION);move.SetPosition(at(s));move.m_leftDown=true;onMove(move);}
        finishDrag(true);
    }
};
