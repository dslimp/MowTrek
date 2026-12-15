#pragma once
#include <Wire.h>
#include "bench.h"

class Screen {
    uint8_t address = 0;
    uint8_t frame[1024] = {};
    bool inverted = false;
    bool sh1106 = false;

    bool send(uint8_t kind, const uint8_t* data, size_t count) {
        Wire.beginTransmission(address);
        Wire.write(kind);
        Wire.write(data,count);
        if (Wire.endTransmission() == 0) return true;
        address = 0;
        return false;
    }

    void text(int x,int y,int size,const char* s) {
        static constexpr char keys[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/-";
        static constexpr uint8_t glyphs[][5] = {
            {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
            {7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},
            {2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,6,4,7},
            {7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,7},
            {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{7,5,5,5,7},
            {7,5,7,4,4},{7,5,5,7,1},{6,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2},
            {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},
            {7,1,2,4,7},{1,1,2,4,4},{0,0,7,0,0}
        };
        for (;*s;s++,x+=4*size) {
            const char* key=strchr(keys,*s);
            if(!key) continue;
            for(int j=0;j<5*size;++j) for(int i=0;i<3*size;++i) {
                if(x+i>=128 || y+j>=64) continue;
                if(glyphs[key-keys][j/size] & (4>>(i/size)))
                    frame[128*((y+j)/8)+x+i] |= 1<<((y+j)%8);
            }
        }
    }

public:
    bool present() const { return address!=0; }
    void begin(int sda,int scl,bool sh) {
        sh1106=sh;
        if(!Wire.begin(sda,scl,400000)) return;
        Wire.setTimeOut(20);
        for(uint8_t a:{0x3c,0x3d}) {
            Wire.beginTransmission(a);
            if(Wire.endTransmission()==0) { address=a;break; }
        }
        if(!address) return;
        const uint8_t init[]={0xae,0xd5,0x80,0xa8,0x3f,0xd3,0,0x40,
            uint8_t(sh?0xad:0x8d),uint8_t(sh?0x8b:0x14),0xa1,0xc8,0xda,0x12,
            0x81,0x80,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,0xaf};
        send(0,init,sizeof(init));
    }

    void show(const bench::View& v,bool enabled,uint16_t input) {
        if(!address) return;
        memset(frame,0,sizeof(frame));
        char buf[18];
        const char* phase=enabled ? bench::name(v.phase) : "INPUT";
        snprintf(buf,sizeof(buf),"%-4s %u/%u %s",enabled?bench::label(v.run):"PWM",v.step,v.steps(),phase);
        text(3,1,2,buf);
        uint16_t us=enabled?v.us:input;
        if(us) snprintf(buf,sizeof(buf),"%04u",us);
        else strcpy(buf,"----");
        text(3,19,5,buf);
        snprintf(buf,sizeof(buf),"%02u",v.seconds);
        text(89,19,5,buf);
        text(14,52,2,enabled?"PWM US":"IN US");
        text(95,52,2,"SEC");
        for(unsigned i=0;i<8;i++) {
            const uint8_t row[]={uint8_t(0xb0+i),uint8_t(sh1106?2:0),0x10};
            if(!send(0,row,3)) return;
            for(unsigned x=0;x<128;x+=32) if(!send(0x40,frame+i*128+x,32)) return;
        }
        if(v.flash!=inverted) {
            const uint8_t mark=v.flash?0xa7:0xa6;
            if(send(0,&mark,1)) inverted=v.flash;
        }
    }
};
