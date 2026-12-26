#pragma once

// Synthetic frames exercise each parser and channel constraint without USB writes.
// Each valid sample represents 50%, apart from the Sony case and extra mouse slot.
static int protocolTests() {
    using P=Protocol;
    size_t count=0;
    const auto list=allProducts(count);
    bool seen[(int)P::Count]{};
    CHECK(count>=500);
    CHECK(!findProduct(0xffff,0xffff));
    CHECK(!findProduct(0x0b05,0x19af)); // unrelated AURA controller
    CHECK(!findProduct(0x05ac,0x024f)); // shared ID, unsafe without model proof
    CHECK(completeReport(0,64,65) && completeReport(0,65,65));
    CHECK(!completeReport(1,64,65) && !completeReport(0,63,65));
    CHECK(scaleHid(128,0,255)==50 && scaleHid(0,0,100)==0 && scaleHid(2,1,3)==50);
    CHECK(scaleHid(255,0,100)==-1 && scaleHid(500,0,0)==-1 && scaleHid(0,-1,10)==-1);
    CHECK(estimateLogitech(0)==-1 && estimateLogitech(3830)==50 && estimateLogitech(4200)==100);
    for (size_t i=0;i<count;++i) {
        const auto &p=list[i];
        CHECK(findProduct(p.vid,p.pid)==&p);
        seen[(int)p.protocol]=true;
        BYTE b[128]{};
        unsigned n=0;
        auto frame=[&](const char *data,unsigned size) { n=size; memcpy(b,data,size); };
        Channel c{};
        switch (p.protocol) {
            case P::Dareu:
                c={12,1,0,0,65,p.pid==0x0037?3:1};
                n=65; b[0]=p.arg; b[1]=p.cable?2:0x12; b[2]=3; b[3]=7; b[4]=128; b[8]=50; b[9]=100; break;
            case P::Razer:
                c={12,1,0,0,91,2};
                n=91; b[1]=2; b[2]=p.arg; b[6]=2; b[7]=7; b[8]=128; b[10]=128; b[89]=5; break;
            case P::McMouse:
                c={0xff01,1,0,0,21,1}; n=21; b[0]=17; b[1]=249; b[11]=205; b[12]=254; break;
            case P::Pulsar:
                c={0xffff,1,0,0,65,3}; n=65; b[1]=1; b[2]=8; b[3]=129; b[4]=1; b[7]=50; break;
            case P::Rong:
                c={0xffff,2,0,0,65,2}; n=65; b[2]=50; b[3]=78; b[7]=3; break;
            case P::Compx:
                c={0xff02,2,17,17,0,1}; n=17; b[0]=8; b[1]=4; b[6]=50; b[7]=1; b[16]=22; break;
            case P::Near:
                c={0xffb2,1,64,64,0,1}; n=64; b[0]=p.arg; b[1]=1; b[8]=50; break;
            case P::Rapoo:
                c={0xff00,2,16,0,0,1}; frame("\xbb\xb0\x01\x40\x06\x01\x32",7); break;
            case P::Aula:
                c={0xff02,2,20,20,0,1}; n=20;
                b[0]=19; b[1]=74; b[2]=1; b[4]=2; b[5]=50; b[6]=16; b[19]=162; break;
            case P::Ajazz:
                c={0xff60,0x61,33,33,0,3}; frame("\x20\x01\x00\x32",4); break;
            case P::Sonix:
                c={0xff80,1,33,33,0,3}; n=27; b[0]=85; b[1]=16; b[25]=50; break;
            case P::McKey:
                c={1,0,65,65,0,1}; n=41; b[0]=170; b[1]=5; b[40]=178; break;
            case P::McQhw:
                c={0xff80,1,64,64,0,2}; n=64;
                b[0]=0x4d; b[1]=1; b[2]=3; b[3]=2; b[4]=4; b[5]=9;
                b[8]=1; b[9]=50; b[10]=0x3f; break;
            case P::RogKey:
                c={0xff00,1,65,65,0,1}; n=64; b[0]=18; b[1]=1; b[p.arg]=50; b[8]=1; break;
            case P::RogMouse: {
                c={0xff01,1,65,65,0,0}; n=64; int start=0;
                if (p.arg==3) { c.output=64; start=1; b[0]=3; }
                b[start]=18; b[start+1]=7; b[start+4]=p.arg==1 ? 2 : 50; break;
            }
            case P::Arctis1: c={0xff43,0x202,64,64,0,3}; frame("\x06\x12\x00\x32",4); break;
            case P::Arctis7: c={0xff43,0x202,64,64,0,5}; frame("\x06\x18\x32",3); break;
            case P::Plus: c={0xffc0,1,65,65,0,3}; frame("\xb0\x03\x02\x01",4); break;
            case P::Nova5: c={0xffc0,1,65,65,0,3}; frame("\xb0\x03\x00\x32\x01",5); break;
            case P::Nova7:
                c={0xffc0,1,65,65,0,3}; frame("\xb0\x03\x02\x03",4); b[2]=p.arg/2; break;
            case P::NovaPro:
                c={0xffc0,1,64,64,0,4}; n=16; b[0]=6; b[1]=176; b[6]=4; b[15]=2; break;
            case P::Aerox: c={0xffc0,1,65,65,0,3}; frame("\xd2\x8b",2); break;
            case P::Cloud3: c={0xff13,1,52,52,0,2}; frame("\x66\x89\x00\x00\x32",5); break;
            case P::Cloud3S: c={0x1c0,1,52,52,0,2}; frame("\x0c\x02\x03\x01\x00\x06\x32",7); break;
            case P::Cloud2: c={0xff90,0x303,52,52,0,2}; frame("\x06\xff\xbb\x02\x00\x00\x00\x32",8); break;
            case P::Flight2: c={0xff90,0xff00,64,64,0,2}; frame("\x51\x02\x32\x01",4); break;
            case P::FlightS: c={0xff13,1,62,62,0,2}; frame("\x06\x00\xbb\x02\x00\x00\x00\x32",8); break;
            case P::Alpha: c={0xff90,1,31,31,0,2}; frame("\x21\xbb\x0b\x32",4); break;
            case P::CorsairVoid: c={0xffc5,1,64,64,0,3}; frame("\x64\x00\x32\x00\x04",5); break;
            case P::Bragi: c={0xff42,1,64,64,0,3}; frame("\x01\x01\x02\x00\xf4\x01",6); break;
            case P::Slip: c={0xff42,1,65,65,0,3}; frame("\x01\x02\x00\xf4\x01",5); b[0]=p.arg-8; break;
            case P::McAudio: c={0xff90,1,64,64,0,3}; frame("\x55\x65\x32\x03",4); break;
            case P::McAudio2: c={0xff07,0x222,64,64,0,3}; frame("\x55\xaa\x01\x00\x01\x00\x01\x0b\x01\xb2",10); break;
            case P::RzAudio:
                c={0xff14,1,64,64,0,3}; n=14; b[0]=2; b[1]=2; b[2]=96; b[9]=128; b[10]=33; b[11]=1; b[12]=1; b[13]=50; break;
            case P::Inzone:
                c={0xff04,1,64,64,0,3}; n=20; b[0]=2; b[9]=4; b[10]=16; b[12]=64; b[14]=50; b[16]=255; b[18]=64;
                b[19]=197; break;
            default: CHECK(false);
        }
        Query q;
        Readings out;
        Channel wrong=c;
        wrong.page=0x07;
        CHECK(!prepare(p,wrong,q,0));
        CHECK(!prepare(p,{},q,0));
        CHECK(prepare(p,c,q,0));
        CHECK(q.length<=sizeof q.data);
        if (q.mode==Mode::Listen) CHECK(!q.length);
        else CHECK(q.length!=0 && !decode(p,q,q.data,q.length,out));
        CHECK(!decode(p,q,b,1,out));
        CHECK(!decode(p,q,nullptr,0,out));
        CHECK(decode(p,q,b,n,out));
        CHECK(out.items[0].level==50 && out.items[0].kind==p.kind);
        if (p.protocol==P::McQhw) {
            CHECK(p.kind==Keyboard && out.items[0].charging);
            CHECK(!prepare(p,{0xff81,1,64,64,0,4},q,0));
            CHECK(!prepare(p,{0xff80,1,65,65,0,2},q,0));
            CHECK(prepare(p,c,q,0x1234) && q.mode==Mode::Output && q.length==64);
            CHECK(!memcmp(q.data,"\x4d\x01\x03\x00\x04\x09\x00\x34\x3a",9));
            CHECK(!decode(p,q,b,n,out)); // valid checksum, stale sequence
            b[7]=0x34;
            CHECK(!decode(p,q,b,n,out)); // invalid checksum
            auto reply=[&](BYTE state,BYTE level) {
                b[8]=state; b[9]=level; b[10]=0x38^state^level;
                return decode(p,q,b,n,out);
            };
            CHECK(reply(0,75) && out.items[0].level==75 && !out.items[0].charging);
            CHECK(!decode(p,q,b,10,out));
            CHECK(reply(2,100) && !out.items[0].charging);
            CHECK(!reply(3,50) && !reply(0,0) && !reply(1,101));
        }
        if (p.protocol==P::Inzone) CHECK(out.count==2 && out.items[1].level==64);
        if (p.protocol==P::Rong) CHECK(out.count==2 && out.items[1].kind==Mouse);
        if (p.protocol==P::Aula || p.protocol==P::Compx || p.protocol==P::Inzone || p.protocol==P::Razer) {
            b[p.protocol==P::Razer ? 89 : n-1]^=1;
            CHECK(!decode(p,q,b,n,out));
        }
        memset(b,255,sizeof b);
        CHECK(!decode(p,q,b,n,out));
        memset(b,0,sizeof b);
        CHECK(!decode(p,q,b,n,out));
    }
    for (bool covered : seen) CHECK(covered);
    printf("PASS: %zu product records, %u protocol families (synthetic)\n",count,unsigned(P::Count));
    return 0;
}
