#pragma once
namespace DW_Aim {
struct Rect { float x,y,w,h; };
struct View {
    Rect viewport;
    float scale, left, top;
    explicit View(Rect v):viewport(v) {
        const float sx=v.w/640.0f, sy=v.h/480.0f;
        scale=sx<sy?sx:sy;
        left=v.x+(v.w-640.0f*scale)*0.5f;
        top=v.y+(v.h-480.0f*scale)*0.5f;
    }
    Rect rect(float x,float y,float w,float h) const {
        return {left+x*scale,top+y*scale,w*scale,h*scale};
    }
    // Offset is a displacement from the optical center, not a virtual position.
    Rect centered(float dx,float dy,float w,float h) const {
        return rect(320.0f+dx-w*0.5f,240.0f+dy-h*0.5f,w,h);
    }
};
}
