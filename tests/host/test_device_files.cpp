#include "app/files.hpp"
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
namespace {
std::string failed_path;
std::map<std::string,unsigned> closes;
unsigned opens{};
void require(bool ok,const char* why) { if(!ok) { std::cerr<<why<<'\n'; std::exit(1); } }
}
FRESULT f_open(FIL* f,const char* p,unsigned) { ++opens; f->path=p; return FR_OK; }
FRESULT f_close(FIL* f) { ++closes[f->path]; return f->path==failed_path?FR_DISK_ERR:FR_OK; }
FSIZE_t f_size(FIL*) { return 0; }
FSIZE_t f_tell(FIL*) { return 0; }
FRESULT f_lseek(FIL*,FSIZE_t) { return FR_OK; }
FRESULT f_read(FIL*,void*,UINT,UINT* n) { *n=0; return FR_OK; }
FRESULT f_write(FIL*,const void*,UINT n,UINT* done) { *done=n; return FR_OK; }
FRESULT f_sync(FIL*) { return FR_OK; }
FRESULT f_stat(const char*,FILINFO*) { return FR_NO_FILE; }
FRESULT f_mkdir(const char*) { return FR_OK; }
FRESULT f_unlink(const char*) { return FR_OK; }
FRESULT f_rename(const char*,const char*) { return FR_OK; }
int main() {
    calc::app::Files files;
    std::array<std::uint8_t,16> id{}; id[0]=1;
    require(files.begin(id.data())==CALC_OK,"start real resident file owner");
    const auto& api=*files.api();
    CalcFileHandle a{},b{},c{};
    require(api.open(api.context,"a",1,CALC_FILE_OPEN_WRITE|CALC_FILE_OPEN_CREATE,&a)==CALC_OK &&
        api.open(api.context,"b",1,CALC_FILE_OPEN_WRITE|CALC_FILE_OPEN_CREATE,&b)==CALC_OK,"open two app files");
    failed_path="0:/data/01000000000000000000000000000000/a";
    require(api.close(api.context,a)==CALC_ERROR_IO,"explicit close surfaces failed flush");
    require(api.flush(api.context,a)==CALC_OK,"failed close keeps handle usable for retry");
    require(files.end()==CALC_ERROR_IO,"app cleanup reports failed close");
    require(closes[failed_path]==2 && closes["0:/data/01000000000000000000000000000000/b"]==1,
        "failed first close does not skip other files");
    require(api.flush(api.context,a)==CALC_ERROR_INVALID_ARGUMENT && api.close(api.context,b)==CALC_ERROR_INVALID_ARGUMENT,
        "ended app loses access even to retained failed handles");
    id[0]=2;
    require(files.begin(id.data())==CALC_ERROR_IO && opens==2,"next app cannot replace unresolved file ownership");
    failed_path.clear();
    require(files.end()==CALC_OK && files.end()==CALC_OK,"recovery retries outstanding close, then is idempotent");
    require(closes["0:/data/01000000000000000000000000000000/a"]==4 &&
        closes["0:/data/01000000000000000000000000000000/b"]==1,"retry touches only still-owned file");
    require(files.begin(id.data())==CALC_OK &&
        api.open(api.context,"c",1,CALC_FILE_OPEN_WRITE|CALC_FILE_OPEN_CREATE,&c)==CALC_OK && c!=a,
        "recovered owner permits new app with fresh generation");
    require(api.close(api.context,a)==CALC_ERROR_INVALID_ARGUMENT && api.close(api.context,c)==CALC_OK &&
        files.end()==CALC_OK,"old app handle cannot close new file");
    std::cout<<"Resident file close failure, retry, ownership and session isolation passed\n";
}
