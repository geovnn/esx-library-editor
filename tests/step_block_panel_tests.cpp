#include "pattern_panel.hpp"
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool v,const char* why) {++checks;if(!v) throw std::runtime_error(why);}
void same(const esx::StepBlock& a,const esx::StepBlock& b) {
    check(a.rows.size()==b.rows.size() && a.width()==b.width(),"Block dimensions changed");
    for(std::size_t row=0;row<a.rows.size();++row) for(int step=0;step<a.width();++step) {
        const auto& x=a.rows[row].steps[std::size_t(step)];const auto& y=b.rows[row].steps[std::size_t(step)];
        check(x.on==y.on && x.note==y.note && x.gate==y.gate,"Clipboard lost state, note or gate");
    }
}
class TestApp final:public wxApp {
    int result_=0,changes_=0,errors_=0;
    std::unique_ptr<esx::Document> doc_;
    wxFrame* frame_=nullptr;PatternPanel* panel_=nullptr;StepGrid* grid_=nullptr;
    template<class T> T* find(const char* name) {auto* w=dynamic_cast<T*>(wxWindow::FindWindowByName(name,panel_));if(!w) throw std::runtime_error(name);return w;}
    void refresh() {panel_->refresh(doc_.get());}
    void restore() {while(doc_->canUndo()) doc_->undo();doc_->markSaved();refresh();}
    void run() {
        const auto original=doc_->serialize();doc_->markSaved();
        grid_->SetFocus();grid_->clickCell(0,2,true);
        check(grid_->focusedStepIndex()==2 && !doc_->canUndo(),"Alt+click must position the paste cursor without editing");
        grid_->clickCell(2,5,false,true);
        check(grid_->hasBlockSelection() && grid_->blockRegion().firstStep==2 && grid_->blockRegion().lastRow==2 && !doc_->canUndo(),"Shift+click must extend a block from the cursor without editing");
        grid_->clickCell(3,7);
        check(!grid_->hasBlockSelection() && grid_->focusRow()==3 && grid_->focusedStepIndex()==7 && !doc_->canUndo(),"Clicking after a block selection must position a destination without toggling a step");
        grid_->selectCells(0,2,2,5);
        auto region=grid_->blockRegion();
        check(grid_->hasBlockSelection() && region.firstRow==0 && region.lastRow==2 && region.firstStep==2 && region.lastStep==5,"Shift-drag must select a rectangular group of rows and columns");
        check(doc_->serialize()==original && !doc_->canUndo(),"Selecting cells must not edit the document");
        check(find<wxStaticText>("Step selezionato")->GetLabel().Contains("Blocco: 3 righe"),"Selection dimensions must be visible");
        const auto copy=doc_->copyPatternStepBlock(0,region);grid_->clipboardKey('C');
        check(grid_->hasStepClipboard() && !doc_->canUndo(),"Cmd/Ctrl+C must populate the block clipboard without editing");
        grid_->focusCell(3,7);grid_->clipboardKey('V');
        same(copy,doc_->copyPatternStepBlock(0,{3,5,7,10}));
        check(grid_->hasBlockSelection() && changes_==1,"Paste must select the result and send exactly one change notification");
        grid_->clipboardKey('V');check(changes_==1,"Pasting identical data must not add another edit notification");
        check(doc_->undo() && !doc_->canUndo() && doc_->serialize()==original,"One Undo must recover the whole rectangle");refresh();
        check(doc_->redo(),"Paste must redo");refresh();restore();
        // Mouse selection in reverse direction, including Keyboard note/gate data.
        grid_->setPage(0);grid_->selectCells(10,3,9,0);region=grid_->blockRegion();
        check(region.firstRow==9 && region.lastRow==10 && region.firstStep==0 && region.lastStep==3,"Reverse drag must normalise selection bounds");
        const auto key=doc_->copyPatternStepBlock(0,region);grid_->clipboardKey('C');
        check(!find<wxChoice>("Nota dello step")->IsEnabled() && !find<wxChoice>("Gate dello step")->IsEnabled(),"A multi-cell block must disable the single-step note editor");
        grid_->focusCell(9,8);check(grid_->canPasteStepBlock(),"Keyboard block must paste onto the Keyboard rows");grid_->clipboardKey('V');
        same(key,doc_->copyPatternStepBlock(0,{9,10,8,11}));restore();
        grid_->focusCell(8,0);const auto safe=doc_->serialize();
        check(!grid_->canPasteStepBlock(),"Clipboard must be disabled over incompatible row formats");grid_->clipboardKey('V');
        check(errors_==1 && doc_->serialize()==safe && !doc_->canUndo(),"Incompatible keyboard shortcut must report an error without partial edits");
        grid_->selectCells(9,0,10,3);grid_->clipboardKey('X');
        for(int row=9;row<=10;++row) for(int step=0;step<4;++step) {
            const auto now=doc_->patternStep(0,row,step),old=key.rows[std::size_t(row-9)].steps[std::size_t(step)];
            check(!now.on && now.note==old.note && now.gate==old.gate,"Cut must clear triggers and preserve the stored note and gate");
        }
        check(doc_->undo() && doc_->serialize()==original,"Cut must undo in a single step");refresh();
        grid_->focusCell(9,8);grid_->clipboardKey('V');same(key,doc_->copyPatternStepBlock(0,{9,10,8,11}));restore();
        grid_->focusCell(0,15);grid_->pressKey(WXK_RIGHT,false,true);
        region=grid_->blockRegion();check(region.firstStep==15 && region.lastStep==16 && grid_->page()==1,"Shift+Right must select across a bar boundary");
        grid_->pressKey(WXK_DOWN,false,true);check(grid_->blockRegion().lastRow==1,"Shift+Down must extend selection vertically");
        grid_->pressKey(WXK_PAGEDOWN,false,true);check(grid_->blockRegion().lastStep==32,"Shift+PageDown must extend over another bar");
        grid_->pressKey(WXK_ESCAPE,false);check(!grid_->hasBlockSelection() && doc_->serialize()==original,"Escape must deselect without editing");
        grid_->setPage(0);grid_->focusCell(0,0);grid_->clipboardKey('A');region=grid_->blockRegion();
        check(region.firstRow==0 && region.lastRow==15 && region.lastStep==127,"Cmd/Ctrl+A must select all active pattern steps");
        grid_->setPlaybackStep(0);grid_->selectBlock(0,16,2,20);grid_->setPlaybackStep(32);
        check(grid_->page()==1,"The audio cursor must not move the page during a block selection");grid_->setPlaybackStep(-1);
        // Masked slots are retained in storage and skipped by block operations.
        doc_->setPatternParameter(0,esx::PatternParameter::LastStep,12);refresh();
        grid_->setPage(0);grid_->focusCell(0,11);grid_->pressKey(WXK_RIGHT,false,true);
        check(grid_->focusedStepIndex()==16 && grid_->blockRegion().firstStep==11,"Shift navigation must skip the masked end of a bar");
        grid_->selectBlock(0,10,1,18);const auto shortBlock=doc_->copyPatternStepBlock(0,grid_->blockRegion());
        grid_->clipboardKey('C');grid_->setPage(0);grid_->focusCell(2,11);grid_->clipboardKey('V');
        same(shortBlock,doc_->copyPatternStepBlock(0,{2,3,11,19}));
        restore();
        grid_->setPage(0);grid_->selectCells(0,0,1,3);grid_->clipboardKey('C');
        auto* search=find<wxSearchCtrl>("Ricerca pattern");search->SetValue("A.02");
        check(panel_->selectedPattern()==1 && !grid_->hasBlockSelection() && grid_->hasStepClipboard(),"Changing pattern must clear selection and keep clipboard");
        grid_->focusCell(2,8);grid_->clipboardKey('V');check(doc_->isModified(),"Clipboard must paste into another pattern");
        restore();search->SetValue("A.01");
        grid_->selectCells(0,0,1,3);grid_->pressKey(WXK_DELETE,false);
        check(!doc_->patternStep(0,0,0).on && !doc_->patternStep(0,1,0).on,"Delete must clear the selected block");restore();
        grid_->setPage(0);grid_->selectCells(0,0,1,3);grid_->pressKey(WXK_SPACE,false);
        check(!grid_->hasBlockSelection(),"A single-cell toggle must clear the block highlight");restore();
        grid_->selectCells(9,0,10,3);grid_->pressKey(WXK_UP,true);
        check(!grid_->hasBlockSelection(),"Single-note Alt editing must clear the block highlight");restore();
        // A block edit uses the same live-update path as other pattern edits.
        int updates=0,stops=0;
        panel_->playbackCallbacks([](int,bool){},[&]{++stops;},[]{return 0;},[&](int){++updates;});
        panel_->togglePatternPlayback();const int runningStops=stops;
        grid_->setPage(0);grid_->selectCells(0,0,1,3);grid_->clipboardKey('X');
        check(panel_->patternPlaying() && updates>0 && stops==runningStops,"Cutting a block must update playback without stopping it");
        const int beforeUndo=updates;check(doc_->undo(),"Undo live block cut");refresh();
        check(panel_->patternPlaying() && updates>beforeUndo && grid_->hasBlockSelection(),"Undo during playback must keep the selection and update audio");
        panel_->togglePatternPlayback();panel_->playbackCallbacks({}, {}, {}, {});restore();
        frame_->SetClientSize(760,520);frame_->Layout();panel_->Layout();
        grid_->SetFocus();grid_->selectBlock(9,0,10,3);
        check(panel_->GetSize().x==760 && grid_->hasBlockSelection(),"Block selection must remain usable in a small window");
        grid_->clipboardKey('C');panel_->refresh(nullptr);
        check(!grid_->canCopyStepBlock() && !grid_->canPasteStepBlock() && grid_->hasStepClipboard(),"Unloading must disable editing and retain owned clipboard data");
        auto previous=std::move(doc_);doc_=std::make_unique<esx::Document>(esx::Document::parse(original));refresh();grid_->focusCell(9,8);grid_->clipboardKey('V');
        check(doc_->isModified() && previous->serialize()==original,"Clipboard must survive opening another library without touching the old one");panel_->refresh(nullptr);
        std::cout<<checks<<" native step block checks passed\n";
    }
public:
    bool OnInit() override {
        if(argc!=2) {std::cerr<<"Usage: test factory.esx\n";return false;}
        try {
            doc_=std::make_unique<esx::Document>(esx::Document::load(std::filesystem::u8path(argv[1].utf8_string())));
            frame_=new wxFrame(nullptr,wxID_ANY,"Step block tests",wxDefaultPosition,wxSize(1380,836));panel_=new PatternPanel(frame_);
            auto* sizer=new wxBoxSizer(wxVERTICAL);sizer->Add(panel_,1,wxEXPAND);frame_->SetSizer(sizer);
            panel_->callbacks([this]{++changes_;refresh();},[](int){},[]{},[]{return false;},[](int){},[this](const std::string&){++errors_;});
            grid_=find<StepGrid>("Griglia step del pattern");refresh();frame_->Show();
            CallAfter([this]{try {run();}catch(const std::exception& e){std::cerr<<"After "<<checks<<" checks: "<<e.what()<<'\n';result_=1;}frame_->Destroy();});return true;
        } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return false;}
    }
    int OnRun() override {wxApp::OnRun();return result_;}
};
}
wxIMPLEMENT_APP(TestApp);
