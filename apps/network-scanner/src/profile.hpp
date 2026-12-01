#pragma once
#include <calc/network_discovery.hpp>
#include <algorithm>

namespace scanner {
enum class Icon { unknown, gateway, printer, storage, computer, phone, light, client };
struct Profile { Icon icon; std::string_view role, evidence; };
using calc::network_discovery::ServiceKind;
struct AdvertisedRole { ServiceKind kind; Profile profile; };
inline constexpr AdvertisedRole roles[]{
    {ServiceKind::ipp,{Icon::printer,"Printer","Advertises IPP printing"}},
    {ServiceKind::ipps,{Icon::printer,"Printer","Advertises secure IPP printing"}},
    {ServiceKind::canon_management,{Icon::printer,"Printer","Advertises Canon printer management"}},
    {ServiceKind::raw_print,{Icon::printer,"Printer","Advertises a print data stream"}},
    {ServiceKind::light,{Icon::light,"Smart light","HomeKit advertises the lightbulb category"}},
    {ServiceKind::media_receiver,{Icon::client,"Media receiver","Advertises AirPlay or Cast"}},
    {ServiceKind::mobile_sync,{Icon::phone,"Mobile device","Advertises Apple mobile sync"}},
    {ServiceKind::home_accessory,{Icon::client,"Smart accessory","Advertises HomeKit"}},
    {ServiceKind::smb,{Icon::storage,"File server","Advertises SMB file sharing"}},
    {ServiceKind::workstation,{Icon::computer,"Network host","Advertises the workstation service"}},
    {ServiceKind::ssh,{Icon::client,"SSH host","Advertises SSH"}},
    {ServiceKind::http,{Icon::client,"Web host","Advertises an HTTP service"}}
};
inline const calc::network_discovery::Service* advertised(const calc::network_discovery::Device& device) {
    for(const auto& role:roles)
        for(std::size_t i=0;i<device.service_count;++i)
            if(device.services[i].kind==role.kind && (device.services[i].flags&calc::network_discovery::observation_mdns))
                return &device.services[i];
    return nullptr;
}
inline std::string_view display_name(const calc::network_discovery::Device& device) {
    const auto* service=advertised(device);
    if(service && !service->instance_text().empty()) return service->instance_text();
    return device.hostname_text();
}

inline Profile classify(const calc::network_discovery::Device& device, bool gateway,
                        std::span<const std::uint16_t> ports) {
    if (gateway) return {Icon::gateway,"Gateway","Configured gateway on this interface"};
    if(const auto* service=advertised(device))
        for(const auto& role:roles) if(role.kind==service->kind) return role.profile;
    std::array<char,65> lower{};
    const auto host = device.hostname_text();
    std::transform(host.begin(),host.end(),lower.begin(),[](char c) {
        return c>='A' && c<='Z' ? static_cast<char>(c-'A'+'a') : c;
    });
    const std::string_view name(lower.data(),host.size());
    auto token=[&](std::string_view word) {
        auto end=name.size();
        for (std::size_t pos=0; pos<end;) {
            const auto start=pos;
            while(pos<end && name[pos]!='-' && name[pos]!='_' && name[pos]!='.') ++pos;
            if(name.substr(start,pos-start)==word) return true;
            ++pos;
        }
        return false;
    };
    constexpr std::string_view hint="Based on advertised hostname";
    if (token("iphone") || token("phone") || token("pixel")) return {Icon::phone,"Likely phone",hint};
    if (token("laptop") || token("desktop") || token("macbook") || token("workstation"))
        return {Icon::computer,"Likely computer",hint};
    if (token("bulb") || token("lightbulb")) return {Icon::light,"Likely smart light",hint};
    if (token("nas") || token("diskstation")) return {Icon::storage,"Likely NAS",hint};
    if (token("printer")) return {Icon::printer,"Likely printer",hint};
    auto found=[&](std::uint16_t port) {
        if (std::find(ports.begin(),ports.end(),port)!=ports.end()) return true;
        for (std::size_t i=0;i<device.service_count;++i)
            if(device.services[i].transport==calc::network_discovery::Transport::tcp &&
               device.services[i].port==port) return true;
        return false;
    };
    if (found(631) || found(9100)) return {Icon::printer,"Possible print service","Common printing port accepted TCP"};
    if (found(445)) return {Icon::storage,"Possible file server","TCP 445 accepted a connection"};
    if (device.boot_request_seen) return {Icon::client,"BOOTP/DHCP client","Client address request observed"};
    return {Icon::unknown,"Unknown type","No identifying advertisement observed"};
}

// Four-bit pixels, doubled to 24 x 24 at compile time for a single LCD blit.
consteval std::array<std::uint8_t,288> sprite(std::array<std::string_view,12> rows) {
    std::array<std::uint8_t,288> result{};
    for (unsigned y=0;y<24;++y) for (unsigned x=0;x<12;++x) {
        const char pixel=rows[y/2][x];
        result[y*12+x]=pixel=='#'?0x11:pixel=='+'?0x22:0;
    }
    return result;
}
constexpr std::array icons{
    sprite({ // unknown
        "............","...######...","..#......#..","..#..++..#..","..#.+..+.#..","..#...+..#..",
        "..#..+...#..","..#......#..","..#..+...#..","..#......#..","...######...","............"}),
    sprite({ // gateway
        "............","..+......+..","..+......+..","..#......#..","..#......#..",".##########.",
        "#..........#","#.++.++....#","#..........#",".##########.","..##....##..","............"}),
    sprite({ // printer
        "...######...","...#....#...","...#....#...",".##########.","#........+.#","#.......+..#",
        "#..######..#",".###....###.","...#....#...","...#.++.#...","...######...","............"}),
    sprite({ // storage
        "...######...","..#......#..","..#.++++.#..","..#......#..","..########..","..#......#..",
        "..#.++++.#..","..#......#..","..########..","..#....+.#..","...######...","............"}),
    sprite({ // computer
        "............",".##########.","#..........#","#.+++......#","#...++.....#","#..........#",
        ".##########.",".....##.....",".....##.....","...######...","............","............"}),
    sprite({ // phone
        "....####....","...#....#...","...#.++.#...","...#....#...","...#....#...","...#....#...",
        "...#....#...","...#....#...","...#....#...","...#.++.#...","....####....","............"}),
    sprite({ // light
        ".....++.....","..+......+..","....####....","...#....#...","..#......#..","..#..++..#..",
        "...#....#...","....#..#....","....####....","....++++....",".....##.....","............"}),
    sprite({ // client
        "............","..########..",".#........#.",".#..++++..#.",".#..++++..#.",".#........#.",
        ".##......##.","..#.#..#.#..","..########..","....+..+....","....++++....","............"}),
};
} // namespace scanner
