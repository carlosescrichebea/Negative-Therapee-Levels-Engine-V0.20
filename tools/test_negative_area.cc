/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "rtgui/negativeareaselection.h"
#include "rtengine/negativelevels.h"
#include <cassert>
#include <iostream>
int main() {
    const std::array<double,4> start{{20.,30.,80.,90.}};
    for (int i=0;i<8;++i) {
        auto r=resizeNegativeArea(start,i,7.,9.,120.,140.,false);
        assert(r[0]>=0 && r[1]>=0 && r[2]<=120 && r[3]<=140 && r[0]<r[2] && r[1]<r[3]);
        auto c=resizeNegativeArea(start,i,7.,9.,120.,140.,true);
        assert(c[0]+c[2]==100. && c[1]+c[3]==120.);
        for (double delta : {-10000.,10000.}) {
            auto edge=resizeNegativeArea(start,i,delta,delta,120.,140.,true);
            assert(edge[0]>=0 && edge[1]>=0 && edge[2]<=120 && edge[3]<=140);
            assert(edge[2]-edge[0]>=1. && edge[3]-edge[1]>=1.);
            assert(edge[0]+edge[2]==100. && edge[1]+edge[3]==120.);
            auto normal=resizeNegativeArea(start,i,delta,delta,120.,140.,false);
            assert(normal[0]>=0 && normal[1]>=0 && normal[2]<=120 && normal[3]<=140);
            assert(normal[2]-normal[0]>=1. && normal[3]-normal[1]>=1.);
        }
    }
    assert((resizeNegativeArea(start,3,10.,99.,120.,140.,false)==std::array<double,4>{{20.,30.,90.,90.}}));
    assert((resizeNegativeArea(start,1,99.,10.,120.,140.,true)==std::array<double,4>{{20.,40.,80.,80.}}));
    assert((moveNegativeArea(start,10.,-5.,120.,140.)==std::array<double,4>{{30.,25.,90.,85.}}));
    assert((moveNegativeArea(start,-1000.,1000.,120.,140.)==std::array<double,4>{{0.,80.,60.,140.}}));
    assert((moveNegativeArea(start,1000.,-1000.,120.,140.)==std::array<double,4>{{60.,0.,120.,60.}}));
    const std::array<double,4> local{{0.15,0.2,0.75,0.8}};
    auto scaled=scaleNegativeArea(local,10.,30.);
    assert(std::abs(scaled[0]-0.3)<1e-12 && std::abs(scaled[2]-0.6)<1e-12);
    assert(std::abs(scaled[1]-0.35)<1e-12 && std::abs(scaled[3]-0.65)<1e-12);
    for(double percent : {0.,10.,49.}) {
        auto r=scaleNegativeArea(local,10.,percent);
        assert(r[0]>=0 && r[1]>=0 && r[2]<=1 && r[3]<=1);
        assert(std::abs(r[0]+r[2]-0.9)<1e-12 && std::abs(r[1]+r[3]-1.)<1e-12);
    }
    const std::array<double,4> full{{0.,0.,1.,1.}};
    assert((rtengine::negativeLevelsSampleRect(400,200,full,10.,true)==std::array<int,4>{{0,0,400,200}}));
    assert((rtengine::negativeLevelsSampleRect(400,200,full,10.)==std::array<int,4>{{40,20,360,180}}));
    std::cout << "PASS: eight handles, Alt resize, bounded translation, centered percentage scale and explicit full-image selection\n";
}
