#include "infinite.h"
#include <cassert>
#include <sstream>
#include <iostream>
using namespace infinite;

Track song(string id, string title="", string artist="Artist") {
    Track t;
    t.id=id;
    t.title=title.empty()? id : title;
    t.artist=artist;
    t.album="Same release";
    prepare(t);
    return t;
}
int main() {
    Track seed=song("seed"),a=song("a"),b=song("b"),c=song("c"),d=song("d");
    auto pick=[](Tracks lib,Tracks tail,Groups groups={},Set removed={},size_t current=0) {
        IDs result;
        for (auto i:recommend(lib,tail,current,groups,removed,42)) result.push_back(lib.at(i).id);
        return result;
    };
    for (auto suffix : {" (Instrumental)", " -Instrumental-", " (Inst.)", "（off vocal）",
                        " (カラオケ)", " (インスト)", " (伴奏)", " [Karaoke]"}) {
        auto t=song("v",string("Song")+suffix);
        assert(t.instrumental);
        assert(pick({t},{seed}).empty());
    }
    assert(!song("x","Instinct").instrumental);
    auto base=song("original","Test","Artist feat. Guest");
    for (auto suffix : {" (VIP)", " (Extended Mix)", " (DJ-X Remix)", " (2026 Remaster)",
                        "【Game Size】"," (Long ver.)"," - Radio Edit"," (Acoustic Version)"}) {
        auto t=song("v",string("Test")+suffix,"artist");
        assert(t.family==base.family);
        assert(pick({t,base},{seed})==IDs{"original"});
        assert(pick({t},{base}).empty());
    }
    assert(pick({song("z","Test","Someone else")},{base}).size()==1);
    auto alt=song("alt","a (Remix)");
    assert(pick({a,alt,b},{seed},{}, {"a"})==IDs{"b"});
    auto copy=a;
    copy.id="copy"; copy.family="different";
    a.isrc=copy.isrc="A-1";
    assert(pick({a,copy},{seed}).size()==1);
    a.isrc.clear(); copy.isrc.clear();
    a.recording=copy.recording="recording";
    assert(pick({copy},{a}).empty());
    assert(pick({a,b,c,d},{seed}).size()==4);
    assert(pick({a,b,c,d},{seed,a,b,c}).empty());
    assert(pick({a,b,c,d},{seed,b,c}).size()==2);
    auto bad=d; bad.eligible=false;
    assert(pick({bad},{seed}).empty());
    Groups groups={{"c","a","b"}};
    Groups unicode={{"0|音楽.wav","1|音楽.wav"},{"0|folder name/file.flac","0|end"}};
    assert(decode(encode(unicode))==unicode);
    assert(decode("").empty());
    assert(pick({a,b,c},{seed},groups)==groups[0]);
    assert(pick({a,b,c},{c},groups)==IDs({"a","b"}));
    assert(pick({a,b,c},{c,a},groups)==IDs{"b"});
    assert(pick({a,b,c},{a},groups).empty());
    assert(pick({a,c,d},{seed},groups)==IDs{"d"});
    assert(pick({a,b,c},{seed},groups,{"b"}).empty());
    assert(pick({a,b,c,alt},{seed},groups)==groups[0]);
    assert(pick({a,song("b","B (Instrumental)")},{seed},{{"a","b"}})==IDs({"a","b"}));
    assert(pick({a,b,c},{a,b,c},{},{},2)==IDs{"a"});
    // Refill early even when only previously played tracks remain.
    assert(pick({a,b,c,d},{a,b,c,d},{},{},1)==IDs{"a"});
    IDs longGroup={"a","b","c","d","e","f"};
    assert(pick({a,b,c,d,song("e"),song("f")},{seed},{longGroup})==longGroup);
    assert(pick({a,b,c,d},{c,a,b},groups)==IDs{"d"});
    assert(pick({a,b,c},{c},groups,{"a"}).empty());
    assert(pick({a},{a}).empty());
    assert(pick({a,b},{a,b},{},{},1)==IDs{"a"});
    auto similar=seed; similar.id="similar"; similar.family="new";
    similar.genre=seed.genre="hardcore";
    auto other=song("else","unrelated","other");
    assert(pick({other,similar},{seed}).front()=="similar");
    {
        auto ref=seed, matching=other, different=similar;
        ref.audio=std::make_shared<Embedding>(Embedding{1,0});
        matching.audio=std::make_shared<Embedding>(Embedding{0.8f,0.6f});
        different.audio=std::make_shared<Embedding>(Embedding{-1,0});
        assert(pick({different,matching},{ref}).front()=="else");
        auto duplicate=song("other path","retagged","no match");
        duplicate.audio=std::make_shared<Embedding>(*ref.audio);
        assert(pick({duplicate,matching},{ref})==IDs{"else"});
        std::stringstream data;
        data.write("INFMUS01",8);
        uint32_t one=1;
        std::string path="C:\\音楽\\Test.flac";
        uint32_t length=uint32_t(path.size());
        uint64_t bytes=10, stamp=20;
        data.write((char*)&one,4).write((char*)&length,4).write((char*)&bytes,8).write((char*)&stamp,8);
        data.write(path.data(),length).write((const char*)ref.audio->data(),sizeof(Embedding));
        AudioIndex idx(data);
        assert(idx.find("file://c:\\音楽\\test.flac",10,20));
        assert(!idx.find(path,10,21) && !idx.find(path,9,20));
        std::stringstream truncated(data.str().substr(0,100));
        try { AudioIndex invalid(truncated); assert(false); }
        catch (const std::runtime_error&) {}
    }
    Tracks large={a,b,c,d,seed,other,similar,song("e"),song("f"),song("g")};
    Tracks tail={seed};
    for (size_t i=0;i<500;i++) {
        auto next=recommend(large,tail,i,groups,{},unsigned(i));
        for (auto j:next) tail.push_back(large.at(j));
        assert(tail.size()>i+1 && tail[i].id!=tail[i+1].id);
        if (tail[i].id=="c") assert(tail.at(i+1).id=="a" && tail.at(i+2).id=="b");
    }
    std::cout<<"PASS: versions, album, exclusions, group order, persistence, 500 advances\n";
}
