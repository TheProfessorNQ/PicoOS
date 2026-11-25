#include "check.hpp"
#include "../../common/text_line.hpp"

namespace {
volatile std::uint32_t initialized_marker=0x534d4e31U;
constexpr auto background=CALC_COLOR_RGB(8,12,22);
constexpr const char* phases[]{"FILL RAM","CONNECT","RAM / TCP","VERIFY RAM","COMPLETE"};
struct Text {
    std::array<char,96> bytes{};std::size_t size{};
    void add(std::string_view text){for(char c:text)if(size+1<bytes.size())bytes[size++]=c;bytes[size]=0;}
    void number(std::uint32_t value){std::array<char,10> digits{};std::size_t n{};do{digits[n++]=static_cast<char>('0'+value%10U);value/=10U;}while(value);while(n){char c=digits[--n];add({&c,1});}}
    void result(CalcResult value){if(value<0)add("-");number(value<0?0U-static_cast<std::uint32_t>(value):static_cast<std::uint32_t>(value));}
};
class App {
public:
    explicit App(const CalcApi* api):api_(api),canvas_(api->display){}
    std::uint64_t milliseconds() const {return api_->core->monotonic_microseconds(api_->core->context)/1000U;}
    void wait() const {api_->core->sleep_milliseconds(api_->core->context,1);}
    CalcResult poll(shared_check::Phase phase,std::uint32_t offset) {
        CalcInputEvent event{};event.struct_size=sizeof(event);
        const auto r=api_->input->poll_event(api_->input->context,&event);
        if(r==CALC_ERROR_EXIT_REQUESTED || (r==CALC_OK && event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_BACK))return CALC_ERROR_EXIT_REQUESTED;
        if(r!=CALC_OK && r!=CALC_ERROR_WOULD_BLOCK)return r;
        const auto percent=offset*100U/shared_check::length;
        if(phase!=last_phase_ || percent!=last_percent_) {
            last_phase_=phase;last_percent_=percent;
            Text text;text.add(phases[static_cast<unsigned>(phase)]);text.add(" ");text.number(percent);text.add("%");
            status_.set_text(text.bytes.data());
            const auto drawn=form_.draw_updates(canvas_,background);
            if(drawn!=CALC_OK)return drawn;
            return canvas_.present();
        }
        return CALC_OK;
    }
    CalcResult run(bool preview) {
        form_.add(start_);form_.add(exit_);form_.add(status_);form_.focus(1);
        calc::sdk::BufferedMemory available_memory(api_);calc::sdk::TcpStream available_tcp(api_);
        CalcBufferedMemoryInfo info{};
        const bool memory_ready=available_memory.query(info)==CALC_OK && info.state==CALC_BUFFERED_MEMORY_AVAILABLE;
        const bool ready=memory_ready && available_tcp.valid();
        status_.set_text(!memory_ready?"ENABLE RESTRICTED SHARED PROFILE":!available_tcp.valid()?"ETHERNET SERVICE UNAVAILABLE":"READY - EXPLICIT LAB TEST ONLY");
        start_.set_enabled(ready);if(!ready)form_.focus(2);
        auto r=canvas_.clear(background);
        if(r==CALC_OK)r=canvas_.text(12,20,"MEMORY + ETHERNET",CALC_COLOR_RGB(16,108,255),2);
        if(r==CALC_OK)r=canvas_.text(12,60,"PC adapter: 192.168.50.1:19000",0xffffff);
        if(r==CALC_OK)r=canvas_.text(12,80,"Calc Ethernet: 192.168.50.2",0xffffff);
        if(r==CALC_OK)r=canvas_.text(12,104,"Start the PC --pattern listener first.",0xffffff);
        if(r==CALC_OK)r=canvas_.text(12,124,"Leased RAM only; 65537 bytes each way.",0xffffff);
        if(r==CALC_OK)r=canvas_.text(12,270,"ESC/F10 cancels. No automatic retries.",0xffffff);
        if(r==CALC_OK)r=form_.draw(canvas_);
        if(r==CALC_OK)r=canvas_.present();
        if(r!=CALC_OK)return r;
        if(preview)return CALC_OK; // Automated UI probes never start a network job.
        for(;;) {
            CalcInputEvent event{};event.struct_size=sizeof(event);
            r=api_->input->poll_event(api_->input->context,&event);
            if(r==CALC_ERROR_EXIT_REQUESTED)return CALC_OK;
            if(r!=CALC_OK && r!=CALC_ERROR_WOULD_BLOCK)return r;
            if(r==CALC_OK) {
                const auto action=form_.handle(event);
                if(action.action==calc::ui::Action::cancelled ||
                    (action.action==calc::ui::Action::activated && action.control_id==2))return CALC_OK;
                if(action.action==calc::ui::Action::activated && action.control_id==1) {
                    start_.set_enabled(false);
                    calc::sdk::BufferedMemory memory(api_);calc::sdk::TcpStream tcp(api_);
                    const auto report=shared_check::run(memory,tcp,*this);
                    Text text;text.add("shared_memory_network result=");text.result(report.result);
                    text.add(" cleanup=");text.result(report.cleanup);text.add(" phase=");text.number(static_cast<unsigned>(report.phase));
                    text.add(" offset=");text.number(report.offset);
                    api_->core->log(api_->core->context,report.result==CALC_OK?CALC_LOG_INFO:CALC_LOG_ERROR,text.bytes.data(),text.size);
                    if(report.result==CALC_ERROR_EXIT_REQUESTED)return CALC_OK;
                    Text shown;shown.add(report.result==CALC_OK?"PASS - 65537 BYTES BOTH WAYS":"FAILED ");
                    if(report.result!=CALC_OK){shown.result(report.result);shown.add(" AT ");shown.add(phases[static_cast<unsigned>(report.phase)]);}
                    status_.set_text(shown.bytes.data());form_.focus(2);
                }
            }
            r=form_.draw_updates(canvas_,background);if(r!=CALC_OK)return r;
            r=canvas_.present();if(r!=CALC_OK)return r;
            api_->core->sleep_milliseconds(api_->core->context,10);
        }
    }
private:
    const CalcApi* api_;calc::sdk::Canvas canvas_;
    calc::ui::Button start_{1,{12,206,144,28},"Start test"},exit_{2,{164,206,144,28},"Exit"};
    picoos::terminal_ui::TextLine<> status_{3,{12,164,296,20},0xffffff,background};
    calc::ui::Form<3> form_;
    shared_check::Phase last_phase_{shared_check::Phase::complete};std::uint32_t last_percent_{101};
};
}
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,const CalcLaunchInfo* launch) {
    constexpr auto required=CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT;
    if(!launch || !calc::sdk::compatible(api,required) || !api->core || !api->input || !api->display ||
        !api->core->monotonic_microseconds || !api->core->sleep_milliseconds || !api->core->log)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    if(initialized_marker!=0x534d4e31U)return CALC_ERROR_IO;
    // No network side effect from a generic automated app-launch probe.
    App app(api);return app.run((launch->flags&CALC_LAUNCH_FLAG_AUTOMATED_TEST)!=0U);
}
