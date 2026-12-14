#include "../SimpleGame/Monster.h"
#include "../SimpleGame/WeaponSpriteFrames.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main()
{
    using namespace WeaponSpriteFrames;
    assert(Direction({1,-1})==0 && Direction({-1,-1})==2);
    assert(Direction({-1,1})==4 && Direction({1,1})==6);
    for (int style=1;style<=2;++style)
    {
        const float total=WeaponMotion::Duration(style),release=total-WeaponMotion::Windup(style);
        assert(Pose(style,total)==0 && Pose(style,release+.001f)==2);
        assert(Pose(style,release)==3 && Pose(style,0)==5);
        for (int i=0;i<48;++i)
        {
            const auto &f=Frames[style-1][i];
            assert(f.x>=0 && f.y>=0 && f.x+f.width<=Width && f.y+f.height<=Height);
            assert(f.footX>=f.x && f.footX<=f.x+f.width && f.footY>=f.y && f.footY<=f.y+f.height);
            assert(Scales[style-1][i/6]>.3f && Scales[style-1][i/6]<1);
        }
    }
    std::cout << "PASS: 96 full-body frames, 8-direction mapping, ground anchors and release-aligned animation\n";
}
