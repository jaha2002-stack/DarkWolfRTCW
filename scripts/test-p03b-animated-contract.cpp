#include "../src/renderer/dw_p03b_animated_contract.h"
#include "../src/renderer/dw_p03b2_coverage_contract.h"
#include "../src/renderer/dw_p03b3_offscreen_contract.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace DW_P03B;
 assert(!touched(0,0)&&touched(8,8)&&!touched(7,8));
 assert(retire(true,7,8)&&!retire(false,7,8)&&!retire(true,8,8));
 assert(validTriangles(3,3)&&validTriangles(10,12)&&!validTriangles(3,4)&&!validTriangles(0,3));
 assert(!validIndex(-1,3)&&validIndex(0,3)&&validIndex(2,3)&&!validIndex(3,3));
 using namespace DW_P03B2;
 assert(lateProxy(true,false,false,false)&&lateProxy(false,true,true,false));
 assert(!lateProxy(false,false,true,false)&&!lateProxy(true,false,true,false)&&!lateProxy(true,true,false,true));
 assert(smokeLimit(1024,true,true)==4096&&smokeLimit(1024,false,true)==1024&&smokeLimit(1024,true,false)==1024&&smokeLimit(8192,true,true)==8192);
 assert(smokeFade(1024,1024,4096)==1&&smokeFade(3072,1024,4096)==1&&smokeFade(4096,1024,4096)==0);
 assert(std::abs(smokeFade(3584,1024,4096)-.5f)<.001f);
 using namespace DW_P03B3;
 assert(queueRoom(0,0)&&queueRoom(viewLimit-1,frameLimit-1));
 assert(!queueRoom(viewLimit,0)&&!queueRoom(0,frameLimit)&&!queueRoom(-1,0));
 std::puts("P03B3 membership, material, smoke and queue budget contracts PASS");
}
