#pragma once
// Engine/CGame adapter only: no network or save-format change.
// Tagged overdraw is intercepted by the local engine before reaching renderer.
namespace DW_StaticLight {
constexpr int Tag=0x40000000, Capacity=256;
constexpr int encode(int id){return Tag|id;}
constexpr bool tagged(int value){return (unsigned(value)&0xffff0000u)==unsigned(Tag);}
constexpr int id(int value){return value&0xffff;}
// CG_AddLightstyle owns the interpolated radius, never the stationary batch.
constexpr int StyleTag=0x40010000;
constexpr int style(int owner){return unsigned(owner)<2048u ? StyleTag|owner : 0;}
constexpr bool styled(int value){return (unsigned(value)&0xfffff800u)==unsigned(StyleTag);}
constexpr int MovingTag=0x40020000;
constexpr int moving(int owner){return unsigned(owner)<2048u ? MovingTag|owner : 0;}
constexpr bool mobile(int value){return (unsigned(value)&0xfffff800u)==unsigned(MovingTag);}
struct Record { int entity; float origin[3], radius, color[3]; };
constexpr bool canUse(int count){return count>0 && count<=Capacity;}
}
