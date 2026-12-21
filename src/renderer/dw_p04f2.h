#pragma once
#include <cmath>
namespace DW_P04F2 {
// Restrict to complete axis-aligned rectangles with ordered perimeter
// vertices. Never merge arbitrary near-coplanar geometry by epsilon.
struct Rect {
    float plane=0,lo[2]{},hi[2]{},p[16][2]{};
    int axis=0,n=0,sign=0;
    int find(float x,float y)const{
        for(int i=0;i<n;i++)if(p[i][0]==x && p[i][1]==y)return i;
        return -1;
    }
};
template<class Row> bool rectangle(Rect& q,const float* normal,const Row* v,int n,const int* ix,int count){
    if(n<4 || n>16 || count!=3*(n-2))return false;
    int a=0;
    while(a<3 && normal[a]==0)++a;
    if(a==3 || std::fabs(normal[a])!=1 || normal[(a+1)%3]!=0 || normal[(a+2)%3]!=0)return false;
    q.axis=a;q.plane=v[0][a];q.n=n;
    for(int i=0;i<n;i++){
        if(v[i][a]!=q.plane)return false;
        for(int k=0;k<2;k++){
            float t=v[i][(a+1+k)%3];
            if(!std::isfinite(t))return false;
            q.p[i][k]=t;
            if(!i || t<q.lo[k])q.lo[k]=t;
            if(!i || t>q.hi[k])q.hi[k]=t;
        }
        if(q.find(q.p[i][0],q.p[i][1])!=i)return false;
    }
    int edges[16][16]{};double area=0;
    for(int t=0;t<count;t+=3){
        for(int k=0;k<3;k++)if(ix[t+k]<0 || ix[t+k]>=n)return false;
        auto x=q.p[ix[t]],y=q.p[ix[t+1]],z=q.p[ix[t+2]];
        double d=double(y[0]-x[0])*(z[1]-x[1])-double(y[1]-x[1])*(z[0]-x[0]);
        if(!t)q.sign=d>0?1:-1;
        if(!(d*q.sign>0))return false;
        area+=d*q.sign;
        for(int k=0;k<3;k++)if(++edges[ix[t+k]][ix[t+(k+1)%3]]!=1)return false;
    }
    for(int i=0;i<n;i++){
        int j=(i+1)%n;
        if(edges[i][j]+edges[j][i]!=1)return false;
        bool onSide=false;
        for(int k=0;k<2;k++)if(q.p[i][k]==q.p[j][k] && (q.p[i][k]==q.lo[k] || q.p[i][k]==q.hi[k]))onSide=true;
        if(!onSide)return false;
        for(int l=i+2;l<n;l++)if(!(i==0 && l==n-1) && edges[i][l]!=edges[l][i])return false;
    }
    return area==2.0*(q.hi[0]-q.lo[0])*(q.hi[1]-q.lo[1]) && area>0;
}
// Require existing vertices at both ends of the overlap. Keep the long
// wall intact. The strip retains its original UVs, lightmap and winding.
inline bool trim(const Rect& s,const Rect& w,int side,int out[4]){
    if(s.axis!=w.axis || s.plane!=w.plane || s.sign!=w.sign)return false;
    int k=1-side;
    if(s.lo[k]!=w.lo[k] || s.hi[k]!=w.hi[k])return false;
    float a=s.lo[side],b=s.hi[side],c=w.lo[side],d=w.hi[side];
    if(d-c<2*(b-a))return false;
    bool low=a<c && c<b && b<d;
    if(!low && !(c<a && a<d && d<b))return false;
    for(int i=0;i<2;i++){
        float edge=i?s.hi[k]:s.lo[k],end=low?b:a;
        if(w.find(side?edge:end,side?end:edge)<0)return false;
    }
    float l[2]={s.lo[0],s.lo[1]},h[2]={s.hi[0],s.hi[1]};
    if(low)h[side]=c;else l[side]=d;
    out[0]=s.find(l[0],l[1]);out[1]=s.find(h[0],l[1]);
    out[2]=s.find(h[0],h[1]);out[3]=s.find(l[0],h[1]);
    for(int i=0;i<4;i++)if(out[i]<0)return false;
    for(int i=0;i<s.n;i++)if(s.p[i][side]>=l[side] && s.p[i][side]<=h[side] &&
        i!=out[0] && i!=out[1] && i!=out[2] && i!=out[3])return false;
    if(s.sign<0){int temp=out[1];out[1]=out[3];out[3]=temp;}
    return true;
}
}
