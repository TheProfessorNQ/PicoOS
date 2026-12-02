#pragma once
#include <stdint.h>
#include <string.h>

// Extension IDs follow the built-in mouse (1) and Consumer Control (2).
// Each 19-byte field declaration fits an acknowledged write at ATT MTU 23.
struct ReceiverInputProfile {
  static constexpr uint8_t firstId=3, lastId=8, maxFields=16, maxBytes=19;
  static constexpr unsigned fieldSize=19;
  uint8_t fields[maxFields][fieldSize]{};
  uint8_t count{};

  static uint16_t word(const uint8_t* p) { return uint16_t(p[0]) | uint16_t(p[1])<<8; }
  unsigned bits(uint8_t id) const {
    unsigned total=0;
    for(unsigned i=0;i<count;i++) if(fields[i][1]==id) total+=unsigned(fields[i][11])*fields[i][12];
    return total;
  }
  unsigned reportBytes(uint8_t id) const {return bits(id)/8;}
  bool append(const uint8_t* f,unsigned n) {
    if(n!=fieldSize || count>=maxFields || f[0]!=2 || f[1]<firstId || f[1]>lastId) return false;
    const uint8_t id=f[1],width=f[11],items=f[12],flags=f[17];
    if(!word(f+2) || !f[4] || !word(f+5) || f[18] || !width || width>16 || !items) return false;
    if(flags!=0 && flags!=1 && flags!=2 && flags!=6) return false;
    const int lo=int16_t(word(f+13)),hi=int16_t(word(f+15));
    const int limit=1<<(width-(lo<0?1:0));
    if(lo>0 || hi<0 || lo < -limit || hi>=limit || word(f+7)>word(f+9)) return false;
    if((flags&2) && unsigned(word(f+9)-word(f+7))+1!=items) return false;
    if(count){
      const auto* prev=fields[count-1];
      if(id<prev[1] || (id==prev[1] && memcmp(prev+2,f+2,3))) return false;
      if(id!=prev[1] && bits(prev[1])%8) return false;
    }
    if(bits(id)+unsigned(width)*items>maxBytes*8) return false;
    memcpy(fields[count++],f,n);
    return true;
  }
  bool complete() const {return !count || !(bits(fields[count-1][1])%8);}
  bool same(const ReceiverInputProfile& p) const {
    return count==p.count && !memcmp(fields,p.fields,count*fieldSize);
  }
  // Maximum per field: 9 collection header, 23 field bytes, 1 collection end.
  static constexpr unsigned maxDescriptor=maxFields*36;
  unsigned encode(uint8_t* out,unsigned capacity) const {
    if(capacity<maxDescriptor || !complete()) return 0;
    auto* p=out;
    auto byte=[&](uint8_t value){*p++=value;};
    auto item=[&](uint8_t tag,const uint8_t* value){byte(tag);byte(value[0]);byte(value[1]);};
    for(unsigned i=0;i<count;i++){
      const auto* f=fields[i];
      if(!i || fields[i-1][1]!=f[1]){
        item(0x06,f+2);byte(0x09);byte(f[4]);byte(0xa1);byte(1);byte(0x85);byte(f[1]);
      }
      item(0x06,f+5);item(0x1a,f+7);item(0x2a,f+9);
      item(0x16,f+13);item(0x26,f+15);
      byte(0x75);byte(f[11]);byte(0x95);byte(f[12]);byte(0x81);byte(f[17]);
      if(i+1==count || fields[i+1][1]!=f[1]) byte(0xc0);
    }
    return unsigned(p-out);
  }
};
