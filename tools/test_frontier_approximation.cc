/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "rtengine/frontierapproximation.h"
#include <cassert>
#include <limits>
#include <iostream>
int main() {
 for(int c=0;c<3;++c) {
  assert(rtengine::frontierApproximationCurve(c,0.f)==0.f);
  assert(rtengine::frontierApproximationCurve(c,1.f)==1.f);
  float previous=0.f;
  for(int i=0;i<=10000;++i){
   const float v=rtengine::frontierApproximationCurve(c,i/10000.f);
   assert(std::isfinite(v)&&v>=previous-1e-7f&&v>=0.f&&v<=1.f);
   previous=v;
  }
  assert(rtengine::frontierApproximationCurve(c,-1.f)==0.f);
  assert(rtengine::frontierApproximationCurve(c,2.f)==1.f);
  assert(rtengine::frontierApproximationCurve(c,std::numeric_limits<float>::quiet_NaN())==0.f);
 }
 assert(rtengine::frontierApproximationCurve(0,.5f)>rtengine::frontierApproximationCurve(2,.5f));
 std::cout<<"PASS: sampled Frontier curves are finite, monotonic, bounded and preserve endpoints\n";
}
