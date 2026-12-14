#include "esx.hpp"
#include <stdexcept>

namespace esx {
StepBlockRowKind stepBlockRowKind(int row) {
    if(row<0 || row>=patternStepRows) throw std::runtime_error("Invalid block row.");
    return row==14?StepBlockRowKind::AudioIn:patternRowHasNotes(row)?StepBlockRowKind::Keyboard:StepBlockRowKind::Triggers;
}
namespace {
const Pattern& checkedPattern(const Document& doc,std::size_t index) {
    if(index>=doc.patterns().size()) throw std::runtime_error("Pattern not found.");
    const auto& p=doc.patterns()[index];
    if(p.bars<1 || p.bars>8 || p.lastStep<1 || p.lastStep>16) throw std::runtime_error("Invalid Length or Last step for the block.");
    return p;
}
bool active(const Pattern& p,int step) {return step>=0 && step<128 && step/16<p.bars && step%16<p.lastStep;}
std::vector<int> columns(const Pattern& p,int first,int last) {
    if(first>last || !active(p,first) || !active(p,last)) throw std::runtime_error("Select steps within Length and Last step.");
    std::vector<int> out;
    for(int s=first;s<=last;++s) if(active(p,s)) out.push_back(s);
    return out;
}
std::vector<int> selection(const Document& doc,std::size_t index,StepBlockRegion r) {
    const auto& p=checkedPattern(doc,index);
    if(r.firstRow<0 || r.lastRow<r.firstRow || r.lastRow>=patternStepRows) throw std::runtime_error("Invalid selection rows.");
    return columns(p,r.firstStep,r.lastStep);
}
std::size_t stepOffset(int row) {
    if(row<14) return patternPartOffset(row)+(row<11?18:16);
    return row==14?986:1132;
}
std::size_t gateOffset(int row) {return row==14?1002:patternPartOffset(row)+146;}
std::vector<int> pasteColumns(const Pattern& p,int step,int width) {
    if(!active(p,step)) throw std::runtime_error("The destination is beyond Length or Last step.");
    std::vector<int> out;
    for(int s=step;s<p.bars*16 && int(out.size())<width;++s) if(active(p,s)) out.push_back(s);
    if(int(out.size())!=width) throw std::runtime_error("The block runs past the end of the pattern: choose an earlier step or increase the Length.");
    return out;
}
void validateBlock(const Pattern& p,int row,int step,const StepBlock& block) {
    if(block.rows.empty() || block.rows.size()>16 || block.rows.front().steps.empty() || block.rows.front().steps.size()>128)
        throw std::runtime_error("The clipboard does not contain a valid step block.");
    if(row<0 || row>=16 || block.rows.size()>std::size_t(16-row)) throw std::runtime_error("The block runs past the last sequencer row.");
    const auto width=block.rows.front().steps.size();
    for(std::size_t r=0;r<block.rows.size();++r) {
        const auto& source=block.rows[r];
        if(source.kind!=stepBlockRowKind(row+int(r))) throw std::runtime_error("Incompatible rows: keep plain steps, Keyboard (note and gate) and Audio In (gate) apart.");
        if(source.steps.size()!=width) throw std::runtime_error("The block must have the same number of steps in every row.");
        for(const auto& s:source.steps) {
            const bool notes=source.kind==StepBlockRowKind::Keyboard,gates=source.kind!=StepBlockRowKind::Triggers;
            if((notes?(s.note<0 || s.note>127):s.note!=-1) || (gates?(s.gate<0 || s.gate>255):s.gate!=-1))
                throw std::runtime_error("Invalid note or gate in the block.");
        }
    }
    pasteColumns(p,step,int(width));
}
}
StepBlock Document::copyPatternStepBlock(std::size_t index,StepBlockRegion region) const {
    const auto cols=selection(*this,index,region);StepBlock block;
    for(int row=region.firstRow;row<=region.lastRow;++row) {
        StepBlock::Row data;data.kind=stepBlockRowKind(row);
        for(int s:cols) data.steps.push_back(patternStep(index,row,s));
        block.rows.push_back(std::move(data));
    }
    return block;
}
bool Document::clearPatternStepBlock(std::size_t index,StepBlockRegion region) {
    const auto cols=selection(*this,index,region);const auto base=0x200+index*4280;
    std::map<std::size_t,std::uint8_t> fields;
    for(int row=region.firstRow;row<=region.lastRow;++row) for(int step:cols) {
        const bool notes=patternRowHasNotes(row);const auto field=stepOffset(row)+std::size_t(notes?step:step/8);
        auto value=fields.count(field)?fields.at(field):effectiveRawByte(base+field);
        fields[field]=notes?std::uint8_t(value|0x80):std::uint8_t(value&~(1u<<(step%8)));
    }
    return commitPatternBytes(index,{fields.begin(),fields.end()});
}
std::string Document::patternStepBlockPasteProblem(std::size_t index,int row,int step,const StepBlock& block) const {
    try {validateBlock(checkedPattern(*this,index),row,step,block);return {};}
    catch(const std::runtime_error& e) {return e.what();}
}
bool Document::pastePatternStepBlock(std::size_t index,int row,int step,const StepBlock& block) {
    const auto& p=checkedPattern(*this,index);validateBlock(p,row,step,block);
    const auto cols=pasteColumns(p,step,block.width());const auto base=0x200+index*4280;
    std::map<std::size_t,std::uint8_t> fields;
    for(std::size_t r=0;r<block.rows.size();++r) {
        const int target=row+int(r);const auto kind=stepBlockRowKind(target);const bool notes=kind==StepBlockRowKind::Keyboard;
        for(std::size_t c=0;c<cols.size();++c) {
            const auto& source=block.rows[r].steps[c];const int s=cols[c];
            const auto field=stepOffset(target)+std::size_t(notes?s:s/8);
            if(notes) fields[field]=std::uint8_t((source.on?0:0x80)|source.note);
            else {
                auto value=fields.count(field)?fields.at(field):effectiveRawByte(base+field);const auto bit=std::uint8_t(1u<<(s%8));
                fields[field]=source.on?std::uint8_t(value|bit):std::uint8_t(value&~bit);
            }
            if(kind!=StepBlockRowKind::Triggers) fields[gateOffset(target)+std::size_t(s)]=std::uint8_t(source.gate);
        }
    }
    return commitPatternBytes(index,{fields.begin(),fields.end()});
}
}
