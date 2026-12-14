#include "replay.hpp"
#include "edit.hpp"
#include "journal.hpp"
#include "storage.hpp"
#include "trace.hpp"
#include "avi.hpp"
#include "ui_policy.hpp"
#include "auto_search.hpp"
#include "import_formats.hpp"
#include <iostream>
#include <random>
#include <source_location>
using namespace precision;
void check(bool b, std::source_location where=std::source_location::current()) { if(!b) throw std::runtime_error("Test assertion failed at line "+std::to_string(where.line())); }
template<class F> void rejects(F f) { bool rejected=false; try { f(); } catch(std::runtime_error const&) { rejected=true; } check(rejected); }
int main() {
    Replay r{1000000,123,{{0,0,0,true},{3,1,2,true},{3,0,0,false},{3,0,0,true},{7,1,2,false},{9,0,0,false}}};
    r.createdUnix=1796886000;r.endTick=12;r.levelHash=levelFingerprint("1,1,2,30;");r.levelName="Test level";r.probes={{0,1,2,3,4},{5,5,6,7,8}};
    auto bytes=encode(r); check(decode(bytes)==r);
    for(size_t n=0;n<bytes.size();++n) rejects([&]{decode(std::span(bytes).first(n));});
    for(size_t n=0;n<bytes.size();++n) {auto corrupt=bytes;corrupt[n]^=1;rejects([&]{decode(corrupt);});}
    // Version 1 empty replay remains readable.
    std::vector<uint8_t> legacy(28,0);legacy[0]='P';legacy[1]='C';legacy[2]='R';legacy[3]='1';legacy[4]=1;legacy[8]=240;
    check(decode(legacy)==Replay{});
    auto bad=bytes; bad[4]=6; rejects([&]{decode(bad);});
    bad=bytes; bad.back()=255; rejects([&]{decode(bad);});
    bad=bytes; bad.push_back(0); rejects([&]{decode(bad);});
    Replay invalid=r; invalid.inputs[1].tick=10; rejects([&]{encode(invalid);});
    std::vector<Input> events; auto emit=[&](Input i){events.push_back(i);};
    Playback p(r); p.advance(0,emit); p.advance(3,emit); p.advance(9,emit);
    check(events==r.inputs); check(p.finished());
    rejects([&]{p.advance(2,emit);});
    events.clear(); p.seek(5,emit); check(events.size()==2);
    check(events[0]==Input{5,0,0,true}); check(events[1]==Input{5,1,2,true});
    p.advance(9,emit); check(events.size()==4);
    events.clear(); p.seek(0,emit); p.advance(9,emit); check(events==r.inputs);
    AttemptProtection guard; guard.begin(false); check(!guard.protectedAttempt());
    guard.assist(); guard.assist(false); check(guard.protectedAttempt());
    guard.begin(false); check(!guard.protectedAttempt()); guard.begin(true); check(guard.protectedAttempt());
    History h(r); auto edited=r; edited.inputs.pop_back(); h.commit(edited);edited.probes.clear();
    check(h.undo() && h.value()==r); check(h.redo() && h.value()==edited);
    h.undo(); h.commit(r); check(h.canRedo()); check(h.redo() && h.value()==edited);
    h.undo(); auto alternate=r; alternate.endTick+=1; h.commit(alternate); check(!h.canRedo());
    check(levelFingerprint("abc")!=levelFingerprint("abd"));
    auto invalidProbe=r;invalidProbe.probes[0].x1=std::numeric_limits<float>::infinity();rejects([&]{encode(invalidProbe);});
    auto cut=eraseRange(r,1,3);check(cut.inputs.size()==3);check(cut.inputs[1]==r.inputs[4]);
    auto shifted=shiftRange(r,1,3,1,true);check(shifted.inputs[1].tick==2);check(shifted.inputs[3].down);
    rejects([&]{shiftRange(r,0,0,1,true);});rejects([&]{eraseRange(r,3,1);});
    auto high=r;high.inputs.back().tick=std::numeric_limits<uint64_t>::max();rejects([&]{shiftRange(high,5,5,1,false);});
    check(r.inputs[1].tick==3);
    size_t movedIndex=0;auto moved=moveInput(r,1,8,movedIndex);check(moved.inputs[movedIndex].tick==8 && moved.probes.empty());
    auto branch=branchPrefix(r,4,3);check(branch.inputs.size()==4 && branch.endTick==3 && branch.probes.size()==1);
    rejects([&]{branchPrefix(r,2,7);});
    auto same=replaceSegment(r,r,3,7);check(same.inputs==r.inputs && same.probes.empty());
    auto wrong=r;wrong.levelHash++;rejects([&]{replaceSegment(r,wrong,3,7);});
    auto incompatible=r;incompatible.inputs[1].down=false;rejects([&]{replaceSegment(r,incompatible,7,9);});
    auto gif=std::filesystem::temp_directory_path()/"macroshrub-trace-test.gif";std::filesystem::remove(gif);
    writeTraceGif(gif,r);std::ifstream image(gif,std::ios::binary);char signature[6]{};image.read(signature,6);check(std::string(signature,6)=="GIF89a");image.close();
    rejects([&]{writeTraceGif(gif,r);});std::filesystem::remove(gif);
    History bounded(r);bounded.commit(r);check(!bounded.canUndo());for(int n=0;n<100;++n){auto value=r;value.endTick+=n+1;bounded.commit(value);}
    unsigned undos=0;while(bounded.undo())++undos;check(undos==32);
    auto copied=copyRange(r,1,3);check(copied.size()==3 && copied.front().tick==0);
    auto pasted=pasteRange(r,copied,100);check(pasted.inputs.size()==9 && pasted.inputs.back().tick==100);
    rejects([&]{pasteRange(r,copyRange(r,0,5),UINT64_MAX);});
    History diagnostics(r);auto changed=r;changed.inputs.pop_back();diagnostics.commit(changed);check(diagnostics.value().probes.empty());
    diagnostics.undo();check(diagnostics.value()==r);
    check(macroName("  My run  ")=="My run");check(macroName("Level (take 2)")=="Level (take 2)");
    for(auto name:{"", "   ", "../escape", "a/b", "a\\b", "CON", "com1.txt", "name.", "a:b"})rejects([&]{macroName(name);});
    auto store=std::filesystem::temp_directory_path()/"macroshrub-storage-test";
    std::filesystem::remove_all(store);std::filesystem::create_directories(store);
    auto named=availablePath(store,"My run");writeMacro(named,r);check(readMacro(named)==r);
    check(availablePath(store,"my RUN").stem()=="my RUN (2)");
    rejects([&]{writeMacro(named,Replay{});});check(readMacro(named)==r);
    writeMacro(availablePath(store,"My run"),r);check(availablePath(store,"My run").stem()=="My run (3)");
    std::filesystem::remove_all(store);
    std::mt19937 random(42);
    for(unsigned trial=0;trial<2000;++trial){
        std::vector<uint8_t> corrupt(random()%256);for(auto& b:corrupt)b=uint8_t(random());
        try{decode(corrupt);}catch(std::runtime_error const&){}
    }
    auto path=std::filesystem::temp_directory_path()/"macroshrub-journal-test.bin";
    std::filesystem::remove(path);
    {Journal journal(path,Replay{});check(journal.append({1,0,0,true}));check(journal.append({2,1,2,false}));}
    auto recovered=recoverJournal(path);check(!recovered.incompleteTail);check(recovered.replay.inputs.size()==2);check(recovered.replay.endTick==2);
    {std::ofstream tail(path,std::ios::binary|std::ios::app);tail.write("bad",3);}
    recovered=recoverJournal(path);check(recovered.incompleteTail);check(recovered.replay.inputs.size()==2);
    std::filesystem::resize_file(path,std::filesystem::file_size(path)-8);
    recovered=recoverJournal(path);check(recovered.incompleteTail);check(recovered.replay.inputs.size()==1);
    std::filesystem::remove(path);
    auto video=std::filesystem::temp_directory_path()/"macroshrub-video-test.avi";
    std::filesystem::remove(video);std::filesystem::remove(video.string()+".partial");
    {AviWriter writer(video,3,2,30);std::vector<uint8_t> rgb(18,127);writer.frame(rgb,3,2,3);writer.frame(rgb,3,2,3);writer.finish();}
    {std::ifstream file(video,std::ios::binary);char magic[12]{};file.read(magic,12);check(std::string(magic,4)=="RIFF"&&std::string(magic+8,4)=="AVI ");}
    std::filesystem::remove(video);
    for(bool manual:{false,true})for(bool automatic:{false,true})for(bool assisted:{false,true})
        check(wantsProtection(manual,automatic,assisted)==(manual||(automatic&&assisted)));
    TapSequence taps;for(int i=0;i<4;++i)check(!taps.tap(i*100));check(taps.tap(400));check(!taps.tap(500));
    check(!taps.tap(1800));for(int i=1;i<=3;++i)check(!taps.tap(1800+i*100));check(taps.tap(2200));
    taps.reset();check(!taps.tap(2300));check(!taps.tap(2200));
    auto empty=paginate(0,100,3);check(empty.pages==1&&empty.index==0&&empty.begin==0&&empty.end==0);
    auto last=paginate(10,99,3);check(last.pages==4&&last.index==3&&last.begin==9&&last.end==10);
    for(size_t count=0;count<200;++count)for(size_t p=0;p<75;++p){auto page=paginate(count,p,3);check(page.begin<=page.end&&page.end<=count&&page.end-page.begin<=3&&page.index<page.pages);}
    AutoSearch search;search.start(42);check(search.next());std::vector<Input> emitted;
    search.advance(240,[&](Input i){emitted.push_back(i);});search.observeFailure(240);check(search.failed&&search.furthest()==240);check(search.next());emitted.clear();search.advance(1000,[&](Input i){emitted.push_back(i);});check(std::is_sorted(emitted.begin(),emitted.end(),[](auto a,auto b){return a.tick<b.tick;}));auto solved=search.solution(1000);check(!solved.empty()&&!solved.back().down);
    for(unsigned i=2;i<AutoSearch::limit;++i)check(search.next());check(!search.next()&&!search.active);
    check(wholeTick(0.5)==120);rejects([]{wholeTick(0.001);});rejects([]{wholeTick(-1);});
    std::vector<uint8_t> gdr2{'G','D','R',2,0,0,0};auto be=[&](uint64_t v,unsigned bytes){for(unsigned n=bytes;n>0;--n)gdr2.push_back(uint8_t(v>>(8*(n-1))));};
    be(std::bit_cast<uint32_t>(1.f),4);gdr2.push_back(0);be(std::bit_cast<uint64_t>(240.),8);
    gdr2.insert(gdr2.end(),{0,0,0,0,0,1,1,0,0,0,2,2,3,4});
    auto imported=importGdr2Bytes(gdr2);check(imported.inputs.size()==2&&imported.inputs[0].tick==1&&imported.inputs[0].down&&imported.inputs[1].tick==3&&!imported.inputs[1].down);
    for(size_t n=0;n<gdr2.size();++n)rejects([&]{importGdr2Bytes(std::span(gdr2).first(n));});
    // Normal-mode and nested full restarts must never be mistaken for a practice checkpoint.
    for(bool practice:{false,true})for(bool checkpoint:{false,true})for(bool restarting:{false,true})
        check(cancelAutoForCheckpoint(practice,checkpoint,restarting)==(practice&&checkpoint&&!restarting));
    for(bool active:{false,true})for(bool pending:{false,true})for(bool failed:{false,true})for(bool due:{false,true})
        check(retryAutoAttempt(active,pending,failed,due)==(active&&pending&&failed&&due));
    std::cout<<"Replay tests passed\n";
}
