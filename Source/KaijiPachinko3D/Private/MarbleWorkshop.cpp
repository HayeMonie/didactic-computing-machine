#include "MarbleWorkshop.h"

#include "Engine/Texture2D.h"
#include "Internationalization/BreakIterator.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace {
constexpr int ClassicPoints[6][8]={{6,10,2,4,4,7,8,4},{3,3,6,10,8,3,9,8},{7,7,5,3,7,6,6,6},
    {3,4,7,8,6,6,4,8},{8,8,3,3,5,7,7,8},{10,7,3,2,4,8,7,4}};
constexpr int PresetPoints[4][8]={{6,6,5,6,6,6,6,5},{3,3,4,8,8,7,7,6},{8,9,5,4,4,6,5,5},{5,5,4,6,5,8,5,8}};
const TCHAR* const StorageName=TEXT("BogMarbleWorkshopV1");
}
int FBogMarbleStats::Total() const
{
    int Sum=0;
    for(int N:Points)Sum+=FMath::Clamp(N,-1000,1000);
    return Sum;
}
bool FBogMarbleStats::Legal(bool bComplete) const
{
    if(Points.Num()!=Num)return false;
    for(int I=0;I<Num;++I)if(Points[I]<Min(I)||Points[I]>10)return false;
    const int Sum=Total();
    return Get(Size)+Get(Weight)<=17 && (bComplete?Sum==UMarbleWorkshopSave::Budget:Sum<=UMarbleWorkshopSave::Budget);
}
double FBogMarbleStats::Slope(double GravityAlong,int Surface) const
{
    return GravityAlong*((Surface==1?.49:.27)+(Get(Accel)-5.5)*.045);
}
double FBogMarbleStats::Landing(double NormalSpeed,double Grade) const
{
    return (Get(Turn)-5.5)*.025*NormalSpeed*FMath::Min(1.,Grade*4.);
}
FVector FBogMarbleStats::Drag(FVector Velocity) const
{
    const double Speed=Velocity.Size()/.49;
    double K=FMath::Max(.00012,.0016-(Get(Top)-2.)*.00018);
    if(bLegacyInertia&&Speed>500.)K*=.5;
    return -Velocity*(.06+K*Speed);
}
double FBogMarbleStats::TerrainDrag(int Surface) const
{
    const double A=FMath::Max(0.,(10.-Get(Adapt))/8.);
    if(Surface==2)return 1.8*(.25+.75*A);
    if(Surface==3)return 1.4*(.25+.75*A)*(1.+(6.-Get(Size))*.06);
    if(Surface==4)return 2.4*FMath::Clamp((Get(Weight)-2.)/8.,.05,1.)*(.2+.8*A);
    return 0.;
}
FBogMarbleStats FBogMarbleStats::Classic(int I)
{
    FBogMarbleStats Out;I=FMath::Max(I,0)%UE_ARRAY_COUNT(ClassicPoints);
    Out.Points.Reset();Out.Points.Append(ClassicPoints[I],Num);Out.bLegacyInertia=I==1;
    return Out;
}
FBogMarbleStats FBogMarbleStats::Preset(int I)
{
    FBogMarbleStats Out;
    Out.Points.Reset();Out.Points.Append(PresetPoints[FMath::Clamp(I,0,3)],Num);
    return Out;
}
FBogMarbleSpec FBogMarbleSpec::Draft(int I)
{
    FBogMarbleSpec O;
    O.Id=FGuid::NewGuid();O.Name=TEXT("青铜信使");O.Motto=TEXT("从侧路追上来。");O.Stats=FBogMarbleStats::Preset(I);
    return O;
}
FString FBogMarbleSpec::LimitText(const FString& Raw,int Limit)
{
    FString Out=Raw.Left(256);
    for(TCHAR& Ch:Out.GetCharArray())if(Ch!=0 && (Ch<32||Ch==127))Ch=TEXT(' ');
    TSharedRef<IBreakIterator> It=FBreakIterator::CreateCharacterBoundaryIterator();
    It->SetStringRef(Out);
    It->ResetToBeginning();
    for(int I=0;I<Limit;++I){
        const int32 Next=It->MoveToNext();
        if(Next==INDEX_NONE){It->ClearString();return Out;}
    }
    int32 End=It->GetCurrentPosition();It->ClearString();return Out.Left(End);
}
bool FBogMarbleSpec::Validate(bool bComplete) const
{
    return Id.IsValid() && !Name.TrimStartAndEnd().IsEmpty() && Name==LimitText(Name,12)
        && Motto==LimitText(Motto,24) && Pattern>=0 && Pattern<=6 && Face>=0 && Face<=6
        && TrailStyle<EBogTrailStyle::Count && Stats.Legal(bComplete);
}
FLinearColor FBogMarbleSpec::RaceColor() const
{
    FLinearColor C=FLinearColor::FromSRGBColor(Primary);
    if(C.GetLuminance()<.24f)C=FMath::Lerp(C,FLinearColor(.77f,.83f,.86f),.36f);
    C.A=1;return C;
}
int UMarbleWorkshopSave::Index(FGuid Id) const
{
    return Library.IndexOfByPredicate([Id](const FBogMarbleSpec& E){return E.Id==Id;});
}
void UMarbleWorkshopSave::Repair()
{
    TSet<FGuid> Known;
    Library.RemoveAll([&](const FBogMarbleSpec& P){if(!P.Validate(false)||Known.Contains(P.Id))return true;Known.Add(P.Id);return false;});
    if(Library.Num()>Capacity)Library.SetNum(Capacity);
    Slots.SetNum(Lanes);Known.Reset();
    for(auto& S:Slots){
        if(!S.Validate(bWorkshopPhysics)||Index(S.Id)==INDEX_NONE||Known.Contains(S.Id)){S={};continue;}
        Known.Add(S.Id);
    }
}
bool UMarbleWorkshopSave::CanUsePerformance() const
{
    for(const auto& S:Slots)if(S.Id.IsValid()&&!S.Validate(true))return false;
    return true;
}
bool UMarbleWorkshopSave::Apply(int Slot,const FBogMarbleSpec& Spec)
{
    if(!Slots.IsValidIndex(Slot)||Index(Spec.Id)==INDEX_NONE||!Spec.Validate(bWorkshopPhysics))return false;
    for(auto& S:Slots)if(S.Id==Spec.Id)S={};
    Slots[Slot]=Spec;return true;
}
bool UMarbleWorkshopSave::Remove(FGuid Id)
{
    const int I=Index(Id);if(I==INDEX_NONE)return false;
    Library.RemoveAt(I);for(auto& S:Slots)if(S.Id==Id)S={};return true;
}
UMarbleWorkshopSave* UMarbleWorkshopSave::Open()
{
    UMarbleWorkshopSave* S=nullptr;
    if(UGameplayStatics::DoesSaveGameExist(StorageName,0))S=Cast<UMarbleWorkshopSave>(UGameplayStatics::LoadGameFromSlot(StorageName,0));
    if(!S||S->Schema!=Version)S=NewObject<UMarbleWorkshopSave>();
    S->Repair();return S;
}
bool UMarbleWorkshopSave::Write()
{
    return bEphemeral||UGameplayStatics::SaveGameToSlot(this,StorageName,0);
}
namespace {
bool PatternAt(int Kind,double U,double V)
{
    const double A=U*UE_TWO_PI, B=V*UE_PI, S=FMath::Sin(B);
    switch(Kind){
    case 1:return FMath::Sin(B*5.4+S*.8*FMath::Sin(A)+.7*FMath::Sin(A*2.))>.37;
    case 2:return FMath::Sin(A*7.+.36*FMath::Sin(B*2.))>.44;
    case 3:return FMath::Square(FMath::Sin(A*6.)*.76)+FMath::Square(FMath::Sin(B*8.))<.23;
    case 4:return FMath::Sin(B*8.+FMath::Sin(A*3.)*2.1)>.47;
    case 5:return FMath::Abs(FMath::Sin(A*3.)+.42*FMath::Sign(FMath::Sin(B*7.)))<.21;
    case 6:return FMath::Sin(A*8.+B*10.)*FMath::Sin(A*8.-B*10.)>.36;
    default:return false;
    }
}
bool FaceAt(int Kind,double U,double V)
{
    if(!Kind)return false;
    double X=FMath::Fmod(U+.25,.5)-.25;
    X*=6.2;double Y=(V-.5)*3.2;
    if(FMath::Abs(X)>.64||FMath::Abs(Y)>.52)return false;
    const double EyeY=-.19;
    for(int Side:{-1,1}){
        double H=X-.223*Side;
        double Dy=Y-EyeY+(Kind==4?.52*H*Side:0.);
        if(Kind==6){if(FMath::Abs(H)+FMath::Abs(Dy)<.092&&(FMath::Abs(H)<.033||FMath::Abs(Dy)<.033))return true;}
        else if(Kind==3){if(FMath::Abs(H)<.14 && Dy>-.065 && Dy<.045-FMath::Abs(H)*.25)return true;}
        else if(FMath::Square(H)+FMath::Square(Dy*(Kind==5?3.1:1.))<FMath::Square(Kind==2?.073:.053))return true;
    }
    if(Kind==2)return FMath::Square(X)+FMath::Square((Y-.20)*1.17)<.073*.073;
    if(Kind==5)return FMath::Abs(X)<.096 && FMath::Abs(Y-.22)<.026;
    double Arch=Kind==4?.16+X*X*1.7:.255-X*X*2.3;
    return FMath::Abs(X)<(Kind==3?.13:.229)&&FMath::Abs(Y-Arch)<.021;
}
}
UTexture2D* BogMarblePaint::Bake(const FBogMarbleSpec& S)
{
    constexpr int W=384,H=192;
    TArray<FColor> Tex;Tex.SetNumUninitialized(W*H);
    const auto Ink=FLinearColor::FromSRGBColor(S.Primary).GetLuminance()>.16f?FColor(19,29,32):FColor(250,235,192);
    for(int Y=0;Y<H;++Y)for(int X=0;X<W;++X){
        int R=0,G=0,B=0;
        for(int J=0;J<2;++J)for(int I=0;I<2;++I){
            const double U=(X+.25+.5*I)/W,V=(Y+.25+.5*J)/H;
            auto C=FaceAt(S.Face,U,V)?Ink:(PatternAt(S.Pattern,U,V)?S.Accent:S.Primary);
            R+=C.R;G+=C.G;B+=C.B;
        }
        Tex[Y*W+X]=FColor(R/4,G/4,B/4,255);
    }
    auto* T=UTexture2D::CreateTransient(W,H,PF_B8G8R8A8,NAME_None,TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Tex.GetData()),Tex.Num()*sizeof(FColor)));
    if(T){T->SRGB=true;T->AddressX=TA_Wrap;T->AddressY=TA_Clamp;T->Filter=TF_Bilinear;T->UpdateResource();}
    return T;
}
void BogMarblePaint::Apply(UMaterialInstanceDynamic* Mat,UTexture2D* Texture)
{
    if(!Mat||!Texture)return;
    Mat->SetScalarParameterValue(TEXT("UseTexture"),1.);
    Mat->SetTextureParameterValue(TEXT("Albedo"),Texture);
}
UMaterialInterface* BogMarblePaint::Material()
{
    return LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_BogWorkshopBall.M_BogWorkshopBall"));
}
