#include <calc/network_discovery.hpp>
#include <calc/ui.hpp>
#include "../../common/text_line.hpp"
#include "profile.hpp"
#include "service_browse.hpp"
#include "labels.hpp"

namespace {
using namespace calc::network_discovery;
using calc::ui::Action;
constexpr CalcColor background = CALC_COLOR_RGB(11,17,29);
constexpr CalcColor accent = CALC_COLOR_RGB(255,147,48);
volatile std::uint32_t initialized_marker = 0x4e53434e;
Inventory inventory; // Kept outside the foreground stack; cleared on each launch.
scanner::ServiceBrowser browser;

struct Line {
    std::array<char,64> bytes{};
    std::size_t size{};
    void add(char c) { if (size < bytes.size()) bytes[size++] = c; }
    void add(std::string_view s) { for (char c : s) add(c); }
    void number(std::uint32_t n) {
        if (n >= 10) number(n/10);
        add(static_cast<char>('0'+n%10));
    }
    void ip(Ipv4Address a) {
        for (unsigned i=0; i<4; ++i) { if (i) add('.'); number(a.bytes[i]); }
    }
    void mac(const std::array<std::uint8_t,6>& m) {
        constexpr char hex[]="0123456789ABCDEF";
        for (unsigned i=0; i<6; ++i) { if (i) add(':'); add(hex[m[i]>>4]); add(hex[m[i]&15]); }
    }
    std::string_view view() const { return {bytes.data(),size}; }
};
std::uint32_t number(const std::uint8_t* ip) {
    std::uint32_t n{}; for (unsigned i=0;i<4;++i) n=(n<<8)|ip[i]; return n;
}
Ipv4Address address(std::uint32_t n) {
    Ipv4Address a; for (unsigned i=4;i>0;--i) { a.bytes[i-1]=static_cast<std::uint8_t>(n); n>>=8; } return a;
}
std::uint16_t port_value(std::string_view s) {
    if (s.empty() || s.size()>5) return 0;
    unsigned p{}; for (char c:s) { if (c<'0'||c>'9') return 0; p=p*10+static_cast<unsigned>(c-'0'); }
    return p<=65535 ? static_cast<std::uint16_t>(p):0;
}
struct CommonPort { std::uint16_t port; std::string_view hint; };
constexpr CommonPort common[]={{22,"SSH"},{80,"HTTP"},{443,"HTTPS"},{445,"SMB"},{502,"Modbus"},
                               {631,"IPP"},{9100,"Raw printing"},{64000,""}};
enum class Page { devices, services, port, interfaces, label };
enum class Job { idle, joining, neighbors, common_ports, range, find_port };

class Scanner {
public:
    explicit Scanner(const CalcApi* api): api_(api),canvas_(api->display),
        udp_(calc_udp_is_available(api)?api->udp:nullptr),
        tcp_(calc_tcp_stream_is_available(api)?api->tcp_stream:nullptr),names_(api->files) {}
    ~Scanner() { cancel(); if (listener_) udp_->close(udp_->context,listener_); }
    CalcResult run(bool preview) {
        inventory.clear();
        view_.add(list_); view_.add(identity_); view_.add(profile_name_); view_.add(evidence_); view_.add(status_);
        entry_.add(first_); entry_.add(last_); entry_.add(scan_); entry_.add(status_);
        interfaces_.set_items(interface_names_); picker_.add(interfaces_);
        label_form_.add(label_);label_form_.add(status_);
        if (!preview) names_.load();
        for (;;) {
            if (!preview) poll();
            auto r=draw();
            if (r!=CALC_OK || preview) return r;
            CalcInputEvent e{}; e.struct_size=sizeof(e);
            r=api_->input->poll_event(api_->input->context,&e);
            if (r==CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
            if (r==CALC_OK && !input(e)) return CALC_OK;
            if (r!=CALC_OK && r!=CALC_ERROR_WOULD_BLOCK) return r;
            api_->core->sleep_milliseconds(api_->core->context,12);
        }
    }
private:
    std::uint64_t now() const { return api_->core->monotonic_microseconds(api_->core->context); }
    bool local(Ipv4Address a) const {
        const auto n=number(a.bytes.data());
        return a.valid_unicast() && n>network_ && n<broadcast_ && n!=own_;
    }
    bool close_stream() {
        if (!stream_) return true;
        if (tcp_->close(tcp_->context,stream_)!=CALC_OK) return false;
        stream_=0; return true;
    }
    bool cancel() {
        if (job_==Job::joining && listener_) {
            if (udp_->close(udp_->context,listener_)!=CALC_OK) return false;
            listener_=0;
        }
        job_=Job::idle;
        if (!close_stream()) { status_.set_text("Socket close failed - exit and reopen"); return false; }
        if (raw_) {
            if (udp_->neighbor(udp_->context,listener_,CALC_NEIGHBOR_STOP,nullptr,nullptr)!=CALC_OK) {
                status_.set_text("Ethernet busy - exit and reopen"); return false;
            }
            raw_=false;
        }
        return true;
    }
    void refresh() {
        if (!cancel()) return;
        if (listener_ && udp_->close(udp_->context,listener_)!=CALC_OK) {
            status_.set_text("Listener close failed - exit and reopen"); return;
        }
        listener_=0;browsing_=false;
        inventory.clear(); filtered_=false; limited_=false; follow_row_=false; change_page(Page::devices);
        if (!udp_ || udp_->struct_size<sizeof(CalcUdpApi) || !udp_->neighbor) {
            status_.set_text("Update PicoOS for network discovery"); return;
        }
        if (interface_==CALC_NETWORK_INTERFACE_WIFI) {
            if (udp_->open(udp_->context,interface_,67,&listener_)!=CALC_OK) {
                status_.set_text("Check Wi-Fi settings, then F1"); return;
            }
            status_.set_text("Connecting to saved Wi-Fi");
            job_=Job::joining; join_deadline_=now()+30000000; next_send_=0; return;
        }
        begin_discovery();
    }
    void begin_discovery() {
        CalcUdpInterface info{}; info.struct_size=sizeof(info);
        if (udp_->query(udp_->context,interface_,&info)!=CALC_OK ||
            !info.linked || !info.configured) {
            if (job_==Job::joining) {
                if (now()<join_deadline_) { next_send_=now()+200000; return; }
                udp_->close(udp_->context,listener_);listener_=0;job_=Job::idle;
                status_.set_text("Wi-Fi unavailable - F1 retry");return;
            }
            status_.set_text("Check Ethernet link and IP, then F1"); return;
        }
        job_=Job::idle;
        own_=number(info.address); gateway_=number(info.gateway); const auto mask=number(info.mask);
        if (!mask || ((~mask)&(~mask+1U))!=0) { status_.set_text("Invalid Ethernet subnet mask"); return; }
        network_=own_&mask; broadcast_=network_|~mask;
        if (!listener_ && udp_->open(udp_->context,interface_,67,&listener_)!=CALC_OK) {
            status_.set_text("Cannot open BOOTP listener - F1 retry"); return;
        }
        browser.reset(now());
        browsing_=udp_->neighbor(udp_->context,listener_,CALC_NEIGHBOR_ENABLE_MDNS,nullptr,nullptr)==CALC_OK;
        if (udp_->neighbor(udp_->context,listener_,CALC_NEIGHBOR_START,nullptr,nullptr)!=CALC_OK) {
            status_.set_text("BOOTP listening; ARP unavailable"); return;
        }
        raw_=true; job_=Job::neighbors; cursor_=network_+1; next_send_=0;
        status_.set_text("Discovering local devices");
    }
    void change_page(Page page) {
        page_=page; full_=true;
        const bool profile=page==Page::services;
        profile_name_.set_visible(profile);evidence_.set_visible(profile);
        list_.set_bounds(profile?calc::ui::Rect{8,90,304,166}:calc::ui::Rect{8,64,304,192});
        if(page==Page::services || page==Page::devices) rebuild();
    }
    const Device* selected() const {
        for (std::size_t i=0;i<inventory.count();++i) {
            const auto* d=inventory.device(i);
            if (selected_mac_!=decltype(selected_mac_){} ? d->mac==selected_mac_ : d->address==selected_ip_) return d;
        }
        // A subnet port search can find a peer even after the general inventory fills.
        if (filtered_ && selected_mac_==decltype(selected_mac_){} && selected_ip_==uncached_.address) return &uncached_;
        return nullptr;
    }
    void rebuild() {
        if (page_!=Page::services && page_!=Page::devices) return;
        std::size_t count=0;
        auto row=[&](const Line& line) {
            rows_[count]=line; labels_[count]=rows_[count].view(); ++count;
        };
        Line heading;
        if (page_==Page::devices) {
            const auto previous=row_keys_[device_selection_];
            const auto count_to_show=filtered_?match_count_:inventory.count();
            for(std::size_t i=0;i<count_to_show;++i) {
                if(filtered_) {
                    auto index=inventory.count();
                    for(std::size_t j=0;j<inventory.count();++j)
                        if(inventory.device(j)->address==matches_[i]) {index=j;break;}
                    const auto* device=inventory.device(index);
                    row_keys_[i]={matches_[i],device?device->mac:decltype(selected_mac_){},index};
                } else {
                    const auto& device=*inventory.device(i);
                    row_keys_[i]={device.address,device.mac,i};
                }
            }
            std::sort(row_keys_.begin(),row_keys_.begin()+count_to_show,[](const RowKey& a,const RowKey& b) {
                const bool a_has_ip=a.ip.valid_unicast(),b_has_ip=b.ip.valid_unicast();
                if(a_has_ip!=b_has_ip) return a_has_ip;
                if(a.ip!=b.ip) return a.ip.bytes<b.ip.bytes;
                return a.mac<b.mac;
            });
            std::size_t selection=0;
            for (std::size_t i=0;i<count_to_show;++i) {
                const auto& key=row_keys_[i];
                if(follow_row_ && (previous.mac!=decltype(selected_mac_){} ? previous.mac==key.mac : previous.ip==key.ip))
                    selection=i;
                const auto* d=inventory.device(key.index);
                const auto ip=key.ip;
                Line l;
                const auto alias=d?names_.get(d->mac):std::string_view{};
                const auto name=!alias.empty()?alias:(d?scanner::display_name(*d):std::string_view{});
                if (ip.valid_unicast()) l.ip(ip); else l.add("No IPv4");
                if(d) {
                    const auto profile=scanner::classify(*d,gateway_ && number(ip.bytes.data())==gateway_,{});
                    if(profile.icon!=scanner::Icon::unknown) {l.add("  ");l.add(profile.role);}
                    if(!name.empty()) {l.add("  ");l.add(name);}
                    else if(d->mac!=decltype(selected_mac_){}) {l.add("  ");l.mac(d->mac);}
                }
                row(l);
            }
            device_selection_=selection;
            if (filtered_) { heading.add("Open TCP "); heading.number(port_); }
            else heading.add(interface_==CALC_NETWORK_INTERFACE_WIFI?"Wi-Fi devices":"Ethernet devices");
            heading.add(" ("); heading.number(static_cast<unsigned>(count)); heading.add(')');
        } else if (const auto* d=selected()) {
            const auto alias=names_.get(d->mac);
            const auto profile=scanner::classify(*d,gateway_ && number(d->address.bytes.data())==gateway_,
                                                {open_ports_.data(),open_count_});
            icon_=profile.icon;
            Line title;
            auto name=alias.empty()?scanner::display_name(*d):alias;
            if(!name.empty()) {title.add(name.substr(0,24));title.add("  ");}
            title.add(profile.role); profile_name_.set_text(title.view());
            evidence_.set_text(profile.evidence);
            if(name!=d->hostname_text() && !d->hostname_text().empty()) {
                Line announced;announced.add("Hostname: ");announced.add(d->hostname_text());row(announced);
            }
            if (d->address.valid_unicast()) heading.ip(d->address); else heading.add("Awaiting IPv4");
            if (d->mac!=decltype(selected_mac_){}) { heading.add("  "); heading.mac(d->mac); }
            if (d->boot_request_seen) { Line l; l.add("BOOTP/DHCP client observed (UDP 68)"); row(l); }
            for(std::size_t i=0;i<d->service_count;++i) {
                const auto& svc=d->services[i];
                if(!(svc.flags&observation_mdns)) continue;
                Line l;l.add("TCP ");l.number(svc.port);l.add("  ");
                for(const auto& role:scanner::roles) if(role.kind==svc.kind) {l.add(role.profile.evidence);break;}
                row(l);
            }
            for (std::size_t j=0;j<open_count_;++j) {
                const auto port=open_ports_[j]; Line l; l.add("TCP "); l.number(port); l.add(" open");
                for (auto p:common) if (p.port==port && !p.hint.empty()) {
                    l.add("  (usually "); l.add(p.hint); l.add(')'); break;
                }
                row(l);
            }
        }
        identity_.set_text(heading.view());
        list_.set_items({labels_.data(),count}); row_count_=count;
        if(page_==Page::devices) list_.set_selected(device_selection_);
        if (count) static_cast<void>(view_.focus(1));
    }
    void record(CalcResult r) {
        if (r==CALC_ERROR_NO_SPACE) { limited_=true; status_.set_text("Results full - partial list"); }
    }
    void receive_datagram() {
        CalcUdpEndpoint peer{}; std::uint32_t n{};
        auto r=udp_->receive(udp_->context,listener_,&peer,packet_.data(),static_cast<std::uint32_t>(packet_.size()),&n);
        if (r==CALC_ERROR_WOULD_BLOCK || r==CALC_ERROR_NO_SPACE) return;
        if (r!=CALC_OK) {
            cancel(); udp_->close(udp_->context,listener_); listener_=0; raw_=false;
            status_.set_text("Network lost - F1 to refresh"); return;
        }
        if(n>packet_.size()) return;
        if(browsing_ && peer.port==5353 && local(address(number(peer.address)))) {
            bool changed=false;
            browser.receive({packet_.data(),n},[&](const Observation& o) {
                if(!local(o.address)) return;
                std::size_t device{},svc{};
                const auto result=inventory.observe(o,device,svc);
                record(result);changed|=result==CALC_OK;
            });
            if(changed) rebuild();
            return;
        }
        if (peer.port!=68 || n<44) return;
        // Retransmitted requests should never invalidate an unchanged row.
        std::array<std::uint8_t,6> mac{}; std::copy_n(packet_.begin()+28,6,mac.begin());
        bool unchanged=false;
        decltype(Device::hostname) old_name{};
        for (std::size_t i=0;i<inventory.count();++i) {
            const auto* d=inventory.device(i);
            if (d->mac==mac && d->boot_request_seen &&
                (number(packet_.data()+12)==0 || number(packet_.data()+12)==number(d->address.bytes.data()))) {
                unchanged=true; old_name=d->hostname;
            }
        }
        std::size_t slot{}; r=inventory.observe_boot_request({packet_.data(),n},peer.port,0,slot);
        record(r); if (r==CALC_OK && (!unchanged || inventory.device(slot)->hostname!=old_name)) rebuild();
    }
    void poll_neighbors() {
        for (int i=0;i<4;++i) {
            Ipv4Address ip; std::array<std::uint8_t,6> mac{};
            auto r=udp_->neighbor(udp_->context,listener_,CALC_NEIGHBOR_READ,ip.bytes.data(),mac.data());
            if (r==CALC_ERROR_WOULD_BLOCK) break;
            if (r==CALC_ERROR_NOT_FOUND) continue;
            if (r!=CALC_OK) { cancel(); status_.set_text("ARP read failed - F1 to retry"); return; }
            if (ip!=Ipv4Address{} && !local(ip)) continue;
            bool known=false;
            for (std::size_t j=0;j<inventory.count();++j) {
                const auto* d=inventory.device(j); if (d->mac==mac && (d->address==ip || ip==Ipv4Address{})) known=true;
            }
            std::size_t slot{}; r=inventory.observe_device(ip,mac,0,slot); record(r);
            if (r==CALC_OK && !known) rebuild();
        }
        if (now()<next_send_) return;
        if (cursor_==own_) ++cursor_;
        if (cursor_>=broadcast_) {
            if (cancel()) done();
            return;
        }
        auto ip=address(cursor_); const auto r=udp_->neighbor(udp_->context,listener_,CALC_NEIGHBOR_REQUEST,ip.bytes.data(),nullptr);
        if(!limited_ && now()>=progress_) {
            Line progress;progress.add("Checking ");progress.ip(ip);progress.add(" of ");progress.ip(address(broadcast_-1));
            status_.set_text(progress.view());progress_=now()+250000;
        }
        if (r==CALC_ERROR_WOULD_BLOCK) return;
        if (r!=CALC_OK && r!=CALC_ERROR_TIMEOUT) { cancel(); status_.set_text("ARP request failed - F1 to retry"); return; }
        if (r==CALC_OK) ++cursor_;
        next_send_=now()+(cursor_>=broadcast_ || (cursor_==own_ && own_+1==broadcast_) ? 600000:24000);
    }
    void done() {
        const bool common_finished=job_==Job::common_ports;
        job_=Job::idle;
        if (limited_) status_.set_text("Results full - partial list");
        else if(common_finished) status_.set_text(open_count_?"8 common TCP ports checked":"No reply on 8 common TCP ports");
        else if (page_==Page::services) status_.set_text(open_count_?"Service check complete":"No tested TCP ports responded");
        else if (filtered_ && !match_count_) status_.set_text("No connections accepted on this port");
        else if(!browsing_) status_.set_text("Complete - update OS for service names");
        else if(browser.full()) status_.set_text("Complete - partial service names");
        else status_.set_text("Complete - listening for BOOTP");
    }
    void poll_tcp() {
        if (stream_) {
            CalcTcpStreamStatus s{}; s.struct_size=sizeof(s);
            const auto r=tcp_->status(tcp_->context,stream_,&s);
            if (r==CALC_OK && s.state==CALC_TCP_STREAM_CONNECTING) return;
            if (r==CALC_OK && (s.state==CALC_TCP_STREAM_CONNECTED || s.state==CALC_TCP_STREAM_PEER_CLOSED)) {
                if(target_port_==631 || target_port_==9100 || target_port_==445) {
                    Observation service{};service.address=target_;service.service.port=target_port_;
                    service.service.flags=observation_port_probe;
                    std::size_t device{},index{};
                    static_cast<void>(inventory.observe(service,device,index));
                }
                if (job_==Job::find_port) {
                    std::size_t index{}; static_cast<void>(inventory.observe_device(target_,{},0,index));
                    if (match_count_<matches_.size()) matches_[match_count_++]=target_;
                    else record(CALC_ERROR_NO_SPACE);
                } else if (std::find(open_ports_.begin(), open_ports_.begin()+open_count_, target_port_)==open_ports_.begin()+open_count_) {
                    if (open_count_==open_ports_.size()) record(CALC_ERROR_NO_SPACE);
                    else open_ports_[open_count_++]=target_port_;
                }
                rebuild();
            }
            if (!close_stream()) { job_=Job::idle; status_.set_text("Close failed - exit and reopen"); }
            return;
        }
        if (job_==Job::find_port && cursor_==own_) ++cursor_;
        const auto limit=job_==Job::find_port?broadcast_:job_==Job::common_ports?static_cast<unsigned>(std::size(common)):range_end_+1;
        if (cursor_>=limit) { done(); return; }
        target_=job_==Job::find_port?address(cursor_):selected_ip_;
        target_port_=job_==Job::find_port?port_:job_==Job::common_ports?common[cursor_].port:static_cast<std::uint16_t>(cursor_);
        ++cursor_;
        if (!local(target_)) return;
        if (job_!=Job::find_port) {
            const auto* d=selected();
            if (!d || d->address!=target_) { job_=Job::idle; status_.set_text("Device address changed - reopen details"); return; }
        }
        if (!limited_ && now()>=progress_) {
            Line msg; msg.add("Checking "); msg.ip(target_); msg.add(" TCP "); msg.number(target_port_);
            status_.set_text(msg.view()); progress_=now()+250000;
        }
        CalcTcpStreamOpenRequest request{}; request.struct_size=sizeof(request); request.port=target_port_;
        request.flags=interface_==CALC_NETWORK_INTERFACE_WIFI?CALC_TCP_OPEN_WIFI_ONLY:CALC_TCP_OPEN_ETHERNET_ONLY;
        request.timeout_milliseconds=650;
        std::copy_n(target_.bytes.begin(),4,request.ipv4_address);
        auto r=tcp_->open(tcp_->context,&request,&stream_);
        if (r!=CALC_OK && r!=CALC_ERROR_TIMEOUT) { job_=Job::idle; status_.set_text("TCP unavailable - check connection"); }
    }
    void poll() {
        if (job_==Job::joining) { if (now()>=next_send_) begin_discovery();return; }
        if (listener_) receive_datagram();
        if(listener_ && browsing_) browser.tick(now(),[&](std::span<const std::uint8_t> q) {
            const CalcUdpEndpoint group{{224,0,0,251},5353,0};
            return udp_->send(udp_->context,listener_,&group,q.data(),static_cast<std::uint32_t>(q.size()));
        });
        if (job_==Job::neighbors) poll_neighbors();
        else if (job_!=Job::idle) poll_tcp();
    }
    void dialog() {
        if (job_==Job::joining || !listener_ || !tcp_) {status_.set_text("Wait for a configured interface");return;}
        if (page_==Page::services && (!selected() || !local(selected()->address))) {
            status_.set_text("Device needs an on-link IPv4 address"); return;
        }
        if (!cancel()) return;
        origin_=page_; last_.set_visible(origin_==Page::services);
        static_cast<void>(first_.assign(origin_==Page::services?"1":""));
        static_cast<void>(last_.assign("1024"));
        change_page(Page::port); static_cast<void>(entry_.focus(4)); status_.set_text("");
    }
    void submit() {
        const auto first=port_value(first_.text()), last=origin_==Page::services?port_value(last_.text()):first;
        if (!first || last<first) {status_.set_text("Enter ports 1-65535 in ascending order");return;}
        if (!listener_) {status_.set_text("Network lost - Escape then F1");return;}
        if (origin_==Page::devices) {
            port_=first; filtered_=true; limited_=false; follow_row_=false; match_count_=0; cursor_=network_+1; job_=Job::find_port;
        } else { open_count_=0; cursor_=first; range_end_=last; job_=Job::range; }
        progress_=0; change_page(origin_); status_.set_text("Checking TCP ports");
    }
    bool input(const CalcInputEvent& e) {
        if (page_==Page::interfaces) {
            const auto action=picker_.handle(e).action;
            if (action==Action::activated) {
                interface_chosen_=true;
                interface_=interfaces_.selected_index()==1?CALC_NETWORK_INTERFACE_WIFI:CALC_NETWORK_INTERFACE_ETHERNET;
                refresh();
            } else if (action==Action::cancelled) {
                if (!interface_chosen_) return false;
                change_page(Page::devices);
            }
            return true;
        }
        if(page_==Page::label) {
            const auto action=label_form_.handle(e).action;
            if(action==Action::cancelled) { change_page(Page::services);status_.set_text("Label unchanged"); }
            if(action==Action::activated) {
                const auto r=names_.set(selected_mac_,label_.text());
                if(r==CALC_OK) {change_page(Page::services);status_.set_text("Label saved");}
                else status_.set_text(r==CALC_ERROR_INVALID_ARGUMENT?"Use up to 24 printable ASCII characters":
                                      r==CALC_ERROR_NO_SPACE?"Label storage full":"Label storage unavailable");
            }
            return true;
        }
        if (e.type==CALC_INPUT_EVENT_KEY_DOWN) {
            if(page_==Page::services && e.key==CALC_KEY_FUNCTION_4) {
                if(selected_mac_==decltype(selected_mac_){}) {status_.set_text("A MAC address is needed to save a label");return true;}
                if (!cancel()) return true;
                static_cast<void>(label_.assign(names_.get(selected_mac_)));
                change_page(Page::label);status_.set_text("Enter saves   Esc cancels");return true;
            }
            if (page_==Page::devices && e.key==CALC_KEY_FUNCTION_3) {
                interfaces_.set_selected(interface_==CALC_NETWORK_INTERFACE_WIFI?1:0);
                change_page(Page::interfaces);return true;
            }
            if (e.key==CALC_KEY_BACK) {
                if (page_==Page::port) { change_page(origin_); status_.set_text("Port check cancelled"); return true; }
                const bool stopping=job_!=Job::idle;
                if (!cancel()) return true;
                if (stopping) { status_.set_text("Scan stopped - results retained"); return true; }
                if (page_==Page::services) { change_page(Page::devices); status_.set_text("Device list"); return true; }
                if (filtered_) { filtered_=false; change_page(Page::devices); status_.set_text("Device list"); return true; }
                return false;
            }
            if (page_!=Page::port && e.key==CALC_KEY_MENU) { refresh(); return true; }
            if (page_!=Page::port && e.key==CALC_KEY_FUNCTION_2) { dialog(); return true; }
        }
        if (page_==Page::port) {
            auto event=entry_.handle(e);
            if (event.action==Action::activated && (event.control_id==6 || event.control_id==5 ||
                (event.control_id==4 && origin_==Page::devices))) submit();
            return true;
        }
        if(page_==Page::devices && row_count_ && e.type==CALC_INPUT_EVENT_KEY_DOWN &&
           (e.key==CALC_KEY_DOWN || e.key==CALC_KEY_UP)) follow_row_=true;
        const auto event=view_.handle(e);
        if(page_==Page::devices && row_count_) device_selection_=list_.selected_index();
        if (page_==Page::devices && event.action==Action::activated && row_count_) {
            follow_row_=true;
            const auto row=list_.selected_index();
            const auto* d=inventory.device(row_keys_[row].index);
            if (!d && !filtered_) return true;
            if (!cancel()) return true;
            selected_ip_=row_keys_[row].ip; selected_mac_=row_keys_[row].mac;
            uncached_.address=selected_ip_; open_count_=0;
            if (filtered_) open_ports_[open_count_++]=port_;
            change_page(Page::services);
            if (local(selected_ip_) && tcp_) {job_=Job::common_ports;cursor_=0;progress_=0;status_.set_text("Checking 8 common TCP ports");}
            else status_.set_text("No address available for TCP checks");
        }
        return true;
    }
    CalcResult draw() {
        if (full_) {
            canvas_.clear(background);
            canvas_.text(8,8,page_==Page::devices?"Network Scanner":page_==Page::services?"Device profile":page_==Page::label?"Device label":
                          page_==Page::interfaces?"Network interface":"TCP port scan",accent,2);
            if (page_==Page::port) {
                canvas_.text(8,75,origin_==Page::devices?"Find this port on the selected subnet":"First port on selected device",0xffffff);
                if (origin_==Page::services) canvas_.text(8,143,"Last port (inclusive)",0xffffff);
            } else if (page_==Page::label) canvas_.text(8,62,"Local name (blank removes it)",0xffffff);
            else if (page_==Page::interfaces) canvas_.text(8,170,"Select an interface and press Enter",0xffffff);
            else canvas_.text(8,265,page_==Page::devices?
                "Enter Details   F1 Refresh   F2 Ports   F3 Interface":"Esc Devices   F2 Port range   F4 Label",0xffffff);
        }
        if(page_==Page::services && (full_ || icon_!=painted_icon_)) {
            constexpr std::array<CalcColor,3> colors{background,CALC_COLOR_RGB(118,209,229),accent};
            const auto r=canvas_.indexed4(286,5,24,24,colors,scanner::icons[static_cast<unsigned>(icon_)]);
            if(r!=CALC_OK) return r;
            painted_icon_=icon_;
        }
        auto r=page_==Page::interfaces?(full_?picker_.draw(canvas_):picker_.draw_updates(canvas_,background)):
               page_==Page::label?(full_?label_form_.draw(canvas_):label_form_.draw_updates(canvas_,background)):
               page_==Page::port?(full_?entry_.draw(canvas_):entry_.draw_updates(canvas_,background)):
                                   (full_?view_.draw(canvas_):view_.draw_updates(canvas_,background));
        full_=false; return r==CALC_OK?canvas_.present():r;
    }
    const CalcApi* api_; calc::sdk::Canvas canvas_; const CalcUdpApi* udp_; const CalcTcpStreamApi* tcp_;
    scanner::Labels names_;
    CalcUdpHandle listener_{}; CalcTcpStreamHandle stream_{}; Page page_{Page::interfaces},origin_{Page::devices};
    scanner::Icon icon_{},painted_icon_{};
    bool interface_chosen_{},browsing_{};
    Job job_{Job::idle}; bool raw_{},full_{true},filtered_{},limited_{};
    unsigned interface_{CALC_NETWORK_INTERFACE_ETHERNET}; std::uint64_t join_deadline_{};
    std::uint32_t own_{},gateway_{},network_{},broadcast_{},cursor_{},range_end_{};
    std::uint16_t port_{},target_port_{}; std::uint64_t progress_{},next_send_{};
    Ipv4Address selected_ip_{},target_{}; std::array<std::uint8_t,6> selected_mac_{};
    Device uncached_{};
    std::array<Ipv4Address,maximum_devices> matches_{}; std::size_t match_count_{},row_count_{};
    std::array<std::uint8_t,calc::mdns::maximum_ipv4_udp_payload> packet_{};
    struct RowKey { Ipv4Address ip{}; std::array<std::uint8_t,6> mac{}; std::size_t index{}; };
    std::array<RowKey,maximum_devices> row_keys_{};
    bool follow_row_{};
    std::size_t device_selection_{};
    std::array<std::uint16_t,64> open_ports_{}; std::size_t open_count_{};
    // Hostname, BOOTP evidence, and all retained open ports can coexist in a profile.
    static constexpr std::size_t row_capacity=std::max(maximum_devices,66+maximum_services_per_device);
    std::array<Line,row_capacity> rows_{}; std::array<std::string_view,row_capacity> labels_{};
    calc::ui::ListBox list_{1,{8,64,304,192}};
    static constexpr std::array<std::string_view,2> interface_names_{"W5500 Ethernet","Wi-Fi"};
    calc::ui::ListBox interfaces_{7,{8,56,304,96}}; calc::ui::Form<1> picker_;
    picoos::terminal_ui::TextLine<> identity_{2,{8,48,304,14},0xffffff,background},status_{3,{8,291,304,18},0xffffff,background};
    picoos::terminal_ui::TextLine<> profile_name_{8,{8,31,304,14},accent,background},evidence_{9,{8,67,304,14},0xffffff,background};
    calc::ui::TextBox<25> label_{10,{8,80,304,28},""}; calc::ui::Form<2> label_form_;
    calc::ui::TextBox<6> first_{4,{8,93,304,28},""},last_{5,{8,162,304,28},""};
    calc::ui::Button scan_{6,{8,215,304,32},"Scan"};
    calc::ui::Form<5> view_; calc::ui::Form<4> entry_;
};
}
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,const CalcLaunchInfo* launch) {
    if (!launch || !calc::sdk::compatible(api,CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT,28))
        return CALC_ERROR_INCOMPATIBLE_ABI;
    if (initialized_marker!=0x4e53434e) return CALC_ERROR_IO;
    Scanner app(api); return app.run((launch->flags&CALC_LAUNCH_FLAG_AUTOMATED_TEST)!=0);
}
