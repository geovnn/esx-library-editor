#pragma once
#include "esx.hpp"
#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <wx/scrolwin.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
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
    using MotionHandler=std::function<bool(int slot,const std::vector<esx::PatternMotionEdit>& edits,const std::string& message)>;
    static constexpr esx::PatternPartFlag statusFlags[4]={esx::PatternPartFlag::Mute,esx::PatternPartFlag::Swing,esx::PatternPartFlag::Accent,esx::PatternPartFlag::OutputLR};
private:
    const esx::Document* doc_=nullptr;
    std::optional<int> pattern_;
    int page_=0,focusRow_=0,focusStep_=0,hoverRow_=-1,hoverStep_=-1,hoverStatus_=-1;
    int playbackStep_=-1;
    bool blockSelected_=false,selectingBlock_=false;
    int anchorRow_=0,anchorStep_=0,leadRow_=0,leadStep_=0,dragAnchorRow_=0,dragAnchorStep_=0;
    std::optional<esx::StepBlock> stepClipboard_;
    std::function<bool(esx::StepBlockRegion)> clearBlock_;
    std::function<bool(int,int,const esx::StepBlock&)> pasteBlock_;
    std::function<void(const std::string&)> blockError_,blockActivity_;

    int dragRow_=-1;bool dragValue_=false;esx::PatternSteps dragSteps_;
    int rowHeight_=0;
    EditHandler edit_;StatusHandler status_;RowHandler rowClicked_;NotesHandler notes_;CellHandler cell_;MotionHandler motion_;
    // Motion lane under the Accent row: the values of one recorded motion
    // sequence for the current page. Drawing sets values, Alt+drawing clears them.
    int motionSlot_=-1;bool laneFocused_=false;
    bool motionDragging_=false,motionClearing_=false;int motionLastStep_=-1,motionLastValue_=0;
    std::array<int,esx::patternStepCount> motionDrag_{};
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
    int laneTop() const {return rowTop(15)+rowHeight()+motionGap();}
    int contentHeight() const {return laneTop()+motionHeight()+FromDIP(2);}
    std::optional<esx::PatternMotion> motion() const {
        if(!valid() || motionSlot_<0) return std::nullopt;
        for(const auto& m:doc_->patternMotions(std::size_t(*pattern_))) if(m.slot==motionSlot_) return m;
        return std::nullopt;
    }
    std::array<int,esx::patternStepCount> motionValues() const {
        if(motionDragging_) return motionDrag_;
        if(const auto m=motion()) return m->values;
        std::array<int,esx::patternStepCount> none{};none.fill(-1);return none;
    }
    // Value 0..127 for a y position in the lane, and back.
    int laneInnerTop() const {return laneTop()+FromDIP(4);}
    int laneInnerHeight() const {return motionHeight()-FromDIP(8);}
    int motionValueAt(int y) const {return std::clamp(int(std::lround((laneInnerTop()+laneInnerHeight()-y)*127.0/laneInnerHeight())),0,127);}
    int motionY(int value) const {return laneInnerTop()+laneInnerHeight()-int(std::lround(value*laneInnerHeight()/127.0));}
    std::string motionValueText(int operation,int value) const {
        const int fx=esx::patternMotionEffect(operation);
        if(fx>=0 && valid()) {
            const int type=doc_->patternEffectParameter(std::size_t(*pattern_),fx,esx::EffectParameter::Type);
            if(type<esx::patternEffectTypes) return esx::patternEffectEditText(type,(operation-0x1e4)%4,value);
        }
        try {return esx::patternMotionValueText(operation,value);} catch(const std::runtime_error&) {return std::to_string(value);}
    }
    static std::string motionName(int operation) {
        try {return esx::patternMotionName(operation);} catch(const std::runtime_error&) {char b[32];std::snprintf(b,sizeof b,"Parametro %03X",operation);return b;}
    }
    // Whether the instrument plays this motion: the part's Motion status or the effect switch.
    bool motionPlayed(int operation) const {
        const int fx=esx::patternMotionEffect(operation),row=esx::patternMotionRow(operation);const auto index=std::size_t(*pattern_);
        if(fx>=0) return doc_->patternEffectParameter(index,fx,esx::EffectParameter::Motion)!=0;
        if(row>=0) return doc_->patternPartParameter(index,row,esx::PartParameter::MotionStatus)!=0;
        return true;
    }
    int length() const {return valid()?doc_->patternParameter(std::size_t(*pattern_),esx::PatternParameter::Length):8;}
    int lastStep() const {return valid()?doc_->patternParameter(std::size_t(*pattern_),esx::PatternParameter::LastStep):16;}
    bool triplet() const {return valid() && doc_->patternParameter(std::size_t(*pattern_),esx::PatternParameter::Beat)>=2;}
    bool valid() const {return doc_ && pattern_ && *pattern_>=0 && std::size_t(*pattern_)<doc_->patterns().size();}
    bool masked(int page,int step) const {return page>=length() || step>=lastStep();}
    bool editable(int row,int step) const {return valid() && !masked(page_,step);}
    bool activeIndex(int index) const {return valid() && index>=0 && index<128 && !masked(index/16,index%16);}
    bool blockContains(int row,int index) const {
        if(!blockSelected_ || !activeIndex(index)) return false;
        const auto r=blockRegion();return row>=r.firstRow && row<=r.lastRow && index>=r.firstStep && index<=r.lastStep;
    }
    void extendBlock(int row,int index) {
        if(!activeIndex(index)) return;
        if(!blockSelected_) {anchorRow_=focusRow_;anchorStep_=focusIndex();}
        if(!activeIndex(anchorStep_)) {anchorRow_=row;anchorStep_=index;}
        leadRow_=std::clamp(row,0,15);leadStep_=index;blockSelected_=true;
        focusRow_=leadRow_;focusStep_=index%16;page_=index/16;
        ensureVisible(focusRow_);Refresh();focusChanged();
    }
    void blockFailure(const std::string& message) {if(blockError_) blockError_(message);else wxBell();}
    void blockActivity(const std::string& message) {if(blockActivity_) blockActivity_(message);}
    bool extendByKey(int key) {
        int row=focusRow_,index=focusIndex();if(!activeIndex(index)) return false;
        int logical=(index/16)*lastStep()+index%16;
        switch(key) {
        case WXK_LEFT: logical=std::max(0,logical-1);break;
        case WXK_RIGHT: logical=std::min(length()*lastStep()-1,logical+1);break;
        case WXK_UP: row=std::max(0,row-1);break;
        case WXK_DOWN: row=std::min(15,row+1);break;
        case WXK_PAGEUP: logical=std::max(0,logical-lastStep());break;
        case WXK_PAGEDOWN: logical=std::min(length()*lastStep()-1,logical+lastStep());break;
        case WXK_HOME: logical=(index/16)*lastStep();break;
        case WXK_END: logical=(index/16+1)*lastStep()-1;break;
        default: return false;
        }
        extendBlock(row,(logical/lastStep())*16+logical%lastStep());
        if(rowClicked_) rowClicked_(row);return true;
    }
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
        if(p.y>=laneTop() && p.y<laneTop()+motionHeight()) h.row=16;
        if(p.x>=0 && p.x<statusWidth() && h.row>=0 && h.row<esx::patternStatusParts) h.status=p.x/statusCell();
        if(h.row==16 && p.x>=left && p.x<left+cw*esx::patternStepsPerPage) {h.step=(p.x-left)/cw;return h;}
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
        clearBlockSelection();
        applyNotes(focusRow_,{{index,true,note,{}}},stepName(focusRow_,index)+", nota "+esx::patternNoteName(note)+".");
    }
    void gateFocused(int delta) {
        if(!editable(focusRow_,focusStep_) || !esx::patternRowHasGates(focusRow_)) {wxBell();return;}
        const int index=focusIndex();const auto step=doc_->patternStep(std::size_t(*pattern_),focusRow_,index);
        const int gate=step.gate+delta;if(gate<0 || gate>255) {wxBell();return;}
        clearBlockSelection();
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
        if(h.row==16) {
            const auto m=motion();
            if(!m) {SetToolTip(wxString::FromUTF8("Motion sequence: nessuna registrazione scelta."));return;}
            wxString tip=wxString::FromUTF8(motionName(m->operation));
            if(h.step>=0) {
                const int v=m->values[std::size_t(page_*esx::patternStepsPerPage+h.step)];
                tip+=wxString::Format(wxS(" · battuta %d · step %d: "),page_+1,h.step+1)+(v<0?wxString::FromUTF8("nessun valore"):wxString::FromUTF8(motionValueText(m->operation,v)));
            }
            tip+=wxString::FromUTF8("\nTrascina per disegnare i valori, Alt+trascina per cancellarli. Da tastiera: Alt+↑/↓ cambia il valore, Canc lo cancella.");
            SetToolTip(tip);return;
        }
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
        tip+=wxString::FromUTF8("\nMaiusc+trascina o Maiusc+frecce: seleziona un blocco; Alt+clic: destinazione senza modifiche. Cmd/Ctrl+C/X/V: appunti; Esc: deseleziona.");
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
            if(blockSelected_ && p>=blockRegion().firstStep/16 && p<=blockRegion().lastStep/16) {
                dc.SetPen(wxPen(wxColour(175,133,240),FromDIP(2)));dc.DrawLine(r.x+FromDIP(3),r.GetBottom()-FromDIP(2),r.GetRight()-FromDIP(3),r.GetBottom()-FromDIP(2));
            }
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
                if(blockContains(row,page_*16+s)) {
                    dc.SetBrush(*wxTRANSPARENT_BRUSH);dc.SetPen(wxPen(wxColour(175,133,240),FromDIP(2)));
                    dc.DrawRoundedRectangle(wxRect(r).Inflate(FromDIP(1)),FromDIP(3));
                }
                // Selected step for the note editor: shown even without keyboard focus.
                if(!laneFocused_ && row==focusRow_ && s==focusStep_ && (HasFocus() || gates)) {
                    dc.SetBrush(*wxTRANSPARENT_BRUSH);dc.SetPen(wxPen(HasFocus()?fg:gray,FromDIP(HasFocus()?2:1)));dc.DrawRoundedRectangle(wxRect(r).Inflate(FromDIP(1)),FromDIP(3));
                }
            }
            if(gates) paintGates(dc,row,y,cellPad,shade);
        }
        paintMotion(dc,shade);
        if(playbackStep_>=0 && playbackStep_/16==page_) {
            const int x=left+(playbackStep_%16)*cw;
            dc.SetBrush(*wxTRANSPARENT_BRUSH);dc.SetPen(wxPen(wxColour(232,140,48),FromDIP(2)));
            dc.DrawRectangle(x+pad,stripHeight(),cw-2*pad,rowTop(15)+rh-stripHeight());
        }
    }
    template<class Shade> void paintMotion(wxDC& dc,const Shade& shade) {
        const auto fg=wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT),gray=wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT);
        const wxColour teal(58,158,148);const bool dark=wxSystemSettings::GetAppearance().IsDark();
        const int cw=cellWidth(),left=stepsLeft(),pad=FromDIP(2),top=laneTop(),height=motionHeight(),width=cw*esx::patternStepsPerPage;
        dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(shade(fg,dark?0.07:0.05)));dc.DrawRoundedRectangle(left+pad,top,width-2*pad,height,FromDIP(4));
        const auto m=motion();
        if(!m) {
            dc.SetTextForeground(gray);
            const auto message=valid() && doc_->patternMotions(std::size_t(*pattern_)).empty()?wxString::FromUTF8("Nessuna motion sequence registrata in questo pattern"):wxString::FromUTF8("Scegli una motion sequence");
            dc.DrawText(message,left+FromDIP(10),top+(height-dc.GetCharHeight())/2);return;
        }
        // Centre line for values centred on 64 (pitch, pan, EG int., depth).
        dc.SetPen(wxPen(shade(fg,0.12),1,wxPENSTYLE_DOT));dc.DrawLine(left+pad,motionY(64),left+width-pad,motionY(64));
        const auto values=motionValues();const bool played=motionPlayed(m->operation);
        for(int s=0;s<esx::patternStepsPerPage;++s) {
            const int v=values[std::size_t(page_*esx::patternStepsPerPage+s)];const bool hidden=masked(page_,s);
            const int x=left+s*cw+pad+FromDIP(1),w=cw-2*pad-FromDIP(2);
            if(v<0) {dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(shade(gray,0.35)));dc.DrawRectangle(x+w/2-FromDIP(1),motionY(0)-FromDIP(2),FromDIP(2),FromDIP(2));continue;}
            const double opacity=(played?0.9:0.45)*(hidden?0.5:1.0);
            dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(shade(teal,opacity*0.45)));
            const int y=motionY(v);dc.DrawRectangle(x,y,w,motionY(0)-y+1);
            dc.SetBrush(wxBrush(shade(teal,opacity)));dc.DrawRectangle(x,y-FromDIP(1),w,FromDIP(3));
        }
        if(laneFocused_ && HasFocus()) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);dc.SetPen(wxPen(fg,FromDIP(2)));
            dc.DrawRoundedRectangle(left+focusStep_*cw+pad,top+FromDIP(1),cw-2*pad,height-FromDIP(2),FromDIP(3));
        }
        if(!played) {
            dc.SetTextForeground(gray);
            dc.DrawText(wxString::FromUTF8("Motion disattivata: la ESX-1 non la riproduce"),left+FromDIP(10),top+FromDIP(3));
        }
    }
    void applyMotion(const std::vector<esx::PatternMotionEdit>& edits,const std::string& message) {
        if(!motion_ || edits.empty() || motionSlot_<0) return;
        motion_(motionSlot_,edits,message);Refresh();
    }
    // Edits turning the current values into next, for the steps that differ.
    std::vector<esx::PatternMotionEdit> motionDiff(const std::array<int,esx::patternStepCount>& next) const {
        std::vector<esx::PatternMotionEdit> edits;const auto m=motion();if(!m) return edits;
        for(int s=0;s<esx::patternStepCount;++s) if(next[std::size_t(s)]!=m->values[std::size_t(s)]) edits.push_back({s,next[std::size_t(s)]});
        return edits;
    }
    void motionPaint(int step,int value) {
        // Fill the steps skipped by a fast drag, interpolating the value.
        const int from=motionLastStep_<0?step:motionLastStep_,dir=step>=from?1:-1;
        for(int s=from;;s+=dir) {
            const int v=from==step?value:motionLastValue_+int(std::lround(double(value-motionLastValue_)*(s-from)/(step-from)));
            if(!masked(page_,s)) motionDrag_[std::size_t(page_*esx::patternStepsPerPage+s)]=motionClearing_?-1:v;
            if(s==step) break;
        }
        motionLastStep_=step;motionLastValue_=value;focusStep_=step;
    }
    void finishMotion(bool apply) {
        if(!motionDragging_) return;
        motionDragging_=false;if(HasCapture()) ReleaseMouse();
        if(apply) {
            const auto edits=motionDiff(motionDrag_);
            if(!edits.empty()) applyMotion(edits,motionName(motion()->operation)+": "+std::to_string(edits.size())+(motionClearing_?" valori cancellati.":" valori disegnati."));
        }
        Refresh();
    }
    void changeFocusedMotion(int delta) {
        const auto m=motion();const int index=page_*esx::patternStepsPerPage+focusStep_;
        if(!m || masked(page_,focusStep_)) {wxBell();return;}
        const int current=m->values[std::size_t(index)];const int next=std::clamp(current<0?64:current+delta,0,127);
        if(next==current) {wxBell();return;}
        applyMotion({{index,next}},motionName(m->operation)+": step "+std::to_string(index+1)+" = "+motionValueText(m->operation,next)+".");
    }
    void clearFocusedMotion() {
        const auto m=motion();const int index=page_*esx::patternStepsPerPage+focusStep_;
        if(!m || masked(page_,focusStep_) || m->values[std::size_t(index)]<0) {wxBell();return;}
        applyMotion({{index,-1}},motionName(m->operation)+": step "+std::to_string(index+1)+" cancellato.");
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
        if(h.row<16 && h.step>=0 && h.status<0 && e.ShiftDown()) {
            if(!activeIndex(page_*16+h.step)) return;
            laneFocused_=false;dragAnchorRow_=h.row;dragAnchorStep_=page_*16+h.step;
            extendBlock(h.row,page_*16+h.step);selectingBlock_=true;
            if(rowClicked_) rowClicked_(h.row);
            if(!HasCapture()) CaptureMouse();return;
        }
        if(h.row==16) {
            clearBlockSelection();
            if(h.step<0) return;
            laneFocused_=true;focusStep_=h.step;
            const auto m=motion();if(!m || masked(page_,h.step)) {Refresh();return;}
            motionDragging_=true;motionClearing_=e.AltDown();motionDrag_=m->values;motionLastStep_=-1;
            motionPaint(h.step,motionValueAt(e.GetPosition().y));
            if(!HasCapture()) CaptureMouse();
            Refresh();return;
        }
        laneFocused_=false;
        if(rowClicked_) rowClicked_(h.row);
        if(h.status>=0) {toggleStatus(h.row,h.status);return;}
        if(h.step<0) return;
        const bool selectOnly=e.AltDown() || blockSelected_;
        const bool sameCell=h.row==focusRow_ && h.step==focusStep_;
        clearBlockSelection();focusRow_=h.row;focusStep_=h.step;focusChanged();
        if(selectOnly) {Refresh();return;}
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
        if(selectingBlock_ && e.LeftIsDown()) {
            int row=h.row;
            if(row<0 || row>15) row=std::clamp((e.GetPosition().y-gridTop())/rowHeight(),0,15);
            const int step=std::clamp((e.GetPosition().x-stepsLeft())/cellWidth(),0,std::min(16,lastStep())-1);
            anchorRow_=dragAnchorRow_;anchorStep_=dragAnchorStep_;
            extendBlock(row,page_*16+step);return;
        }
        if(motionDragging_ && e.LeftIsDown()) {
            const int step=std::clamp((e.GetPosition().x-stepsLeft())/cellWidth(),0,esx::patternStepsPerPage-1);
            motionPaint(step,motionValueAt(e.GetPosition().y));Refresh();return;
        }
        if(dragRow_<0 || !e.LeftIsDown()) return;
        const int cw=cellWidth();const int x=e.GetPosition().x-stepsLeft();
        const int step=std::clamp(x/cw,0,esx::patternStepsPerPage-1);
        if(!masked(page_,step)) {const int index=page_*esx::patternStepsPerPage+step;if(dragSteps_[index]!=dragValue_) {dragSteps_[index]=dragValue_;focusStep_=step;focusChanged();Refresh();}}
    }
    void finishDrag(bool apply) {
        if(selectingBlock_) {
            selectingBlock_=false;if(HasCapture()) ReleaseMouse();
            if(!apply) clearBlockSelection();Refresh();focusChanged();return;
        }
        if(motionDragging_) {finishMotion(apply);return;}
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
        clearBlockSelection();
        auto next=doc_->patternSteps(std::size_t(*pattern_),focusRow_);const int index=page_*esx::patternStepsPerPage+focusStep_;
        next.flip(index);apply(focusRow_,next,describe(focusRow_,1,next[index]));
    }
    void onKey(wxKeyEvent& e) {
        if(!valid()) {e.Skip();return;}
        const int key=e.GetKeyCode();
        if(key==WXK_ESCAPE) {
            if(selectingBlock_ || dragRow_>=0 || motionDragging_) finishDrag(false);
            clearBlockSelection();Refresh();focusChanged();return;
        }
        if(!laneFocused_ && e.CmdDown()) {
            if(key=='C') {copyStepBlock(false);return;}
            if(key=='X') {copyStepBlock(true);return;}
            if(key=='V') {pasteStepBlock();return;}
            if(key=='A') {selectAllStepBlocks();return;}
        }
        if(!laneFocused_ && e.ShiftDown() && !e.AltDown() && !e.CmdDown() && extendByKey(key)) return;
        if(!laneFocused_ && (key==WXK_DELETE || key==WXK_BACK)) {clearSelectedSteps();return;}
        if(laneFocused_) {
            const bool alt=e.AltDown() && !e.ControlDown() && !e.CmdDown();
            switch(key) {
                case WXK_UP: if(alt) {changeFocusedMotion(e.ShiftDown()?8:1);return;}laneFocused_=false;focusRow_=15;break;
                case WXK_DOWN: if(alt) {changeFocusedMotion(e.ShiftDown()?-8:-1);return;}return;
                case WXK_DELETE: case WXK_BACK: clearFocusedMotion();return;
                case WXK_LEFT: if(focusStep_>0) --focusStep_;else if(page_>0) {--page_;focusStep_=esx::patternStepsPerPage-1;}Refresh();focusChanged();return;
                case WXK_RIGHT: if(focusStep_<esx::patternStepsPerPage-1) ++focusStep_;else if(page_<7) {++page_;focusStep_=0;}Refresh();focusChanged();return;
                case WXK_PAGEUP: setPage(page_-1);return;
                case WXK_PAGEDOWN: setPage(page_+1);return;
                default: e.Skip();return;
            }
            if(rowClicked_) rowClicked_(focusRow_);
            ensureVisible(focusRow_);Refresh();focusChanged();return;
        }
        if(key==WXK_DOWN && focusRow_==15 && !e.AltDown() && motion()) {laneFocused_=true;Refresh();focusChanged();return;}
        if(e.AltDown() && !e.ControlDown() && !e.CmdDown()) switch(key) {
            case WXK_UP: transposeFocused(e.ShiftDown()?12:1);return;
            case WXK_DOWN: transposeFocused(e.ShiftDown()?-12:-1);return;
            case WXK_RIGHT: gateFocused(e.ShiftDown()?4:1);return;
            case WXK_LEFT: gateFocused(e.ShiftDown()?-4:-1);return;
            default: break;
        }
        if(key==WXK_LEFT || key==WXK_RIGHT || key==WXK_UP || key==WXK_DOWN || key==WXK_HOME || key==WXK_END) clearBlockSelection();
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
        if(rowClicked_) rowClicked_(focusRow_);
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
        const auto h=hit(pos);
        if(!valid()) return;
        if(h.row==16 || (h.row<0 && laneFocused_)) {motionContext(pos);return;}
        const int row=h.row>=0 && h.row<16?h.row:focusRow_;laneFocused_=false;
        if(h.step>=0 && !blockContains(row,page_*16+h.step)) {clearBlockSelection();focusRow_=row;focusStep_=h.step;}
        Refresh();focusChanged();
        if(rowClicked_) rowClicked_(row);
        const auto name=esx::patternStepRowName(row);const auto current=doc_->patternSteps(std::size_t(*pattern_),row);
        const int base=page_*esx::patternStepsPerPage,bar=page_+1;const bool notes=esx::patternRowHasNotes(row),gates=esx::patternRowHasGates(row);
        wxMenu menu;
        const int copyBlock=wxWindow::NewControlId(),cutBlock=wxWindow::NewControlId(),pasteBlock=wxWindow::NewControlId(),eraseBlock=wxWindow::NewControlId(),selectBar=wxWindow::NewControlId(),selectPattern=wxWindow::NewControlId(),deselect=wxWindow::NewControlId();
        menu.Append(copyBlock,"Copia blocco di step");menu.Append(cutBlock,"Taglia blocco di step");menu.Append(pasteBlock,"Incolla blocco di step");menu.Append(eraseBlock,"Cancella step selezionati");
        menu.Enable(copyBlock,canCopyStepBlock());menu.Enable(cutBlock,canCopyStepBlock());menu.Enable(pasteBlock,canPasteStepBlock());menu.Enable(eraseBlock,canCopyStepBlock());
        menu.AppendSeparator();menu.Append(selectBar,"Seleziona la battuta (tutte le parti)");menu.Append(selectPattern,"Seleziona tutti gli step");menu.Append(deselect,"Deseleziona");
        menu.Enable(selectBar,page_<length());menu.Enable(deselect,blockSelected_);menu.AppendSeparator();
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
        if(chosen==copyBlock) {copyStepBlock(false);return;}
        if(chosen==cutBlock) {copyStepBlock(true);return;}
        if(chosen==pasteBlock) {pasteStepBlock();return;}
        if(chosen==eraseBlock) {clearSelectedSteps();return;}
        if(chosen==selectBar) {selectBlock(0,page_*16,15,page_*16+std::min(16,lastStep())-1);return;}
        if(chosen==selectPattern) {selectAllStepBlocks();return;}
        if(chosen==deselect) {clearBlockSelection();Refresh();focusChanged();return;}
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
    void motionContext(wxPoint pos) {
        const auto m=motion();if(!m) return;
        const int base=page_*esx::patternStepsPerPage,bar=page_+1;const auto name=motionName(m->operation);
        wxMenu menu;const int clearPage=wxWindow::NewControlId(),clearAll=wxWindow::NewControlId(),repeat=wxWindow::NewControlId();
        menu.Append(clearPage,wxString::Format(wxS("Cancella i valori della battuta %d"),bar));
        menu.Append(clearAll,wxString::FromUTF8("Cancella tutti i valori di ")+wxString::FromUTF8(name));
        menu.Append(repeat,wxString::Format(wxS("Ripeti la battuta %d in tutte le battute"),bar));
        bool pageHas=false,any=false;for(int s=0;s<esx::patternStepCount;++s) {const bool has=m->values[std::size_t(s)]>=0;any|=has;if(s>=base && s<base+esx::patternStepsPerPage) pageHas|=has;}
        menu.Enable(clearPage,pageHas);menu.Enable(clearAll,any);menu.Enable(repeat,length()>1 && page_<length());
        const int chosen=GetPopupMenuSelectionFromUser(menu,pos);auto next=m->values;
        if(chosen==clearPage) {for(int s=0;s<esx::patternStepsPerPage;++s) next[std::size_t(base+s)]=-1;applyMotion(motionDiff(next),name+": battuta "+std::to_string(bar)+" cancellata.");}
        else if(chosen==clearAll) {next.fill(-1);applyMotion(motionDiff(next),name+": tutti i valori cancellati.");}
        else if(chosen==repeat) {
            for(int p=0;p<length();++p) for(int s=0;s<esx::patternStepsPerPage;++s) next[std::size_t(p*esx::patternStepsPerPage+s)]=m->values[std::size_t(base+s)];
            applyMotion(motionDiff(next),name+": battuta "+std::to_string(bar)+" ripetuta in "+std::to_string(length())+" battute.");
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
    void onMotion(MotionHandler handler) {motion_=std::move(handler);}
    int motionGap() const {return FromDIP(12);}
    int motionHeight() const {return FromDIP(72);}
    int motionSlot() const {return motionSlot_;}
    void setMotionSlot(int slot) {if(motionDragging_) finishMotion(false);motionSlot_=slot;if(slot<0) laneFocused_=false;Refresh();}
    bool laneFocused() const {return laneFocused_;}
    // Test entry point: a drag in the motion lane from one step and value to another.
    void drawMotion(int fromStep,int toStep,int fromValue,int toValue,bool clear=false) {
        const int cw=cellWidth();auto at=[&](int step,int value){return wxPoint(stepsLeft()+step*cw+cw/2,motionY(value));};
        wxMouseEvent down(wxEVT_LEFT_DOWN);down.SetPosition(at(fromStep,fromValue));down.m_leftDown=true;down.m_altDown=clear;onDown(down);
        wxMouseEvent move(wxEVT_MOTION);move.SetPosition(at(toStep,toValue));move.m_leftDown=true;move.m_altDown=clear;onMove(move);
        finishDrag(true);
    }
    // Called when the focused step, page or pattern changes, and after edits.
    void onCellChanged(CellHandler handler) {cell_=std::move(handler);}
    // Geometry shared with the native part rows beside the grid.
    int headerTotal() const {return gridTop();}
    int rowHeight() const {return rowHeight_;}
    int accentGap() const {return FromDIP(8);}
    void setRowHeight(int height) {rowHeight_=std::max(height,FromDIP(18));updateMinSize();Refresh();}
    void setPattern(const esx::Document* doc,std::optional<int> pattern) {
        if(dragRow_>=0 || motionDragging_ || selectingBlock_) finishDrag(false);
        const bool changed=doc!=doc_ || pattern!=pattern_;
        doc_=doc;pattern_=pattern;
        if(changed) {page_=0;focusStep_=0;clearBlockSelection();}
        else if(blockSelected_ && (!activeIndex(anchorStep_) || !activeIndex(leadStep_))) clearBlockSelection();
        hoverRow_=hoverStep_=hoverStatus_=-1;Refresh();focusChanged();
    }
    void setPlaybackStep(int step) {
        if(step==playbackStep_) return;
        // Follow the playhead only while it is on the page shown: after the
        // user turns to another page the grid stays there until the
        // playhead reaches it.
        const bool following=!blockSelected_ && !selectingBlock_ && (playbackStep_<0 || playbackStep_/16==page_);
        playbackStep_=step;
        if(following && step>=0 && step<128 && step/16!=page_) setPage(step/16);
        Refresh();
    }
    int playbackStep() const {return playbackStep_;}
    void onStepBlocks(std::function<bool(esx::StepBlockRegion)> clear,std::function<bool(int,int,const esx::StepBlock&)> paste,
                      std::function<void(const std::string&)> error={},std::function<void(const std::string&)> activity={}) {
        clearBlock_=std::move(clear);pasteBlock_=std::move(paste);blockError_=std::move(error);blockActivity_=std::move(activity);
    }
    esx::StepBlockRegion blockRegion() const {
        if(!blockSelected_) return {focusRow_,focusRow_,focusIndex(),focusIndex()};
        return {std::min(anchorRow_,leadRow_),std::max(anchorRow_,leadRow_),std::min(anchorStep_,leadStep_),std::max(anchorStep_,leadStep_)};
    }
    bool hasBlockSelection() const {return blockSelected_;}
    bool hasStepClipboard() const {return stepClipboard_.has_value();}
    void clearBlockSelection() {blockSelected_=false;}
    void selectBlock(int firstRow,int firstStep,int lastRow,int lastStep) {
        if(!activeIndex(firstStep) || !activeIndex(lastStep) || firstRow<0 || firstRow>15 || lastRow<0 || lastRow>15) return;
        laneFocused_=false;anchorRow_=firstRow;anchorStep_=firstStep;blockSelected_=true;extendBlock(lastRow,lastStep);
    }
    void selectAllStepBlocks() {if(valid()) selectBlock(0,0,15,(length()-1)*16+std::min(16,lastStep())-1);}
    bool canCopyStepBlock() const {
        const auto r=blockRegion();return valid() && !laneFocused_ && activeIndex(r.firstStep) && activeIndex(r.lastStep);
    }
    bool canPasteStepBlock() const {
        if(!canCopyStepBlock() || !stepClipboard_) return false;const auto r=blockRegion();
        return doc_->patternStepBlockPasteProblem(std::size_t(*pattern_),r.firstRow,r.firstStep,*stepClipboard_).empty();
    }
    bool copyStepBlock(bool cut=false) {
        if(!canCopyStepBlock()) return false;
        try {
            auto copy=doc_->copyPatternStepBlock(std::size_t(*pattern_),blockRegion());
            if(cut && (!clearBlock_ || !clearBlock_(blockRegion()))) return false;
            stepClipboard_=std::move(copy);
            blockActivity(std::string(cut?"Blocco tagliato: ":"Blocco copiato: ")+std::to_string(stepClipboard_->rows.size())+" righe × "+std::to_string(stepClipboard_->width())+" step.");
            Refresh();focusChanged();return true;
        }catch(const std::exception& e) {blockFailure(e.what());return false;}
    }
    bool clearSelectedSteps() {
        if(!canCopyStepBlock() || !clearBlock_) return false;
        const bool result=clearBlock_(blockRegion());Refresh();focusChanged();return result;
    }
    bool pasteStepBlock() {
        if(!canCopyStepBlock() || !stepClipboard_ || !pasteBlock_) return false;
        const auto r=blockRegion();
        const auto problem=doc_->patternStepBlockPasteProblem(std::size_t(*pattern_),r.firstRow,r.firstStep,*stepClipboard_);
        if(!problem.empty()) {blockFailure(problem);return false;}
        if(!pasteBlock_(r.firstRow,r.firstStep,*stepClipboard_)) return false;
        int end=r.firstStep,count=0;
        for(int s=r.firstStep;s<128 && count<stepClipboard_->width();++s) if(activeIndex(s)) {end=s;++count;}
        selectBlock(r.firstRow,r.firstStep,r.firstRow+int(stepClipboard_->rows.size())-1,end);
        blockActivity("Blocco incollato. Un solo Annulla ripristina gli step precedenti.");return true;
    }
    int page() const {return page_;}
    void setPage(int page) {
        if(page<0 || page>7 || page==page_) return;
        if(dragRow_>=0) finishDrag(false);
        page_=page;hoverRow_=hoverStep_=hoverStatus_=-1;Refresh();focusChanged();
    }
    int focusRow() const {return focusRow_;}
    int focusStep() const {return focusStep_;}
    void focusCell(int row,int step) {clearBlockSelection();laneFocused_=false;focusRow_=std::clamp(row,0,esx::patternStepRows-1);focusStep_=std::clamp(step,0,esx::patternStepsPerPage-1);Refresh();focusChanged();}
    // Index 0..127 of the focused step.
    int focusedStepIndex() const {return focusIndex();}
    bool focusedStepEditable() const {return editable(focusRow_,focusStep_);}
    // Test entry point for the Alt+arrow shortcuts.
    void pressKey(int key,bool alt,bool shift=false) {wxKeyEvent e(wxEVT_KEY_DOWN);e.m_keyCode=key;e.m_altDown=alt;e.m_shiftDown=shift;onKey(e);}
    // Test and accessibility entry points: same paths as mouse and keyboard.
    void toggleCell(int row,int step) {focusCell(row,step);toggleFocused();}
    void clickCell(int row,int step,bool alt=false,bool shift=false) {
        wxMouseEvent down(wxEVT_LEFT_DOWN);down.SetPosition(wxPoint(stepsLeft()+step*cellWidth()+cellWidth()/2,rowTop(row)+rowHeight()/2));
        down.m_leftDown=true;down.m_altDown=alt;down.m_shiftDown=shift;onDown(down);finishDrag(true);
    }
    void selectCells(int fromRow,int fromStep,int toRow,int toStep) {
        const int cw=cellWidth();auto at=[&](int row,int step){return wxPoint(stepsLeft()+step*cw+cw/2,rowTop(row)+rowHeight()/2);};
        focusCell(fromRow,fromStep);
        wxMouseEvent down(wxEVT_LEFT_DOWN);down.SetPosition(at(fromRow,fromStep));down.m_leftDown=true;down.m_shiftDown=true;onDown(down);
        wxMouseEvent move(wxEVT_MOTION);move.SetPosition(at(toRow,toStep));move.m_leftDown=true;move.m_shiftDown=true;onMove(move);
        finishDrag(true);
    }
    void clipboardKey(int key) {wxKeyEvent event(wxEVT_KEY_DOWN);event.m_keyCode=key;
        event.SetControlDown(true);
        onKey(event);
    }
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
