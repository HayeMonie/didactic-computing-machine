#pragma once

#include <array>

namespace LongRun
{
struct Obstacle
{
    int Pin,Style;
    double X,Y,R,L,A;
    int Motion;
    double PX,PY,AX,AY,Om,Ph,Base;
    int Surf;
    double Kick,Drive;
    int Kind;
    double E,Fr;
};

constexpr double OriginalFinish=14177.81617605;
constexpr double OriginalGoal=OriginalFinish+3120.;
constexpr double GallerySeam=1994.779735895, CascadeSeam=9891.108624463, CrownSeam=12430.81617605;
constexpr double GalleryLength=900., IceLength=950., WindLength=950., ApproachLength=1000.;
constexpr double CascadeLength=IceLength+WindLength;
constexpr double SpringGardenStart=GallerySeam;
constexpr double CascadeStart=CascadeSeam+GalleryLength;
constexpr double WindTerracesStart=CascadeStart+IceLength;
constexpr double ApproachStart=CrownSeam+GalleryLength+CascadeLength;

constexpr double CourseY(double Y)
{
    // Translate old layout coordinates at clear joins. Obstacles retain their pitch and motion.
    return Y+(Y>=GallerySeam?GalleryLength:0.)+(Y>=CascadeSeam?CascadeLength:0.)+(Y>=CrownSeam?ApproachLength:0.);
}

enum class ELayout { Springs, Ice, Wind, Funnel };
struct FSection
{
    double Start;
    const TCHAR* Name;
    int Act,Surf;
    ELayout Layout;
    bool bMirror=false;
    const TCHAR* Title=nullptr;
    const TCHAR* Hint=nullptr;
};

constexpr FSection ExtendedSections[]={
    {SpringGardenStart,TEXT("SPRING GARDEN"),0,0,ELayout::Springs,false,TEXT("弹簧钉阵"),TEXT("错排弹簧钉会打散球群")},
    {CascadeStart,TEXT("ICE TERRACES"),3,1,ELayout::Ice,true,TEXT("冰面阶梯"),TEXT("冰蓝斜坡保速，挡钉改变落点")},
    {WindTerracesStart,TEXT("WIND TERRACES"),3,0,ELayout::Wind,false,TEXT("风区阶梯"),TEXT("穿过风区会被吹向相邻坡道")},
    {ApproachStart,TEXT("CROWN APPROACH"),5,0,ELayout::Funnel,false,TEXT("王冠引道"),TEXT("两块斜坡把球引向圆盘入口")}
};

template <typename FAdd>
constexpr void VisitExtendedParts(FAdd Add)
{
    for(const FSection& Section:ExtendedSections)
    {
        const auto X=[&](double Col){return Section.bMirror?600.-Col:Col;};
        const auto Angle=[&](double A){return Section.bMirror?3.141592653589793-A:A;};
        const auto Ramp=[&](double Col,double Offset,double Length,double A,double Drive=0.)
        {
            Add({0,Drive==0.?2:8,X(Col),Section.Start+Offset,5.3,Length,Angle(A),
                0,0,0,0,0,0,0,0,Section.Surf,0,Drive,1,.34,1.});
        };
        const auto Pin=[&](double Col,double Offset,double Radius,double Kick=0.)
        {
            Add({1,Kick==0.?0:1,X(Col),Section.Start+Offset,Radius,0,0,
                0,0,0,0,0,0,0,0,0,Kick,0,6,.78,1.});
        };
        const auto Arm=[&](double Col,double Offset,double Length,double A,double Rate)
        {
            const double Y=Section.Start+Offset;
            Add({0,3,X(Col),Y,6.,Length,Angle(A),
                2,X(Col),Y,0,0,Section.bMirror?-Rate:Rate,0,Angle(A),0,0,0,14,.58,1.});
        };
        const auto PinRow=[&](double Y,int Row)
        {
            for(int I=0;I<6;++I)
                Pin(57.+I*92.+Row%2*31.,Y+((I+Row)%3)*18.,7.+(I+Row)%3);
        };
        const auto Split=[&](double Y)
        {
            Ramp(138.,Y,215.,.55);
            Ramp(464.,Y+30.,216.,2.61);
        };

        switch(Section.Layout)
        {
        case ELayout::Springs:
            for(int Row=0;Row<5;++Row){
                PinRow(82.+Row*144.,Row);
                Pin(Row%2?173.:428.,143.+Row*144.,14.,235.+Row*8.);
                Pin(Row%2?412.:221.,171.+Row*144.,17.,262.+Row*6.);
            }
            Split(814.);
            break;
        case ELayout::Ice:
            for(int Row=0;Row<5;++Row){
                const double Y=126.+Row*157.;
                Ramp(Row%2?379.:220.,Y,362.,Row%2?2.68:.47);
                Pin(Row%2?68.:530.,Y+9.,8.);
                Pin(Row%2?145.:454.,Y+31.,8.);
            }
            break;
        case ELayout::Wind:
            for(int Row=0;Row<4;++Row){
                const double Y=95.+Row*205.;
                Split(Y);
                Pin(88.+Row%2*33.,Y+102.,11.);
                Pin(312.,Y+132.,9.);
                Pin(518.-Row%2*29.,Y+110.,11.);
            }
            break;
        case ELayout::Funnel:
            for(int Row=0;Row<5;++Row) PinRow(74.+Row*128.,Row);
            Arm(248.,720.,104.,.35,1.15);
            Arm(363.,781.,103.,1.12,-1.06);
            Ramp(128.,ApproachLength-160.,299.025,.605);
            Ramp(472.,ApproachLength-160.,299.025,2.537);
            break;
        }
    }
}

constexpr auto MakeExtendedParts()
{
    constexpr auto Count=[]()
    {
        size_t Number=0;
        VisitExtendedParts([&](Obstacle){++Number;});
        return Number;
    }();
    std::array<Obstacle,Count> Parts{};
    size_t Next=0;
    VisitExtendedParts([&](Obstacle Part){Parts[Next++]=Part;});
    return Parts;
}
}
