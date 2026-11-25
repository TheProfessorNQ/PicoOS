#pragma once
#include "app/smb_directory.hpp"
#include <smb2.h>
#include <libsmb2.h>
#include <libsmb2-raw.h>
#include <cerrno>
#include <cstring>

namespace calc::app::smb_directory {
struct Pending {
    bool complete{},end{};
    int status{};
    smb2_file_id id{};
    void* visitor{};
    void (*visit)(void*,const Entry&){};
    static void finish(smb2_context*,int status,void*,void* opaque){
        auto& self=*static_cast<Pending*>(opaque);
        self.status=status==0?0:-nterror_to_errno(static_cast<std::uint32_t>(status));
        self.complete=true;
    }
    static void opened(smb2_context* ctx,int status,void* data,void* opaque){
        auto& self=*static_cast<Pending*>(opaque);
        if(status==0 && data)std::memcpy(self.id,static_cast<smb2_create_reply*>(data)->file_id,SMB2_FD_SIZE);
        finish(ctx,status,data,opaque);
        if(status==0 && !data)self.status=-EIO;
    }
    static void queried(smb2_context* ctx,int status,void* data,void* opaque){
        auto& self=*static_cast<Pending*>(opaque);
        if(static_cast<std::uint32_t>(status)==SMB2_STATUS_NO_MORE_FILES){
            self.end=true;finish(ctx,0,nullptr,opaque);return;
        }
        finish(ctx,status,data,opaque);
        if(status)return;
        auto* reply=static_cast<smb2_query_directory_reply*>(data);
        if(!reply || !reply->output_buffer || decode(
            {reply->output_buffer,reply->output_buffer_length},
            [&](const Entry& entry){self.visit(self.visitor,entry);})!=CALC_OK)self.status=-EIO;
    }
};

// Wait must enforce one overall deadline and cancellation; abort must destroy
// the session while Pending/visitor still live, cancelling any queued callbacks.
template<class Visit,class Wait,class Abort,class Stop>
CalcResult scan(smb2_context* ctx,const char* path,Visit visit,Wait wait,Abort abort,Stop stop){
    Pending pending{};
    auto perform=[&](smb2_pdu* pdu)->CalcResult{
        if(!pdu){abort();return CALC_ERROR_OUT_OF_MEMORY;}
        smb2_queue_pdu(ctx,pdu);
        const auto result=wait(pending);
        if(result!=CALC_OK)abort();
        return result;
    };
    if(const auto r=stop();r!=CALC_OK)return r;
    smb2_create_request create{};
    create.requested_oplock_level=SMB2_OPLOCK_LEVEL_NONE;
    create.impersonation_level=SMB2_IMPERSONATION_IMPERSONATION;
    create.desired_access=SMB2_FILE_LIST_DIRECTORY|SMB2_FILE_READ_ATTRIBUTES;
    create.file_attributes=SMB2_FILE_ATTRIBUTE_DIRECTORY;
    create.share_access=SMB2_FILE_SHARE_READ|SMB2_FILE_SHARE_WRITE;
    create.create_disposition=SMB2_FILE_OPEN;
    create.create_options=SMB2_FILE_DIRECTORY_FILE;
    create.name=path;
    auto result=perform(smb2_cmd_create_async(ctx,&create,Pending::opened,&pending));
    if(result!=CALC_OK)return result;
    smb2_file_id id{};std::memcpy(id,pending.id,sizeof(id));
    // Also bound a broken peer that returns success forever, independent of time.
    for(unsigned batches=0;;++batches){
        result=stop();
        if(result!=CALC_OK || batches==4096){abort();return result==CALC_OK?static_cast<CalcResult>(CALC_ERROR_NO_SPACE):result;}
        pending={};pending.visitor=&visit;
        pending.visit=[](void* v,const Entry& e){(*static_cast<Visit*>(v))(e);};
        smb2_query_directory_request query{};
        query.file_information_class=SMB2_FILE_ID_FULL_DIRECTORY_INFORMATION;
        query.output_buffer_length=batch_bytes;query.name="*";
        std::memcpy(query.file_id,id,sizeof(id));
        result=perform(smb2_cmd_query_directory_async(ctx,&query,Pending::queried,&pending));
        if(result!=CALC_OK)return result;
        if(pending.end)break;
    }
    pending={};smb2_close_request close{};std::memcpy(close.file_id,id,sizeof(id));
    return perform(smb2_cmd_close_async(ctx,&close,Pending::finish,&pending));
}
}
