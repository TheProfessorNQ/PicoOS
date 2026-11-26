#include <calc/bootp.hpp>
#include "../../common/text_line.hpp"
#include <calc/cpp.hpp>
#include <calc/ui.hpp>


namespace {
// Exercise the package's initialized RAM segment on every launch.
volatile std::uint32_t initialized_marker = 0x424f4f54U;
constexpr auto background=CALC_COLOR_RGB(9,13,25);
class App {
public:
    explicit App(const CalcApi* api):api_(api),canvas_(api->display),udp_(calc_udp_is_available(api)?api->udp:nullptr){}
    ~App(){stop();}
    CalcResult run(const CalcLaunchInfo& launch){
        static_cast<void>(mask_.assign("255.255.255.0"));
        static_cast<void>(gateway_.assign("0.0.0.0"));
        static_cast<void>(dns_.assign("0.0.0.0"));
        list_form_.add(start_);list_form_.add(devices_);list_form_.add(edit_);list_form_.add(status_);
        edit_form_.add(ip_);edit_form_.add(mask_);edit_form_.add(gateway_);edit_form_.add(dns_);edit_form_.add(assign_);edit_form_.add(cancel_);edit_form_.add(status_);
        status_.set_text(udp_?"START LISTENING ON ETHERNET":"ETHERNET UDP SERVICE UNAVAILABLE");start_.set_enabled(udp_!=nullptr);
        edit_.set_enabled(false);
        if(launch.flags&CALC_LAUNCH_FLAG_AUTOMATED_TEST)return paint();
        for(;;){
            poll();CalcInputEvent event{};event.struct_size=sizeof(event);
            const auto r=api_->input->poll_event(api_->input->context,&event);
            if(r==CALC_ERROR_EXIT_REQUESTED)return CALC_OK;
            if(r!=CALC_OK && r!=CALC_ERROR_WOULD_BLOCK)return r;
            if(r==CALC_OK){
                const auto e=editing_?edit_form_.handle(event):list_form_.handle(event);
                if(e.action==calc::ui::Action::cancelled){if(editing_)page(false);else return CALC_OK;}
                if(e.action==calc::ui::Action::activated){
                    if(e.control_id==1){if(handle_)stop();else start();}
                    if((e.control_id==2 || e.control_id==3) && count_){selected_=devices_.selected_index();page(true);}
                    if(e.control_id==14)assign();
                    if(e.control_id==15)page(false);
                }
            }
            const auto drawn=paint();if(drawn!=CALC_OK)return drawn;
            api_->core->sleep_milliseconds(api_->core->context,10);
        }
    }
private:
    void page(bool edit){editing_=edit;full_=true;if(edit)static_cast<void>(edit_form_.focus(10));}
    void start(){
        info_={};info_.struct_size=sizeof(info_);auto r=udp_->query(udp_->context,CALC_NETWORK_INTERFACE_ETHERNET,&info_);
        if(r!=CALC_OK || !info_.linked || !info_.configured){status_.set_text("SET ETHERNET ADDRESS / CHECK CABLE");return;}
        r=udp_->open(udp_->context,CALC_NETWORK_INTERFACE_ETHERNET,67,&handle_);
        if(r!=CALC_OK){status_.set_text("CANNOT OPEN UDP 67");return;}
        start_.set_text("Stop listening");status_.set_text("LISTENING - POWER ON TARGET DEVICE");
        edit_.set_enabled(count_!=0);
    }
    void stop(){
        if(handle_){static_cast<void>(udp_->close(udp_->context,handle_));handle_=0;}
        assigned_=false;pending_=0;start_.set_text("Start listening");status_.set_text("STOPPED - ASSIGNMENT CLEARED");
        edit_.set_enabled(false);
    }
    void assign(){
        if(!handle_ || selected_>=count_){status_.set_text("START LISTENING FIRST");return;}
        bootp::Assignment value{};bootp::Ip server{};std::copy_n(info_.address,4,server.begin());
        if(!bootp::parse_ip(ip_.text(),value.ip) || !bootp::parse_ip(mask_.text(),value.mask) ||
           !bootp::parse_ip(gateway_.text(),value.gateway) || !bootp::parse_ip(dns_.text(),value.dns)){
            status_.set_text("CHECK IP / MASK / GATEWAY / DNS");return;
        }
        if(value.ip==server){status_.set_text("TARGET IP MUST DIFFER FROM CALC IP");return;}
        if((bootp::number(value.ip)&bootp::number(value.mask))!=(bootp::number(server)&bootp::number(value.mask))){
            status_.set_text("TARGET MUST MATCH CALC ETHERNET SUBNET");return;
        }
        if(!bootp::valid(value,server)){status_.set_text("CHECK IP / MASK / GATEWAY / DNS");return;}
        assignment_=value;assigned_mac_=requests_[selected_].mac;assigned_=true;
        queue(requests_[selected_],true);page(false);
    }
    void queue(const bootp::Request& request,bool explicit_assignment=false){
        bootp::Ip server{};std::copy_n(info_.address,4,server.begin());
        const auto n=bootp::reply(request,assignment_,server,tx_);
        if(n){
            pending_peer_={{255,255,255,255},68,0};
            if(std::any_of(request.header.begin()+12,request.header.begin()+16,[](auto b){return b!=0;}))
                std::copy_n(request.header.begin()+12,4,pending_peer_.address);
            pending_=static_cast<std::uint32_t>(n);deadline_=now()+5000000;
            // Retransmissions are routine; retain the last successful status
            // instead of flashing SENDING/REPLY SENT for every request.
            if(explicit_assignment)status_.set_text("SENDING SELECTED DEVICE REPLY");
        }
        else status_.set_text("WAITING FOR TARGET'S NEXT REQUEST");
    }
    std::uint64_t now()const{return api_->core->monotonic_microseconds(api_->core->context);}
    void poll(){
        if(!handle_)return;
        if(pending_){
            const auto r=udp_->send(udp_->context,handle_,&pending_peer_,tx_.data(),pending_);
            if(r==CALC_OK){pending_=0;status_.set_text("REPLY SENT - VERIFY TARGET ADDRESS");}
            else if(r!=CALC_ERROR_WOULD_BLOCK || now()>deadline_){stop();status_.set_text("SEND FAILED - LISTENER STOPPED");return;}
        }
        CalcUdpEndpoint peer{};std::uint32_t n{};
        const auto r=udp_->receive(udp_->context,handle_,&peer,rx_.data(),static_cast<std::uint32_t>(rx_.size()),&n);
        if(r==CALC_ERROR_WOULD_BLOCK || r==CALC_ERROR_NO_SPACE)return;
        if(r!=CALC_OK){stop();status_.set_text("NETWORK LOST - START AGAIN");return;}
        bootp::Request request{};if(peer.port!=68 || !bootp::parse({rx_.data(),n},request))return;
        if(std::equal(request.mac.begin(),request.mac.end(),info_.mac))return;
        if(request.type==4 || request.type==7){
            if(assigned_ && request.mac==assigned_mac_ && request.has_server &&
               std::equal(request.server.begin(),request.server.end(),info_.address)){
                assigned_=false;pending_=0;
                status_.set_text(request.type==4?"TARGET DECLINED - ASSIGNMENT CLEARED":"TARGET RELEASED - ASSIGNMENT CLEARED");
            }
            return;
        }
        std::size_t slot=0;while(slot<count_ && requests_[slot].mac!=request.mac)++slot;
        if(slot==count_){
            if(count_==requests_.size()){status_.set_text("DEVICE LIST FULL (12)");return;}
            ++count_;const auto& m=request.mac;
            constexpr char hex[]="0123456789ABCDEF";
            for(unsigned i=0;i<6;++i){names_[slot][3*i]=hex[m[i]>>4];names_[slot][3*i+1]=hex[m[i]&15];names_[slot][3*i+2]=i==5?0:':';}
            rows_[slot]=names_[slot].data();devices_.set_items({rows_.data(),count_});
            edit_.set_enabled(true);
        }
        requests_[slot]=request;
        if(assigned_ && request.mac==assigned_mac_ && !pending_)queue(request);
    }
    CalcResult paint(){
        if(full_){
            canvas_.clear(background);canvas_.text(8,10,editing_?"ASSIGN SELECTED DEVICE":"BOOTP ADDRESS ASSIGNMENT",CALC_COLOR_RGB(34,211,238));
            if(editing_){
                canvas_.text(8,32,names_[selected_].data(),CALC_COLOR_RGB(251,191,36));
                canvas_.text(8,59,"IP address",0xffffff);canvas_.text(8,101,"Subnet mask",0xffffff);
                canvas_.text(8,143,"Gateway (0.0.0.0 = none)",0xffffff);canvas_.text(8,185,"DNS (0.0.0.0 = none)",0xffffff);
            }else{
                canvas_.text(8,32,"W5500 ETHERNET / UDP 67",0xffffff);
                canvas_.text(8,252,"ONLY SELECTED MAC RECEIVES AN ADDRESS",0xffffff);
                canvas_.text(8,270,"NO PERMANENT MAC TABLE / F10 EXIT",0xffffff);
            }
        }
        auto r=editing_?(full_?edit_form_.draw(canvas_):edit_form_.draw_updates(canvas_,background)):
            (full_?list_form_.draw(canvas_):list_form_.draw_updates(canvas_,background));
        full_=false;return r==CALC_OK?canvas_.present():r;
    }
    const CalcApi* api_;calc::sdk::Canvas canvas_;const CalcUdpApi* udp_;
    CalcUdpHandle handle_{};CalcUdpInterface info_{};
    CalcUdpEndpoint pending_peer_{};
    std::array<bootp::Request,12> requests_{};std::array<std::array<char,24>,12> names_{};std::array<std::string_view,12> rows_{};
    std::size_t count_{},selected_{};bool full_{true},editing_{},assigned_{};
    bootp::Mac assigned_mac_{};bootp::Assignment assignment_{};
    std::array<std::uint8_t,1024> rx_{};std::array<std::uint8_t,576> tx_{};std::uint32_t pending_{};std::uint64_t deadline_{};
    calc::ui::Button start_{1,{8,54,304,28},"Start listening"},edit_{3,{8,216,304,28},"Assign selected device"};
    calc::ui::ListBox devices_{2,{8,88,304,120}};
    picoos::terminal_ui::TextLine<> status_{20,{8,292,304,20},0xffffff,background};
    calc::ui::TextBox<16> ip_{10,{8,72,304,25},""},mask_{11,{8,114,304,25},"255.255.255.0"},gateway_{12,{8,156,304,25},"0.0.0.0"},dns_{13,{8,198,304,25},"0.0.0.0"};
    calc::ui::Button assign_{14,{8,240,148,28},"Assign / respond"},cancel_{15,{164,240,148,28},"Cancel"};
    calc::ui::Form<4> list_form_;calc::ui::Form<7> edit_form_;
};
}
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,const CalcLaunchInfo* launch){
    if(!calc::sdk::compatible(api,CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT,22) || !launch)return CALC_ERROR_INCOMPATIBLE_ABI;
    if(initialized_marker != 0x424f4f54U)return CALC_ERROR_IO;
    App app(api);return app.run(*launch);
}
