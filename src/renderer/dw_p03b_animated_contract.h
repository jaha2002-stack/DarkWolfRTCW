#pragma once
#include <cstdint>
namespace DW_P03B {
inline bool touched(std::uint64_t last,std::uint64_t frame){return frame!=0 && last==frame;}
inline bool retire(bool active,std::uint64_t last,std::uint64_t frame){return active && !touched(last,frame);}
inline bool validIndex(int index,int count){return index>=0 && index<count;}
inline bool validTriangles(int vertices,int indices){return vertices>0 && indices>0 && indices%3==0;}
}
