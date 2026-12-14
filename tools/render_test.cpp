// offline render harness: ./bin/render_test "<library root>" <program 0..989> out.wav [paramIndex=value ...]  (env HOLD=<note> or CHORD=<n>)
#define DISTRHO_PLUGIN_TARGET_STATIC 1
#include "DistrhoPluginMain.cpp"
#include <cstdio>
#include <vector>
#include <string>
USE_NAMESPACE_DISTRHO
static bool wmidi(void*, const MidiEvent&){return true;}
static bool rpv(void*, uint32_t, float){return true;}
static bool usv(void*, const char*, const char*){return true;}
static void writeWav(const char* fn, const std::vector<float>& L, const std::vector<float>& R, int sr){
    FILE* f=fopen(fn,"wb"); uint32_t n=L.size(), bytes=n*4;
    auto w32=[&](uint32_t v){fwrite(&v,4,1,f);}; auto w16=[&](uint16_t v){fwrite(&v,2,1,f);};
    fwrite("RIFF",1,4,f); w32(36+bytes); fwrite("WAVEfmt ",1,8,f); w32(16); w16(1); w16(2); w32(sr); w32(sr*4); w16(4); w16(16);
    fwrite("data",1,4,f); w32(bytes);
    for(uint32_t i=0;i<n;i++){ for(float s: {L[i],R[i]}){ float c=s>1?1:(s<-1?-1:s); int16_t v=(int16_t)(c*32767); fwrite(&v,2,1,f);} }
    fclose(f);
}
int main(int argc,char**argv){
    // usage: render <libroot> <program> <out.wav> [param=value ...]
    d_nextSampleRate=44100; d_nextBufferSize=512;
    PluginExporter p(nullptr,wmidi,rpv,usv);
    p.setState("libpath",argv[1]);
    int prog=atoi(argv[2]);
    for(int a=4;a<argc;a++){ std::string s=argv[a]; size_t e=s.find('='); int idx=atoi(s.substr(0,e).c_str()); p.setParameterValue(idx,atof(s.substr(e+1).c_str())); }
    p.setParameterValue(0,prog);
    p.activate();
    std::vector<float> L,R; float bl[512],br[512]; float* outs[2]={bl,br};
    // wait for load
    for(int t=0;t<400;t++){ MidiEvent none[1]; p.run(nullptr,outs,512,none,0); if(p.getParameterValue(16)==0) break; usleep(20000);} 
    printf("status %g prog %g\n",p.getParameterValue(16),p.getParameterValue(15));
    // play: C3 chord 2s held, then release; then C5 short; then low note
    struct N{int t,on,note,vel;}; std::vector<N> ev = getenv("HOLD") ? std::vector<N>{{0,1,atoi(getenv("HOLD")),100},{44100*9,0,atoi(getenv("HOLD")),0}} : std::vector<N>{{0,1,48,100},{0,1,55,90},{0,1,64,80},{88200,0,48,0},{88200,0,55,0},{88200,0,64,0},{132300,1,72,127},{154350,0,72,0},{198450,1,36,60},{242550,0,36,0}};
    if(getenv("CHORD")){ ev.clear(); for(int k=0;k<atoi(getenv("CHORD"));k++){ ev.push_back({0,1,36+k*2,100}); } }
    int total=getenv("HOLD")?44100*11:44100*7;
    for(int pos=0;pos<total;pos+=512){
        std::vector<MidiEvent> me;
        for(auto&e:ev) if(e.t>=pos && e.t<pos+512){ MidiEvent m; m.frame=e.t-pos; m.size=3; m.data[0]=e.on?0x90:0x80; m.data[1]=e.note; m.data[2]=e.vel; me.push_back(m);} 
        p.run(nullptr,outs,512,me.data(),me.size());
        for(int i=0;i<512;i++){L.push_back(bl[i]);R.push_back(br[i]);}
    }
    float pk=0; double rms=0; for(size_t i=0;i<L.size();i++){pk=std::max(pk,std::fabs(L[i])); rms+=L[i]*L[i];}
    printf("peak %.3f rms %.4f\n",pk,sqrt(rms/L.size()));
    writeWav(argv[3],L,R,44100);
}
