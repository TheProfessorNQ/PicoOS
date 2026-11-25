#include "app/smb_directory_raw.hpp"
#include <calc/directory_page.hpp>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

struct smb2_context {};
struct smb2_pdu { int operation{};smb2_command_cb callback{};void* data{}; };
namespace {
void check(bool value,const char* message){if(!value){std::cerr<<message<<'\n';std::exit(1);}}
using Bytes=std::vector<std::uint8_t>;
std::vector<Bytes> packets;
smb2_pdu request;bool queued{},destroyed{};std::size_t cursor{};
int fail_operation{},cancel_wait{},waits{},opens{},closes{},aborts{};
CalcResult wait_error=CALC_ERROR_CANCELLED;
void put32(Bytes& b,std::size_t p,std::uint32_t v){for(unsigned j=0;j<4;++j)b[p+j]=static_cast<std::uint8_t>(v>>(8*j));}
Bytes record(std::u16string_view name,bool dir=false){
    Bytes b((80+name.size()*2+7)&~std::size_t(7));
    put32(b,40,123);put32(b,56,dir?0x10:0x20);put32(b,60,static_cast<std::uint32_t>(name.size()*2));
    for(std::size_t j=0;j<name.size();++j){b[80+2*j]=static_cast<std::uint8_t>(name[j]);b[81+2*j]=static_cast<std::uint8_t>(name[j]>>8);}
    return b;
}
void append(Bytes& batch,Bytes entry){
    // Link the previous last record to this one.
    if(!batch.empty()){
        std::size_t p=0;while(calc::app::smb_directory::u32(batch,p))p+=calc::app::smb_directory::u32(batch,p);
        put32(batch,p,static_cast<std::uint32_t>(batch.size()-p));
    }
    batch.insert(batch.end(),entry.begin(),entry.end());
}
void reset(){queued=destroyed=false;cursor=0;fail_operation=cancel_wait=waits=opens=closes=aborts=0;wait_error=CALC_ERROR_CANCELLED;}
smb2_pdu* command(int op,smb2_command_cb cb,void* data){
    check(!queued && !destroyed,"command after abort or overlapping PDU");
    if(fail_operation==op)return nullptr;
    request={op,cb,data};return &request;
}
struct Listed {
    enum class Kind{directory,file};
    Kind kind{};std::array<char,161> name{};std::size_t length{};
    std::string_view view()const{return {name.data(),length};}
};
CalcResult page(std::size_t offset,std::span<Listed> output,std::size_t& count,bool& more,
                calc::directory_page::Cursor<Listed>* continuation=nullptr){
    smb2_context context;
    return calc::directory_page::read(output,offset,count,more,[&](auto visit){
        return calc::app::smb_directory::scan(&context,"Browse/Nested",[&](const auto& e){
            Listed value{e.directory?Listed::Kind::directory:Listed::Kind::file,e.name,e.length};visit(value);
        },[&](const auto& pending)->CalcResult{
            check(queued,"wait without queued operation");++waits;
            if(cancel_wait==waits)return wait_error;
            queued=false;
            if(request.operation==1){
                ++opens;cursor=0;smb2_create_reply reply{};reply.file_id[0]=0x5a;
                request.callback(&context,0,&reply,request.data);
            }else if(request.operation==2){
                if(cursor==packets.size())request.callback(&context,static_cast<int>(SMB2_STATUS_NO_MORE_FILES),nullptr,request.data);
                else {auto& bytes=packets[cursor++];smb2_query_directory_reply reply{};
                    reply.output_buffer=bytes.data();reply.output_buffer_length=static_cast<std::uint32_t>(bytes.size());
                    request.callback(&context,0,&reply,request.data);}
            }else{++closes;request.callback(&context,0,nullptr,request.data);}
            check(pending.complete,"callback did not complete");return pending.status?CALC_ERROR_IO:CALC_OK;
        },[&]{
            ++aborts;destroyed=true;
            if(queued){queued=false;request.callback(&context,static_cast<int>(SMB2_STATUS_CANCELLED),nullptr,request.data);}
        },[]{return destroyed?CALC_ERROR_INVALID_STATE:CALC_OK;});
    },continuation);
}
}
extern "C" {
int nterror_to_errno(std::uint32_t){return EIO;}
void smb2_queue_pdu(smb2_context*,smb2_pdu*){check(!queued,"double queue");queued=true;}
smb2_pdu* smb2_cmd_create_async(smb2_context*,smb2_create_request* req,smb2_command_cb cb,void* data){
    check(std::string_view(req->name)=="Browse/Nested" && req->create_options==SMB2_FILE_DIRECTORY_FILE,"wrong directory open");
    return command(1,cb,data);
}
smb2_pdu* smb2_cmd_query_directory_async(smb2_context*,smb2_query_directory_request* req,smb2_command_cb cb,void* data){
    check(req->output_buffer_length==4096 && req->file_id[0]==0x5a &&
        req->file_information_class==SMB2_FILE_ID_FULL_DIRECTORY_INFORMATION,"query not bounded or wrong handle");
    return command(2,cb,data);
}
smb2_pdu* smb2_cmd_close_async(smb2_context*,smb2_close_request* req,smb2_command_cb cb,void* data){
    check(req->file_id[0]==0x5a,"close wrong handle");return command(3,cb,data);
}
}
int main(){
    using namespace calc::app::smb_directory;
    std::vector<Entry> decoded;
    auto decode_one=[&](const Bytes& b){decoded.clear();return decode(b,[&](auto e){decoded.push_back(e);});};
    check(decode_one(record(u"a\u00b1\u2316\U0001f600.bin"))==CALC_OK && decoded.size()==1 &&
        decoded[0].view()=="a\xc2\xb1\xe2\x8c\x96\xf0\x9f\x98\x80.bin","Unicode/surrogate decoding");
    for(const auto name:{u".",u"..",u"a/b",u"a\\b"})check(decode_one(record(name))==CALC_OK && decoded.empty(),"unsafe name exposed");
    check(decode_one(record(std::u16string(200,u'x')))==CALC_OK && decoded.empty(),"oversize name truncated");
    check(decode_one(record(std::u16string(160,u'x')))==CALC_OK && decoded.size()==1 && decoded[0].length==160,"maximum name rejected");
    auto b=record(u"link");put32(b,56,0x410);check(decode_one(b)==CALC_OK && decoded.empty(),"reparse exposed");
    b=record(u"file");put32(b,60,0xffffffff);check(decode_one(b)==CALC_ERROR_IO,"overflow accepted");
    b=record(u"file");put32(b,0,8);check(decode_one(b)==CALC_ERROR_IO,"backward record accepted");
    b=record(u"file");put32(b,0,static_cast<std::uint32_t>(b.size()));check(decode_one(b)==CALC_ERROR_IO,"missing next record accepted");
    b=record(std::u16string(1,0xd800));check(decode_one(b)==CALC_ERROR_IO,"unpaired surrogate accepted");
    check(decode_one(Bytes(4097))==CALC_ERROR_IO,"oversized response accepted");
    check(decode_one(Bytes{})==CALC_ERROR_IO,"success-empty batch could loop forever");
    // More entries than the hardware failure directory; reverse server order,
    // many responses, and later sorted pages must not retain all names.
    Bytes batch;
    for(int i=259;i>=0;--i){
        char name[20]{};std::snprintf(name,sizeof(name),"File%03d",i);
        std::u16string unicode;for(char c:std::string_view(name))unicode.push_back(static_cast<char16_t>(c));
        auto entry=record(unicode);
        if(batch.size()+entry.size()>4096){packets.push_back(batch);batch.clear();}
        append(batch,entry);
    }
    packets.push_back(batch);
    std::array<Listed,8> out;std::size_t count{};bool more{};
    for(const std::size_t offset:{0U,8U,248U,256U,264U}){
        reset();check(page(offset,out,count,more)==CALC_OK,"multi-response sorted page failed");
        const auto expected=offset<260?std::min(std::size_t(8),260-offset):0;
        check(count==expected && more==(offset+expected<260),"bad page count/more");
        for(std::size_t i=0;i<count;++i){char name[20]{};std::snprintf(name,sizeof(name),"File%03u",static_cast<unsigned>(offset+i));check(out[i].view()==name,"global sorting mismatch");}
        check(opens==closes && !aborts && !queued,"normal directory handle leak");
    }
    for(const int operation:{1,2,3}){
        reset();fail_operation=operation;check(page(0,out,count,more)==CALC_ERROR_OUT_OF_MEMORY &&
            count==0 && !more && aborts==1 && !queued,"allocation failure not cleaned up");
    }
    calc::directory_page::Cursor<Listed> continuation;
    for(std::size_t offset=0;offset<260;++offset){
        reset();
        check(page(offset,std::span(out).first(1),count,more,&continuation)==CALC_OK &&
            count==1 && opens==1 && closes==1 && !aborts,"sequential SMB page rescanned prefix");
        char name[20]{};std::snprintf(name,sizeof(name),"File%03u",static_cast<unsigned>(offset));
        check(out[0].view()==name,"sequential SMB ordering mismatch");
    }
    reset();cancel_wait=2;check(page(0,out,count,more)==CALC_ERROR_CANCELLED &&
        count==0 && !more && aborts==1 && !queued,"pending cancellation not cleaned up");
    reset();cancel_wait=3;wait_error=CALC_ERROR_TIMEOUT;
    check(page(0,out,count,more)==CALC_ERROR_TIMEOUT && count==0 && !more && aborts==1 && !queued,"partial page timeout leaked entries/callback");
    batch.clear();append(batch,record(u"z"));append(batch,record(u"b",true));append(batch,record(u"a"));
    packets={batch};reset();check(page(0,out,count,more)==CALC_OK && count==3 &&
        out[0].view()=="b" && out[1].view()=="a" && out[2].view()=="z","directories-first ordering");
    packets={Bytes(20)};reset();check(page(0,out,count,more)==CALC_ERROR_IO && aborts==1 && count==0,"malformed reply cleanup");
    packets.clear();reset();check(page(0,out,count,more)==CALC_OK && count==0 && !more && opens==closes,"empty directory close");
    std::cout<<"Bounded SMB raw directory: Unicode, malformed records, 260 entries/global paging, allocation failure and cancellation passed\n";
}
