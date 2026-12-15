#include "../src/renderer/dw_p03_brush_contract.h"
#include <cassert>
#include <limits>
#include <cstdio>
int main(){
  using namespace DW_P03;
  for(int i=0;i<12;++i) {
    assert(worldOwns(i,2,5)==(i>=2&&i<7));
    assert(identityInstance(false,worldOwns(i,2,5)));
    assert(identityInstance(true,worldOwns(i,2,5))==(i>=2&&i<7));
  }
  assert(!worldOwns(2,2,0));
  float m[16]={0,1,0,0,-1,0,0,0,0,0,1,0,10,20,30,1},a[12];
  transform(m,a);
  assert(a[0]==0&&a[1]==-1&&a[3]==10&&a[4]==1&&a[5]==0&&a[7]==20&&a[10]==1&&a[11]==30);
  assert(validTransform(a)); a[10]=0; assert(!validTransform(a));
  a[10]=1; a[3]=std::numeric_limits<float>::infinity();assert(!validTransform(a));
  assert(retainSlot(0,2)&&retainSlot(1,2)&&!retainSlot(2,2)&&!retainSlot(0,0));
  std::puts("P03A OWNERSHIP / TRANSFORM / SLOT CONTRACT PASS");
}
