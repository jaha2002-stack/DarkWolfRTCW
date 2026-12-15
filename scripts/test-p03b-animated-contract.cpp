#include "../src/renderer/dw_p03b_animated_contract.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace DW_P03B;
 assert(!touched(0,0)&&touched(8,8)&&!touched(7,8));
 assert(retire(true,7,8)&&!retire(false,7,8)&&!retire(true,8,8));
 assert(validTriangles(3,3)&&validTriangles(10,12)&&!validTriangles(3,4)&&!validTriangles(0,3));
 assert(!validIndex(-1,3)&&validIndex(0,3)&&validIndex(2,3)&&!validIndex(3,3));
 std::puts("P03B animated membership and triangle contract PASS");
}
