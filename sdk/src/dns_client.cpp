#include <calc/dns_client.hpp>
#include <algorithm>
namespace calc::network::dns {
CalcResult Client::start(std::string_view name,const Address& server,std::uint16_t id,
                         std::uint16_t port,std::uint64_t now,std::uint32_t timeout){
    if(active_||owned_)return CALC_ERROR_RESOURCE_BUSY;
    if(!valid_name(name)||!(server[0]|server[1]|server[2]|server[3])||port<49152||
        timeout<100||timeout>30000||!io_.open||!io_.send||!io_.receive||!io_.close)return CALC_ERROR_INVALID_ARGUMENT;
    if(name.back()=='.')name.remove_suffix(1);
    name_={};std::copy(name.begin(),name.end(),name_.begin());server_=server;id_=id;port_=port;
    started_=now;timeout_=timeout;active_=true;opened_=sent_=false;attempts_=aliases_=0;
    result_=CALC_ERROR_WOULD_BLOCK;answer_={};return CALC_OK;
}
CalcResult Client::finish(CalcResult result){
    result_=result;active_=false;
    if(owned_){const auto closed=io_.close(io_.context);if(closed!=CALC_OK)return closed;owned_=opened_=false;}
    return result_;
}
CalcResult Client::cancel(){
    active_=false;result_=CALC_ERROR_INVALID_STATE;
    if(!owned_)return CALC_OK;
    const auto closed=io_.close(io_.context);if(closed==CALC_OK)owned_=opened_=false;
    return closed;
}
CalcResult Client::poll(std::uint64_t now,Address& address){
    address={};
    if(!active_){
        if(owned_){const auto closed=io_.close(io_.context);if(closed!=CALC_OK)return closed;owned_=opened_=false;}
        if(result_==CALC_OK)address=answer_;
        return result_;
    }
    if(now-started_>=timeout_)return finish(CALC_ERROR_TIMEOUT);
    if(!opened_){
        owned_=true;const auto r=io_.open(io_.context,port_);
        if(r==CALC_ERROR_WOULD_BLOCK)return r;
        if(r!=CALC_OK)return finish(r);
        opened_=true;
    }
    if(!sent_ || (attempts_<3 && now-sent_at_>=1000)){
        const auto length=query(name_.data(),id_,packet_);
        if(!length)return finish(CALC_ERROR_INVALID_ARGUMENT);
        const auto r=io_.send(io_.context,server_,std::span(packet_).first(length));
        if(r==CALC_ERROR_WOULD_BLOCK)return r;
        if(r!=CALC_OK)return finish(r);
        sent_=true;sent_at_=now;++attempts_;
    }
    Address from{};std::uint16_t port{};std::size_t length{};
    const auto r=io_.receive(io_.context,from,port,packet_,length);
    if(r==CALC_ERROR_WOULD_BLOCK)return r;
    if(r!=CALC_OK)return finish(r);
    if(length>packet_.size())return finish(CALC_ERROR_IO);
    if(from!=server_||port!=53)return CALC_ERROR_WOULD_BLOCK;
    Answer answer{};
    switch(response(std::span(packet_).first(length),id_,name_.data(),answer)){
        case Result::unrelated:case Result::malformed:return CALC_ERROR_WOULD_BLOCK;
        case Result::not_found:return finish(CALC_ERROR_NOT_FOUND);
        case Result::server_error:return finish(CALC_ERROR_IO);
        case Result::truncated:return finish(CALC_ERROR_UNSUPPORTED);
        case Result::alias:
            if(++aliases_>8)return finish(CALC_ERROR_IO);
            name_=answer.canonical;++id_;sent_=false;attempts_=0;return CALC_ERROR_WOULD_BLOCK;
        case Result::answer:
            answer_=answer.address;
            if(!(answer_[0]|answer_[1]|answer_[2]|answer_[3]))return finish(CALC_ERROR_NOT_FOUND);
            {const auto done=finish(CALC_OK);if(done==CALC_OK)address=answer_;return done;}
    }
    return finish(CALC_ERROR_IO);
}
}
