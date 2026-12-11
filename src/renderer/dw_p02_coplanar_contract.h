#pragma once
#include <array>
#include <vector>
#include <map>
#include <set>
#include <cmath>
#include <algorithm>

namespace DW_Coplanar {
using Point=std::array<float,3>;
using Edge=std::array<Point,2>;
using Boundary=std::vector<Edge>;
inline double dot(const Point& n,const Point& p){return double(n[0])*p[0]+double(n[1])*p[1]+double(n[2])*p[2];}
inline double orient(const Point& a,const Point& b,const Point& c,const Point& n){
    const double x=double(b[0])-a[0],y=double(b[1])-a[1],z=double(b[2])-a[2];
    const double u=double(c[0])-a[0],v=double(c[1])-a[1],w=double(c[2])-a[2];
    return (y*w-z*v)*n[0]+(z*u-x*w)*n[1]+(x*v-y*u)*n[2];
}
// Exact geometric boundary, independent of triangle diagonal or vertex ordering.
// Reject non-planar, degenerate, inconsistent, nonmanifold or multi-loop input.
inline bool build(const std::vector<Point>& p,const std::vector<int>& idx,const Point& n,Boundary& out){
    out.clear();
    if(p.size()<3||p.size()>256||idx.empty()||idx.size()%3||idx.size()>3072)return false;
    if(!std::isfinite(dot(n,n))||std::abs(dot(n,n)-1.0)>0.0001)return false;
    const double plane=dot(n,p.front());
    for(const auto& v:p){for(float x:v)if(!std::isfinite(x))return false;
        if(std::abs(dot(n,v)-plane)>0.0001)return false;}
    std::map<Edge,std::array<int,2>> edges;
    int winding=0;
    double area=0;
    for(size_t i=0;i<idx.size();i+=3){
        for(size_t j=i;j<i+3;++j)if(idx[j]<0||size_t(idx[j])>=p.size())return false;
        const auto& a=p[idx[i]];const auto& b=p[idx[i+1]];const auto& c=p[idx[i+2]];
        const double v=orient(a,b,c,n);if(!std::isfinite(v)||std::abs(v)<1e-9)return false;
        const int sign=v>0?1:-1;if(winding&&winding!=sign)return false;winding=sign;area+=std::abs(v);
        for(int j=0;j<3;++j){
            const auto& x=p[idx[i+j]];const auto& y=p[idx[i+(j+1)%3]];
            if(x==y)return false;const bool asc=x<y;const Edge e=asc?Edge{x,y}:Edge{y,x};
            auto& count=edges[e];++count[0];count[1]+=asc?1:-1;
            if(count[0]>2)return false;
        }
    }
    std::map<Point,std::vector<Point>> adj;Boundary candidate;
    for(const auto& e:edges){
        if(e.second[0]==2){if(e.second[1]!=0)return false;continue;}
        candidate.push_back(e.first);adj[e.first[0]].push_back(e.first[1]);adj[e.first[1]].push_back(e.first[0]);
    }
    if(adj.size()<3||adj.size()!=candidate.size())return false;
    for(const auto& a:adj)if(a.second.size()!=2)return false;
    std::vector<Point> loop;std::set<Point> seen;
    const Point start=adj.begin()->first;Point cur=start,prev=start;
    do{
        if(!seen.insert(cur).second)return false;loop.push_back(cur);
        const auto& next=adj.at(cur);const Point v=next[0]==prev?next[1]:next[0];prev=cur;cur=v;
    }while(cur!=start);
    if(loop.size()!=adj.size())return false;
    int turn=0;double polygon=0;
    for(size_t i=0;i<loop.size();++i){
        const double v=orient(loop[i],loop[(i+1)%loop.size()],loop[(i+2)%loop.size()],n);
        if(std::abs(v)>1e-9){const int sign=v>0?1:-1;if(turn&&sign!=turn)return false;turn=sign;}
        polygon+=orient(loop[0],loop[i],loop[(i+1)%loop.size()],n);
    }
    if(!turn||std::abs(std::abs(polygon)-area)>1e-7*(std::max)(1.0,area))return false;
    out=std::move(candidate);return true;
}
inline bool opposite(const Point& a,const Point& b){
    return a[0]==-b[0]&&a[1]==-b[1]&&a[2]==-b[2];
}
}
