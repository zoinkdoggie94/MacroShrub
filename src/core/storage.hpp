#pragma once
#include "replay.hpp"
#include <filesystem>
#include <fstream>
#include <cctype>
namespace precision {
inline std::string folded(std::string s) {
    for(auto& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
inline std::string macroName(std::string s) {
    auto first=s.find_first_not_of(" \t\r\n");
    if(first==std::string::npos)throw std::runtime_error("Give your macro a name first");
    s=s.substr(first,s.find_last_not_of(" \t\r\n")-first+1);
    if(s.size()>80)throw std::runtime_error("Keep the name under 81 bytes");
    if(s=="." || s==".." || s.back()=='.')throw std::runtime_error("A name cannot end with a dot");
    for(unsigned char c:s)if(c<32 || std::string_view("/\\:*?\"<>|").find(c)!=std::string_view::npos)
        throw std::runtime_error("Names cannot contain / \\ : * ? \" < > | or control characters");
    auto base=folded(s.substr(0,s.find('.')));
    if(base=="con" || base=="prn" || base=="aux" || base=="nul" ||
       (base.size()==4 && (base.starts_with("com") || base.starts_with("lpt")) && base[3]>='1' && base[3]<='9'))
        throw std::runtime_error("This name is reserved by Windows; choose another");
    return s;
}
inline bool nameExists(std::filesystem::path const& dir,std::string const& name) {
    auto target=folded(name+".shrub");
    for(auto const& e:std::filesystem::directory_iterator(dir))if(folded(e.path().filename().string())==target || folded(e.path().filename().string())==target+".tmp")return true;
    return false;
}
inline std::filesystem::path availablePath(std::filesystem::path const& dir,std::string name) {
    name=macroName(name);
    auto base=name;
    for(unsigned n=2;nameExists(dir,name);++n)name=base.substr(0,64)+" ("+std::to_string(n)+")";
    return dir/(name+".shrub");
}
inline Replay readMacro(std::filesystem::path const& path) {
    auto size=std::filesystem::file_size(path);
    if(size>100000000)throw std::runtime_error("Macro exceeds the 100 MB limit");
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    std::ifstream in(path,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size)))throw std::runtime_error("Macro could not be read");
    return decode(bytes);
}
// Commit a new file only. Existing recordings are never replaced.
inline void writeMacro(std::filesystem::path const& path,Replay const& replay) {
    if(std::filesystem::exists(path))throw std::runtime_error("That macro already exists; choose a different name");
    auto bytes=encode(replay);auto tmp=path;tmp+=".tmp";
    if(std::filesystem::exists(tmp))throw std::runtime_error("An interrupted save uses this name; choose a different name");
    try {
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        out.write(reinterpret_cast<char const*>(bytes.data()),std::streamsize(bytes.size()));out.flush();
        if(!out)throw std::runtime_error("Save failed; check available storage");
        out.close();if(!out)throw std::runtime_error("Save could not be completed");
        if(std::filesystem::exists(path))throw std::runtime_error("Destination appeared during save; original preserved");
        std::filesystem::rename(tmp,path);
    }catch(...){std::error_code ec;std::filesystem::remove(tmp,ec);throw;}
}
inline uint64_t durationTicks(Replay const& r) {return std::max(r.endTick,r.inputs.empty()?uint64_t(0):r.inputs.back().tick);}
}
