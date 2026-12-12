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

// Sequencer grid for one pattern: 16 rows (14 sample parts, Audio In, Accent).
// Each row starts with the four part status flags (Mute, Swing, Accent,
// output L/R or 3/4; none for the Accent row) followed by the 16 steps of the
// selected page. Pages are the ESX-1 bars: 8 pages of 16 steps; pages past
// Length and steps past Last step are masked on the instrument, shown dimmed
// here and not editable. A click toggles a step; dragging along the same row
// paints the same value; the whole gesture is committed as one edit when the
// mouse is released. Keyboard steps show their note and, with Audio In, a bar
// as long as the gate; Alt+arrows change the focused note and gate. The grid
// does not scroll itself: its parent does, and the row height is set by the
// parent so that native controls beside it line up.
class StepGrid final : public wxWindow {
public:
    // Returns true when the edit was applied (or was a no-op).
    using EditHandler=std::function<bool(int row,const esx::PatternSteps& steps,const std::string& message)>;
    using StatusHandler=std::function<bool(int row,esx::PatternPartFlag flag,bool on)>;
    using RowHandler=std::function<void(int row)>;
    using NotesHandler=std::function<bool(int row,const std::vector<esx::PatternStepEdit>& edits,const std::string& message)>;
    using CellHandler=std::function<void()>;
    static constexpr esx::PatternPartFlag statusFlags[4]={esx::PatternPartFlag::Mute,esx::PatternPartFlag::Swing,esx::PatternPartFlag::Accent,esx::PatternPartFlag::OutputLR};
private:
    const esx::Document* doc_=nullptr;
    std::optional<int> pattern_;
    int page_=0,focusRow_=0,focusStep_=0,hoverRow_=-1,hoverStep_=-1,hoverStatus_=-1;
    int dragRow_=-1;bool dragValue_=false;esx::PatternSteps dragSteps_;
    int rowHeight_=0;
    EditHandler edit_;StatusHandler status_;RowHandler rowClicked_;NotesHandler notes_;CellHandler cell_;
    bool transparent_=false;
    // Layout in DIP, scaled with FromDIP.
    int statusCell() const {return FromDIP(25);}
    int statusWidth() const {return 4*statusCell();}
    int stepsLeft() const {return statusWidth()+FromDIP(10);}
    int stripHeight() const {return FromDIP(26);}
    int headerHeight() const {return FromDIP(18);}
    int minCell() const {return FromDIP(14);}
    int cellWidth() const {
        const int available=GetClientSize().x-stepsLeft()-FromDIP(2);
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
    bool editable(int row,int step) const {return valid() && !masked(page_,step);}
    bool solo() const {return valid() && doc_->patternSoloMode(std::size_t(*pattern_));}
    bool statusEditable(int row,int column) const {return valid() && row<esx::patternStatusParts && !(column==0 && solo());}
    esx::PatternSteps steps(int row) const {
        if(dragRow_==row) return dragSteps_;
        return valid()?doc_->patternSteps(std::size_t(*pattern_),row):esx::PatternSteps{};
    }
    static wxColour blend(const wxColour& a,const wxColour& b,double t) {
        auto mix=[t](int x,int y){return static_cast<unsigned char>(std::lround(x+(y-x)*t));};
        return wxColour(mix(a.Red(),b.Red()),mix(a.Green(),b.Green()),mix(a.Blue(),b.Blue()));
    }
    // Page strip returns row -2; status cells set column 0..3.
    struct Hit {int row=-1,step=-1,page=-1,status=-1;};
    Hit hit(wxPoint p) const {
        Hit h;const int cw=cellWidth(),left=stepsLeft();
        if(p.y<stripHeight()) {
            const int box=pageBoxWidth();
            if(p.x>=left && p.x<left+box*8) {h.row=-2;h.page=(p.x-left)/box;}
            return h;
        }
        for(int row=0;row<esx::patternStepRows;++row) if(p.y>=rowTop(row) && p.y<rowTop(row)+rowHeight()) h.row=row;
        if(p.x>=0 && p.x<statusWidth() && h.row>=0 && h.row<esx::patternStatusParts) h.status=p.x/statusCell();
        if(p.x>=left && p.x<left+cw*esx::patternStepsPerPage) h.step=(p.x-left)/cw;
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
        edit_(row,next,message);Refresh();focusChanged();
    }
    void applyNotes(int row,const std::vector<esx::PatternStepEdit>& edits,const std::string& message) {
        if(!valid() || !notes_ || edits.empty()) return;
        notes_(row,edits,message);Refresh();focusChanged();
    }
    void focusChanged() {if(cell_) cell_();}
    int focusIndex() const {return page_*esx::patternStepsPerPage+focusStep_;}
    std::string stepName(int row,int index) const {return esx::patternStepRowName(row)+": step "+std::to_string(index+1);}
    // Moves the focused note by delta semitones; a note change switches the step on.
    void transposeFocused(int delta) {
        if(!editable(focusRow_,focusStep_) || !esx::patternRowHasNotes(focusRow_)) {wxBell();return;}
        const int index=focusIndex();const auto step=doc_->patternStep(std::size_t(*pattern_),focusRow_,index);
        const int note=step.note+delta;if(note<0 || note>127) {wxBell();return;}
        applyNotes(focusRow_,{{index,true,note,{}}},stepName(focusRow_,index)+", nota "+esx::patternNoteName(note)+".");
    }
    void gateFocused(int delta) {
        if(!editable(focusRow_,focusStep_) || !esx::patternRowHasGates(focusRow_)) {wxBell();return;}
        const int index=focusIndex();const auto step=doc_->patternStep(std::size_t(*pattern_),focusRow_,index);
        const int gate=step.gate+delta;if(gate<0 || gate>255) {wxBell();return;}
        applyNotes(focusRow_,{{index,{},{},gate}},stepName(focusRow_,index)+", gate "+esx::patternGateLabel(gate)+".");
    }
    // Transposition of a range of steps, including the pitch kept by off steps;
    // refused when any note would leave C-1..G9.
    std::vector<esx::PatternStepEdit> transposition(int row,int from,int to,int delta) const {
        std::vector<esx::PatternStepEdit> edits;
        for(int s=from;s<to;++s) {
            const int note=doc_->patternStep(std::size_t(*pattern_),row,s).note+delta;
            if(note<0 || note>127) return {};
            edits.push_back({s,{},note,{}});
        }
        return edits;
    }
    wxString statusTip(int row,int column) const {
        const auto name=wxString::FromUTF8(esx::patternStepRowName(row));
        const auto index=std::size_t(*pattern_);const auto flag=statusFlags[column];
        const bool on=doc_->patternPartFlag(index,flag,row);
        switch(column) {
        case 0:
            if(solo()) return name+wxString::FromUTF8(doc_->patternPartSoloed(index,row)?": in solo.":": non in solo.")+wxString::FromUTF8("\nPattern salvato in modalità Solo: il mute non è modificabile.");
            return name+(on?": in mute al caricamento del pattern.":": non in mute.")+wxString::FromUTF8("\nClic per cambiare.");
        case 1: return name+(on?": segue lo swing del pattern.":": senza swing.")+wxString::FromUTF8("\nClic per cambiare.");
        case 2: return name+(on?": risponde alla parte Accent.":": ignora la parte Accent.")+wxString::FromUTF8("\nClic per cambiare.");
        default: return name+(on?": uscita principale L/R.":": uscite individuali 3/4.")+wxString::FromUTF8("\nClic per cambiare.");
        }
    }
    void updateTip(const Hit& h) {
        if(h.row==hoverRow_ && h.step==hoverStep_ && h.status==hoverStatus_) return;
        hoverRow_=h.row;hoverStep_=h.step;hoverStatus_=h.status;
        if(!valid()) {UnsetToolTip();return;}
        if(h.row==-2) {SetToolTip(wxString::Format(wxS("Battuta %d%s"),h.page+1,h.page>=length()?wxString::FromUTF8(": oltre la Lunghezza, mascherata sulla ESX-1"):wxString()));return;}
        if(h.row>=0 && h.status>=0) {SetToolTip(statusTip(h.row,h.status));return;}
        if(h.row<0 || h.step<0) {
            SetToolTip(wxString::FromUTF8("Stato: Mute, Swing, Accent e uscita (L/R o 3/4) di ogni parte.\nStep: clic per attivare o disattivare, trascina lungo una riga per ripetere. Frecce e Spazio da tastiera; Alt+frecce cambiano nota e gate; tasto destro per svuotare, ripetere o trasporre."));
            return;
        }
        wxString tip=wxString::FromUTF8(esx::patternStepRowName(h.row))+wxString::Format(wxS(" · battuta %d · step %d"),page_+1,h.step+1);
        if(esx::patternRowHasGates(h.row)) {
            const auto step=doc_->patternStep(std::size_t(*pattern_),h.row,page_*esx::patternStepsPerPage+h.step);
            if(step.note>=0) tip+=wxString::FromUTF8(" · "+esx::patternNoteName(step.note)+(step.on?"":" (step spento)"));
            tip+=wxString::FromUTF8(" · gate "+esx::patternGateLabel(step.gate));
            tip+=wxString::FromUTF8("\nClic su uno step attivo per selezionarlo, di nuovo per spegnerlo.");
            tip+=wxString::FromUTF8(step.note>=0?"\nAlt+↑/↓: semitono, Alt+Maiusc+↑/↓: ottava, Alt+←/→: gate.":"\nAlt+←/→: gate.");
        }
        if(page_>=length()) tip+=wxString::FromUTF8("\nOltre la Lunghezza del pattern: mascherato sulla ESX-1, conservato nel file.");
        else if(h.step>=lastStep()) tip+=wxString::FromUTF8("\nOltre il Last step: mascherato sulla ESX-1, conservato nel file.");
        if(h.row==15) tip+=wxString::FromUTF8("\nAccent: step attivo = colpo forte.");
        SetToolTip(tip);
    }
    void onPaint(wxPaintEvent&) {
        // Transparent windows (macOS, GTK) draw over the native container and use
        // translucent colours; elsewhere colours are blended over an opaque fill.
        std::unique_ptr<wxDC> owned;
        if(transparent_) owned=std::make_unique<wxPaintDC>(this);else owned=std::make_unique<wxAutoBufferedPaintDC>(this);
        wxDC& dc=*owned;
        const auto bg=opaqueBackground(),fg=wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT),highlight=wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT);
        const auto gray=wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT),accentColour=wxColour(232,140,48);
        const bool dark=wxSystemSettings::GetAppearance().IsDark();
        auto shade=[&](const wxColour& c,double opacity){
            return transparent_?wxColour(c.Red(),c.Green(),c.Blue(),static_cast<unsigned char>(std::lround(255*opacity))):blend(bg,c,opacity);
        };
        const double offOpacity=dark?0.14:0.09,groupOpacity=dark?0.22:0.15;
        if(!transparent_) {dc.SetBackground(wxBrush(bg));dc.Clear();}
        const int cw=cellWidth(),left=stepsLeft(),rh=rowHeight(),pad=FromDIP(2),cellPad=std::max(pad,(rh-FromDIP(18))/2);
        auto font=GetFont();dc.SetFont(font);
        // Page strip.
        dc.SetTextForeground(gray);
        const int box=pageBoxWidth();
        dc.DrawText("Battuta",FromDIP(2),(stripHeight()-dc.GetCharHeight())/2-FromDIP(1));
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
        // Column headers: status flags, then step numbers with beat groups of 4 steps (3 in triplets).
        const int group=triplet()?3:4;const bool soloMode=solo();
        auto small=font;small.SetPointSize(std::max(7,font.GetPointSize()-2));dc.SetFont(small);
        auto centred=[&](const wxString& label,int x,int width,int y,int height){const auto size=dc.GetTextExtent(label);dc.DrawText(label,x+(width-size.x)/2,y+(height-size.y)/2);};
        dc.SetTextForeground(gray);
        static const char* heads[]={"M","Sw","Acc","Out"};
        for(int c=0;c<4;++c) centred(c==0 && soloMode?wxString("Solo"):wxString(heads[c]),c*statusCell(),statusCell(),stripHeight(),headerHeight());
        for(int s=0;s<esx::patternStepsPerPage;++s) {
            dc.SetTextForeground(masked(page_,s)?shade(gray,0.5):gray);
            centred(wxString::Format(wxS("%d"),s+1),left+s*cw,cw,stripHeight(),headerHeight());
        }
        const auto index=std::size_t(*pattern_);
        for(int row=0;row<esx::patternStepRows;++row) {
            const int y=rowTop(row);const bool notes=esx::patternRowHasNotes(row),gates=esx::patternRowHasGates(row);
            if(row<esx::patternStatusParts) for(int c=0;c<4;++c) {
                const auto flag=statusFlags[c];bool on=doc_->patternPartFlag(index,flag,row);
                wxColour colour=c==0?wxColour(214,76,76):c==1?highlight:c==2?accentColour:wxColour(58,158,148);
                wxString label=c==0?"M":c==1?"S":c==2?"A":"L/R";
                double opacity=on?1.0:offOpacity;
                if(c==3) {label=on?"L/R":"3/4";colour=on?fg:wxColour(58,158,148);opacity=on?offOpacity*1.6:1.0;on=!on;}
                if(c==0 && soloMode) {on=doc_->patternPartSoloed(index,row);colour=wxColour(214,178,52);label="S";opacity=on?0.8:offOpacity*0.6;}
                const wxRect r(c*statusCell()+pad,y+cellPad,statusCell()-2*pad,rh-2*cellPad);
                dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(shade(colour,opacity)));dc.DrawRoundedRectangle(r,FromDIP(3));
                dc.SetTextForeground(on?wxColour(*wxWHITE):c==3?fg:gray);centred(label,r.x,r.width,r.y,r.height);
            }
            const auto bits=steps(row);
            for(int s=0;s<esx::patternStepsPerPage;++s) {
                const bool on=bits[page_*esx::patternStepsPerPage+s],hidden=masked(page_,s);
                const wxColour base=on?(row==15?accentColour:highlight):fg;
                double opacity=on?1.0:((s/group)%2?groupOpacity:offOpacity);
                if(hidden) opacity*=on?0.45:0.6;
                dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(shade(base,opacity)));
                const wxRect r(left+s*cw+pad,y+cellPad,cw-2*pad,rh-2*cellPad);
                dc.DrawRoundedRectangle(r,FromDIP(3));
                if(notes && on) {
                    const auto label=wxString::FromUTF8(esx::patternNoteName(doc_->patternStep(index,row,page_*esx::patternStepsPerPage+s).note));
                    const auto size=dc.GetTextExtent(label);
                    if(size.x<=r.width-FromDIP(2)) {dc.SetTextForeground(hidden?shade(*wxWHITE,0.7):wxColour(*wxWHITE));dc.DrawText(label,r.x+(r.width-size.x)/2,r.y+(r.height-size.y)/2-FromDIP(1));}
                }
                // Selected step for the note editor: shown even without keyboard focus.
                if(row==focusRow_ && s==focusStep_ && (HasFocus() || gates)) {
                    dc.SetBrush(*wxTRANSPARENT_BRUSH);dc.SetPen(wxPen(HasFocus()?fg:gray,FromDIP(HasFocus()?2:1)));dc.DrawRoundedRectangle(wxRect(r).Inflate(FromDIP(1)),FromDIP(3));
                }
            }
            if(gates) paintGates(dc,row,y,cellPad,shade);
        }
    }
    // Gate bars along the bottom of the row: one step wide for gate 1,00, so a
    // bar reaching the next note means legato. Notes from earlier pages that
    // last into this one are drawn too.
    template<class Shade> void paintGates(wxDC& dc,int row,int y,int cellPad,const Shade& shade) {
        const int cw=cellWidth(),left=stepsLeft(),pad=FromDIP(2),bar=std::max(2,FromDIP(3)),first=page_*esx::patternStepsPerPage;
        const auto bits=steps(row);const auto index=std::size_t(*pattern_);const int bottom=y+rowHeight()-cellPad-bar-FromDIP(1);
        dc.SetPen(*wxTRANSPARENT_PEN);
        for(int s=0;s<first+esx::patternStepsPerPage;++s) {
            if(!bits[s]) continue;
            const double length=esx::patternGateSteps(doc_->patternStep(index,row,s).gate);
            const double start=s-first,end=std::min<double>(start+length,esx::patternStepsPerPage);
            if(end<=0) continue;
            const int x0=left+int(std::lround(std::max(0.0,start)*cw))+pad+FromDIP(2),x1=left+int(std::lround(end*cw))-pad-FromDIP(2);
            if(x1<=x0) continue;
            const bool hidden=masked(page_,std::max(0,int(start)));
            // Inside its own cell the bar is white on the step colour; beyond it,
            // it uses the step colour so that it shows on empty cells.
            const int ownEnd=start>=0?std::min(x1,left+int(start+1)*cw-pad-FromDIP(2)):x0;
            if(ownEnd>x0) {dc.SetBrush(wxBrush(shade(*wxWHITE,hidden?0.45:0.85)));dc.DrawRectangle(x0,bottom,ownEnd-x0,bar);}
            if(x1>std::max(x0,ownEnd)) {dc.SetBrush(wxBrush(shade(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT),hidden?0.4:0.8)));const int from=std::max(x0,ownEnd);dc.DrawRectangle(from,bottom,x1-from,bar);}
        }
    }
    void toggleStatus(int row,int column) {
        if(!statusEditable(row,column) || !status_) {wxBell();return;}
        const auto flag=statusFlags[column];
        status_(row,flag,!doc_->patternPartFlag(std::size_t(*pattern_),flag,row));Refresh();
    }
    void onDown(wxMouseEvent& e) {
        SetFocus();const auto h=hit(e.GetPosition());
        if(h.row==-2) {setPage(h.page);return;}
        if(h.row<0) return;
        if(rowClicked_ && h.row<14) rowClicked_(h.row);
        if(h.status>=0) {toggleStatus(h.row,h.status);return;}
        if(h.step<0) return;
        const bool sameCell=h.row==focusRow_ && h.step==focusStep_;
        focusRow_=h.row;focusStep_=h.step;focusChanged();
        if(!editable(h.row,h.step)) {Refresh();return;}
        // Steps with note and gate: the first click on an active step selects it
        // for the note editor, a second click switches it off.
        if(esx::patternRowHasGates(h.row) && !sameCell && steps(h.row)[page_*esx::patternStepsPerPage+h.step]) {Refresh();return;}
        dragRow_=h.row;dragSteps_=doc_->patternSteps(std::size_t(*pattern_),h.row);
        const int index=page_*esx::patternStepsPerPage+h.step;dragValue_=!dragSteps_[index];dragSteps_[index]=dragValue_;
        if(!HasCapture()) CaptureMouse();
        Refresh();
    }
    void onMove(wxMouseEvent& e) {
        const auto h=hit(e.GetPosition());updateTip(h);
        if(dragRow_<0 || !e.LeftIsDown()) return;
        const int cw=cellWidth();const int x=e.GetPosition().x-stepsLeft();
        const int step=std::clamp(x/cw,0,esx::patternStepsPerPage-1);
        if(!masked(page_,step)) {const int index=page_*esx::patternStepsPerPage+step;if(dragSteps_[index]!=dragValue_) {dragSteps_[index]=dragValue_;focusStep_=step;focusChanged();Refresh();}}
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
        const int key=e.GetKeyCode();
        if(e.AltDown() && !e.ControlDown() && !e.CmdDown()) switch(key) {
            case WXK_UP: transposeFocused(e.ShiftDown()?12:1);return;
            case WXK_DOWN: transposeFocused(e.ShiftDown()?-12:-1);return;
            case WXK_RIGHT: gateFocused(e.ShiftDown()?4:1);return;
            case WXK_LEFT: gateFocused(e.ShiftDown()?-4:-1);return;
            default: break;
        }
        switch(key) {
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
        if(rowClicked_ && focusRow_<14) rowClicked_(focusRow_);
        ensureVisible(focusRow_);Refresh();focusChanged();
    }
    // The parent scrolls: bring the focused row into its visible area.
    void ensureVisible(int row) {
        auto* scroller=dynamic_cast<wxScrolledWindow*>(GetParent());if(!scroller) return;
        int ppuX=0,ppuY=0;scroller->GetScrollPixelsPerUnit(&ppuX,&ppuY);if(ppuY<=0) return;
        const int top=scroller->CalcUnscrolledPosition(GetPosition()).y+rowTop(row),bottom=top+rowHeight();
        int viewX=0,viewY=0;scroller->GetViewStart(&viewX,&viewY);const int visibleTop=viewY*ppuY,visibleBottom=visibleTop+scroller->GetClientSize().y;
        if(top<visibleTop) scroller->Scroll(-1,top/ppuY);
        else if(bottom>visibleBottom) scroller->Scroll(-1,(bottom-scroller->GetClientSize().y+ppuY-1)/ppuY);
    }
    void onContext(wxContextMenuEvent& e) {
        auto pos=e.GetPosition();pos=pos==wxDefaultPosition?wxPoint(stepsLeft(),rowTop(focusRow_)):ScreenToClient(pos);
        const auto h=hit(pos);const int row=h.row>=0?h.row:focusRow_;
        if(!valid()) return;
        focusRow_=row;if(h.row>=0 && h.step>=0) focusStep_=h.step;Refresh();focusChanged();
        if(rowClicked_ && row<14) rowClicked_(row);
        const auto name=esx::patternStepRowName(row);const auto current=doc_->patternSteps(std::size_t(*pattern_),row);
        const int base=page_*esx::patternStepsPerPage,bar=page_+1;const bool notes=esx::patternRowHasNotes(row),gates=esx::patternRowHasGates(row);
        wxMenu menu;
        const int clearPage=wxWindow::NewControlId(),clearAll=wxWindow::NewControlId(),repeat=wxWindow::NewControlId();
        menu.Append(clearPage,wxString::Format(wxS("Svuota %s nella battuta %d"),wxString::FromUTF8(name),bar));
        menu.Append(clearAll,wxString::Format(wxS("Svuota tutti gli step di %s"),wxString::FromUTF8(name)));
        menu.Append(repeat,wxString::Format(gates?wxS("Ripeti la battuta %d di %s (con note e gate) in tutte le battute"):wxS("Ripeti la battuta %d di %s in tutte le battute"),bar,wxString::FromUTF8(name)));
        bool pageHasSteps=false;for(int s=0;s<esx::patternStepsPerPage;++s) pageHasSteps|=current[base+s];
        menu.Enable(clearPage,pageHasSteps);menu.Enable(clearAll,current.any());menu.Enable(repeat,length()>1 && page_<length());
        // Transposition: bar or whole part, semitone and octave steps.
        struct Shift {int id,from,to,delta;std::string what;};std::vector<Shift> shifts;
        if(notes) {
            menu.AppendSeparator();
            for(int scope=0;scope<2;++scope) {
                auto* sub=new wxMenu;const int from=scope?0:base,to=scope?esx::patternStepCount:base+esx::patternStepsPerPage;
                const std::string what=scope?"tutta la parte":"battuta "+std::to_string(bar);
                for(const auto& [delta,label]:std::vector<std::pair<int,const char*>>{{1,"+1 semitono"},{-1,"−1 semitono"},{12,"+1 ottava"},{-12,"−1 ottava"}}) {
                    const int id=wxWindow::NewControlId();sub->Append(id,wxString::FromUTF8(label));sub->Enable(id,!transposition(row,from,to,delta).empty());
                    shifts.push_back({id,from,to,delta,what});
                }
                menu.AppendSubMenu(sub,scope?wxString::Format(wxS("Trasponi tutta la parte %s"),wxString::FromUTF8(name)):wxString::Format(wxS("Trasponi la battuta %d"),bar));
            }
        }
        const int chosen=GetPopupMenuSelectionFromUser(menu,pos);
        auto next=current;
        if(chosen==clearPage) {for(int s=0;s<esx::patternStepsPerPage;++s) next[base+s]=false;apply(row,next,name+": battuta "+std::to_string(bar)+" svuotata.");}
        else if(chosen==clearAll) apply(row,esx::PatternSteps{},name+": tutti gli step svuotati.");
        else if(chosen==repeat) {
            const auto message=name+": battuta "+std::to_string(bar)+" ripetuta in "+std::to_string(length())+" battute.";
            if(gates) {
                std::vector<esx::PatternStepEdit> edits;
                for(int p=0;p<length();++p) if(p!=page_) for(int s=0;s<esx::patternStepsPerPage;++s) {
                    const auto source=doc_->patternStep(std::size_t(*pattern_),row,base+s);
                    esx::PatternStepEdit edit{p*esx::patternStepsPerPage+s,source.on,{},source.gate};if(notes) edit.note=source.note;
                    edits.push_back(edit);
                }
                applyNotes(row,edits,message);
            } else {
                for(int p=0;p<length();++p) for(int s=0;s<esx::patternStepsPerPage;++s) next[p*esx::patternStepsPerPage+s]=current[base+s];
                apply(row,next,message);
            }
        }
        else for(const auto& shift:shifts) if(chosen==shift.id) {
            const auto edits=transposition(row,shift.from,shift.to,shift.delta);
            const auto amount=std::abs(shift.delta)==12?(shift.delta>0?"+1 ottava":"−1 ottava"):(shift.delta>0?"+1 semitono":"−1 semitono");
            if(!edits.empty()) applyNotes(row,edits,name+": "+shift.what+" trasposta di "+amount+".");
        }
    }
    void updateMinSize() {
        SetMinSize(wxSize(stepsLeft()+minCell()*esx::patternStepsPerPage+FromDIP(2),contentHeight()));
        InvalidateBestSize();
    }
    // On macOS controls report a transparent background: use the first opaque
    // ancestor colour so blended colours match what is on screen.
    wxColour opaqueBackground() const {
        for(const wxWindow* w=this;w;w=w->GetParent()) {const auto c=w->GetBackgroundColour();if(c.IsOk() && c.Alpha()==wxALPHA_OPAQUE) return c;}
        return wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
    }
protected:
    wxSize DoGetBestSize() const override {return wxSize(stepsLeft()+FromDIP(26)*esx::patternStepsPerPage,contentHeight());}
public:
    explicit StepGrid(wxWindow* parent) {
        // The background style must be chosen before the native window exists.
        transparent_=IsTransparentBackgroundSupported();SetBackgroundStyle(transparent_?wxBG_STYLE_TRANSPARENT:wxBG_STYLE_PAINT);
        Create(parent,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxWANTS_CHARS|wxFULL_REPAINT_ON_RESIZE);
        SetName("Griglia step del pattern");rowHeight_=FromDIP(26);updateMinSize();
        Bind(wxEVT_PAINT,&StepGrid::onPaint,this);
        Bind(wxEVT_LEFT_DOWN,&StepGrid::onDown,this);
        Bind(wxEVT_LEFT_DCLICK,&StepGrid::onDown,this);
        Bind(wxEVT_MOTION,&StepGrid::onMove,this);
        Bind(wxEVT_LEFT_UP,[this](wxMouseEvent&){finishDrag(true);});
        Bind(wxEVT_MOUSE_CAPTURE_LOST,[this](wxMouseCaptureLostEvent&){finishDrag(false);});
        Bind(wxEVT_LEAVE_WINDOW,[this](wxMouseEvent&){hoverRow_=hoverStep_=hoverStatus_=-1;});
        Bind(wxEVT_KEY_DOWN,&StepGrid::onKey,this);
        Bind(wxEVT_CONTEXT_MENU,&StepGrid::onContext,this);
        Bind(wxEVT_SET_FOCUS,[this](wxFocusEvent& e){Refresh();e.Skip();});
        Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){Refresh();e.Skip();});
        Bind(wxEVT_SIZE,[this](wxSizeEvent& e){Refresh();e.Skip();});
        Bind(wxEVT_SYS_COLOUR_CHANGED,[this](wxSysColourChangedEvent& e){Refresh();e.Skip();});
    }
    void onEdit(EditHandler handler) {edit_=std::move(handler);}
    void onStatus(StatusHandler handler) {status_=std::move(handler);}
    void onRowClicked(RowHandler handler) {rowClicked_=std::move(handler);}
    void onNotes(NotesHandler handler) {notes_=std::move(handler);}
    // Called when the focused step, page or pattern changes, and after edits.
    void onCellChanged(CellHandler handler) {cell_=std::move(handler);}
    // Geometry shared with the native part rows beside the grid.
    int headerTotal() const {return gridTop();}
    int rowHeight() const {return rowHeight_;}
    int accentGap() const {return FromDIP(8);}
    void setRowHeight(int height) {rowHeight_=std::max(height,FromDIP(18));updateMinSize();Refresh();}
    void setPattern(const esx::Document* doc,std::optional<int> pattern) {
        if(dragRow_>=0) finishDrag(false);
        const bool changed=doc!=doc_ || pattern!=pattern_;
        doc_=doc;pattern_=pattern;
        if(changed) {page_=0;focusStep_=0;}
        hoverRow_=hoverStep_=hoverStatus_=-1;Refresh();focusChanged();
    }
    int page() const {return page_;}
    void setPage(int page) {
        if(page<0 || page>7 || page==page_) return;
        if(dragRow_>=0) finishDrag(false);
        page_=page;hoverRow_=hoverStep_=hoverStatus_=-1;Refresh();focusChanged();
    }
    int focusRow() const {return focusRow_;}
    int focusStep() const {return focusStep_;}
    void focusCell(int row,int step) {focusRow_=std::clamp(row,0,esx::patternStepRows-1);focusStep_=std::clamp(step,0,esx::patternStepsPerPage-1);Refresh();focusChanged();}
    // Index 0..127 of the focused step.
    int focusedStepIndex() const {return focusIndex();}
    bool focusedStepEditable() const {return editable(focusRow_,focusStep_);}
    // Test entry point for the Alt+arrow shortcuts.
    void pressKey(int key,bool alt,bool shift=false) {wxKeyEvent e(wxEVT_KEY_DOWN);e.m_keyCode=key;e.m_altDown=alt;e.m_shiftDown=shift;onKey(e);}
    // Test and accessibility entry points: same paths as mouse and keyboard.
    void toggleCell(int row,int step) {focusCell(row,step);toggleFocused();}
    void clickStatus(int row,int column) {
        wxMouseEvent down(wxEVT_LEFT_DOWN);down.SetPosition(wxPoint(column*statusCell()+statusCell()/2,rowTop(row)+rowHeight()/2));down.m_leftDown=true;onDown(down);
        finishDrag(true);
    }
    void paintCells(int row,int fromStep,int toStep) {
        if(!valid()) return;
        const int cw=cellWidth();const int y=rowTop(row)+rowHeight()/2;
        auto at=[&](int step){return wxPoint(stepsLeft()+step*cw+cw/2,y);};
        wxMouseEvent down(wxEVT_LEFT_DOWN);down.SetPosition(at(fromStep));down.m_leftDown=true;onDown(down);
        const int dir=toStep>=fromStep?1:-1;
        for(int s=fromStep;s!=toStep+dir;s+=dir) {wxMouseEvent move(wxEVT_MOTION);move.SetPosition(at(s));move.m_leftDown=true;onMove(move);}
        finishDrag(true);
    }
};
