#pragma once
namespace shrub {
precision::Replay importGdr(std::filesystem::path const& path) {
    if(std::filesystem::file_size(path)>8*1024*1024)throw std::runtime_error("GDR JSON exceeds 8 MiB");
    std::ifstream stream(path,std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(stream)),std::istreambuf_iterator<char>());
    if(!stream || stream.bad())throw std::runtime_error("Cannot read GDR JSON");
    auto parsed=matjson::parse(text);if(!parsed)throw std::runtime_error("Corrupted GDR JSON");
    auto const& root=parsed.unwrap();
    auto rate=root["framerate"].asDouble();
    if(!rate || rate.unwrap()!=240.0)throw std::runtime_error("Only input-only 240 TPS GDR JSON is supported");
    auto fixes=root["frameFixes"].asArray();
    if(fixes && !fixes.unwrap().empty())throw std::runtime_error("GDR frame fixes require a different physics adapter");
    auto bot=root["bot"]["name"].asString();auto version=root["bot"]["version"].asString();
    if(bot && bot.unwrap()=="xdBot") {
        if(!version || (version.unwrap()!="2.3.6" && version.unwrap()!="v2.3.6" && version.unwrap()!="2.4.2" && version.unwrap()!="v2.4.2"))
            throw std::runtime_error("This xdBot version's frame offset has not been validated");
    }
    auto inputs=root["inputs"].asArray();auto level=root["level"]["id"].asInt();
    if(!inputs || !level || level.unwrap()<0 || inputs.unwrap().size()>65536)throw std::runtime_error("Invalid GDR level or input list");
    precision::Replay replay;replay.level=uint64_t(level.unwrap());
    auto name=root["level"]["name"].asString();if(name)replay.levelName=name.unwrap();
    for(auto const& value:inputs.unwrap()) {
        auto frame=value["frame"].asInt();auto button=value["btn"].asInt();
        auto player=value["2p"].asBool();auto down=value["down"].asBool();
        if(!frame||!button||!player||!down||frame.unwrap()<0||button.unwrap()<1||button.unwrap()>3)
            throw std::runtime_error("Invalid GDR input");
        if(value.contains("subframe") || value.contains("timestamp"))throw std::runtime_error("Subframe GDR input cannot be converted to whole frames");
        replay.inputs.push_back({uint64_t(frame.unwrap()),uint8_t(player.unwrap()),uint8_t(button.unwrap()-1),down.unwrap()});
    }
    precision::validate(replay);return replay;
}
}
