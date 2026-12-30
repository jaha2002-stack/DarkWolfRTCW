#pragma once
// Engine/CGame adapter only: no network or save-format change.
// Tagged overdraw is intercepted by the local engine before reaching renderer.
namespace DW_FlameVisual {
// The collision clock stops advancing when a chunk comes to rest.
// Advance only sprite animation and opacity, never simulation state.
inline void stopped(int now,int start,int end,int lastMove,float& phase,float& alpha){
    if(end<=start || now>=end){alpha=0;return;}
    float elapsed=float(now-start)/float(end-start);
    if(phase<elapsed)phase=elapsed;
    float t=float(now-lastMove)/160.f;
    if(t>0)alpha*=t>=1 ? 0.f : 1.f-t*t*(3.f-2.f*t);
}
}
namespace DW_StaticLight {
// Only individual narrow and upright metal faces, never a grille texture
// across an opening. Reject invalid bounds, wall-sized sheets and trim.
constexpr bool uprightBar(float x,float y,float z){
    return x>=0 && y>=0 && x<=8 && y<=8 && x+y>=.5f &&
           z>=24 && z<=384 && z>=6*(x>y?x:y);
}
constexpr int Tag=0x40000000, Capacity=256;
constexpr int encode(int id){return Tag|id;}
constexpr bool tagged(int value){return (unsigned(value)&0xffff0000u)==unsigned(Tag);}
constexpr int id(int value){return value&0xffff;}
// CG_AddLightstyle owns the interpolated radius, never the stationary batch.
constexpr int StyleTag=0x40010000;
constexpr int style(int owner){return unsigned(owner)<2048u ? StyleTag|owner : 0;}
constexpr bool styled(int value){return (unsigned(value)&0xfffff800u)==unsigned(StyleTag);}
constexpr int ArcTag=0x40030000,ArcProxy=0x40040000;
constexpr int arc(int n,bool proxy=false){return unsigned(n)<2048u ? (proxy?ArcProxy:ArcTag)|n : 0;}
constexpr bool electric(int tag){return (unsigned(tag)&0xfffff800u)==ArcTag || (unsigned(tag)&0xfffff800u)==ArcProxy;}
constexpr int interval(int t){return t>0?t:1;}
constexpr int MovingTag=0x40020000;
constexpr int moving(int owner){return unsigned(owner)<2048u ? MovingTag|owner : 0;}
constexpr bool mobile(int value){return (unsigned(value)&0xfffff800u)==unsigned(MovingTag);}
struct Record { int entity; float origin[3], radius, color[3]; };
constexpr bool canUse(int count){return count>0 && count<=Capacity;}
}

// DXR diagnostics only. Reject shared BSP models instead of treating every
// rotating brush, lift or switch as a door. No game entity or save changes.
namespace DW_DoorProbe {
struct Models {
    unsigned char use[2048]{};
    bool door(unsigned model)const{return model<2048 && use[model]==1;}
    static int index(const char* text){
        if(!text || *text!='*')return 0;
        int n=0;
        while(*++text){
            if(*text<'0' || *text>'9')return 0;
            n=n*10+(*text-'0');
            if(n>=2048)return 0;
        }
        return n;
    }
    void record(int model,bool isDoor){
        if(model>0 && model<2048)use[model]=isDoor && !use[model]?1:2;
    }
};
struct Motion {
    unsigned long long frame=0;
    int model=0;
    bool active(unsigned long long now)const{return model && now==frame;}
};
inline Motion& motion(){static Motion value;return value;}
}
