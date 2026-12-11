#include "BogCourseEditorData.h"

namespace
{
using Kind = EBogCoursePart;
using Category = EBogCourseCategory;
using Shape = EBogCourseShape;

const FBogCoursePartInfo TrackParts[] = {
    {TEXT("起点"), TEXT("弹珠从这里落下。"), nullptr, nullptr, 0., 0., 0., 0.,
        FLinearColor(0.14f, 0.9f, 0.68f), Category::Track, Shape::Circle, 0., 0., 0., false, TEXT("start")},
    {TEXT("终点"), TEXT("弹珠向下穿过横线时完成试跑。"), TEXT("过线宽度（cm）"), nullptr, 50., 600., 0., 0.,
        FLinearColor(0.91f, 0.85f, 0.62f), Category::Track, Shape::Segment, 290., 0., 0., false, TEXT("goal finish")},
    {TEXT("传送带"), TEXT("沿箭头输送弹珠。负带速反转方向。"), TEXT("长度（cm）"), TEXT("带速（cm/s）"), 50., 480., -520., 520.,
        FLinearColor(0.13f, 0.68f, 0.95f), Category::Track, Shape::Segment, 200., 250., 0., true, TEXT("conveyor belt")},
    {TEXT("转盘"), TEXT("盘缘把接触的弹珠带向旋转方向。"), TEXT("直径（cm）"), TEXT("转速（°/s）"), 42., 260., -540., 540.,
        FLinearColor(0.69f, 0.42f, 0.93f), Category::Track, Shape::Circle, 126., 180., 0., true, TEXT("disk 转轮 旋转")},
    {TEXT("跳台"), TEXT("正面落到跳台时沿平台法线弹起。"), TEXT("长度（cm）"), TEXT("弹射速度（cm/s）"), 48., 360., 50., 630.,
        FLinearColor(0.98f, 0.54f, 0.21f), Category::Track, Shape::Segment, 142., 300., -16., true, TEXT("ramp spring 蓄簧 弹跳")},
    {TEXT("导流板"), TEXT("实体轨条，倾斜后引导弹珠。"), TEXT("长度（cm）"), nullptr, 38., 540., 0., 0.,
        FLinearColor(0.39f, 0.69f, 0.63f), Category::Track, Shape::Segment, 180., 0., -18., true, TEXT("rail 坡 斜坡 墙")},
    {TEXT("圆钉"), TEXT("固定圆钉，可重复摆成钉阵。"), TEXT("直径（cm）"), nullptr, 12., 75., 0., 0.,
        FLinearColor(0.88f, 0.69f, 0.4f), Category::Obstacle, Shape::Circle, 22., 0., 0., false, TEXT("peg 钉阵 发车")},
    {TEXT("旋转臂"), TEXT("整圈转动，接触时将运动传给弹珠。"), TEXT("臂长（cm）"), TEXT("转速（°/s）"), 40., 330., -540., 540.,
        FLinearColor(0.83f, 0.61f, 0.24f), Category::Obstacle, Shape::Segment, 145., 125., 0., true, TEXT("arm windmill 风车 转臂")},
    {TEXT("往复拨片"), TEXT("垂直于长边来回滑动。"), TEXT("长度（cm）"), TEXT("往返频率（Hz）"), 36., 280., 0., 3.,
        FLinearColor(0.8f, 0.56f, 0.42f), Category::Obstacle, Shape::Segment, 110., 0.65, 0., true, TEXT("slider 滑轨 滑动 滑刃")},
    {TEXT("摆杆"), TEXT("围绕中心往复摆动，最大摆幅 48°。"), TEXT("杆长（cm）"), TEXT("摆动频率（Hz）"), 45., 320., 0., 3.,
        FLinearColor(0.87f, 0.56f, 0.51f), Category::Obstacle, Shape::Segment, 120., 0.8, 0., true, TEXT("flipper swing 拨杆 王冠")},
    {TEXT("冰面坡"), TEXT("低摩擦坡面，保留横向速度。"), TEXT("长度（cm）"), nullptr, 38., 540., 0., 0.,
        FLinearColor(0.33f, 0.82f, 0.99f), Category::Track, Shape::Segment, 190., 0., -21., true, TEXT("ice 冰面 阶梯")},
    {TEXT("碎石坡"), TEXT("高摩擦坡面，接触后减速。"), TEXT("长度（cm）"), nullptr, 38., 540., 0., 0.,
        FLinearColor(0.79f, 0.63f, 0.42f), Category::Track, Shape::Segment, 180., 0., -23., true, TEXT("gravel 峡谷 砂 地面")},
    {TEXT("单向门"), TEXT("可从箭头反侧穿过，反向返回时挡住弹珠。"), TEXT("宽度（cm）"), nullptr, 40., 280., 0., 0.,
        FLinearColor(0.68f, 0.86f, 0.47f), Category::Obstacle, Shape::Segment, 124., 0., 0., true, TEXT("gate 门 限位")},
    {TEXT("透明导管"), TEXT("两条平行管壁约束弹珠。"), TEXT("管长（cm）"), TEXT("内宽（cm）"), 45., 500., 32., 160.,
        FLinearColor(0.34f, 0.81f, 0.79f), Category::Track, Shape::Tube, 155., 56., 75., true, TEXT("tube pipe 管道 透明管")},
    {TEXT("扳道器"), TEXT("弹珠碰到中间拨杆时切换岔路，可引导后续弹珠。"), TEXT("拨杆长（cm）"), TEXT("切换间隔（秒）"), 48., 240., 0.15, 2.,
        FLinearColor(0.91f, 0.59f, 0.29f), Category::Obstacle, Shape::Fork, 140., 0.6, 0., true, TEXT("fork switch 追兵 分流 分岔")},
    {TEXT("王冠落球盘"), TEXT("两侧弧形盘面把弹珠导向中央落孔。"), TEXT("盘宽（cm）"), TEXT("落孔宽（cm）"), 90., 400., 22., 100.,
        FLinearColor(0.94f, 0.7f, 0.27f), Category::Track, Shape::Crown, 230., 44., 0., true, TEXT("crown 圆盘 漏斗 落孔")},
    {TEXT("传送入口"), TEXT("传往同一通道编号的第一个出口。"), TEXT("直径（cm）"), TEXT("通道编号"), 24., 170., 1., 8.,
        FLinearColor(0.13f, 0.86f, 0.96f), Category::Effect, Shape::Zone, 55., 1., 0., true, TEXT("portal 门 回流井 折返井 传送门")},
    {TEXT("传送出口"), TEXT("编号与入口相同。角度决定弹珠离开的方向。"), TEXT("直径（cm）"), TEXT("通道编号"), 24., 170., 1., 8.,
        FLinearColor(0.65f, 0.46f, 0.98f), Category::Effect, Shape::Zone, 55., 1., -90., true, TEXT("portal 门 回流井 折返井 传送门")},
    {TEXT("弹簧传送槽"), TEXT("U 形挡板底部弹射。配上同号传送门即可接出赛道。"), TEXT("槽宽（cm）"), TEXT("弹射速度（cm/s）"), 100., 430., 60., 650.,
        FLinearColor(0.93f, 0.46f, 0.26f), Category::Track, Shape::Chute, 218., 350., 0., true, TEXT("spring chute U型 弹簧 王冠 终盘 风扇")}
};
static_assert(UE_ARRAY_COUNT(TrackParts) == int32(Kind::ItemSpring));
static_assert(int32(Kind::Count) - int32(Kind::ItemSpring) == int32(EBogItem::Count));
static_assert(int32(Kind::ItemSpring) == int32(Kind::ItemSpring) + int32(EBogItem::Spring));
static_assert(int32(Kind::ItemDisc) == int32(Kind::ItemSpring) + int32(EBogItem::Disc));
static_assert(int32(Kind::ItemTriangle) == int32(Kind::ItemSpring) + int32(EBogItem::Triangle));
static_assert(int32(Kind::ItemBox) == int32(Kind::ItemSpring) + int32(EBogItem::Box));
static_assert(int32(Kind::ItemBar) == int32(Kind::ItemSpring) + int32(EBogItem::Bar));
static_assert(int32(Kind::ItemWind) == int32(Kind::ItemSpring) + int32(EBogItem::Wind));
static_assert(int32(Kind::ItemCage) == int32(Kind::ItemSpring) + int32(EBogItem::Cage));
static_assert(int32(Kind::ItemBomb) == int32(Kind::ItemSpring) + int32(EBogItem::Bomb));
static_assert(int32(Kind::ItemGlue) == int32(Kind::ItemSpring) + int32(EBogItem::Glue));
static_assert(int32(Kind::ItemWell) == int32(Kind::ItemSpring) + int32(EBogItem::Well));
static_assert(int32(Kind::ItemPig) == int32(Kind::ItemSpring) + int32(EBogItem::Pig));
static_assert(int32(Kind::ItemBanana) == int32(Kind::ItemSpring) + int32(EBogItem::Banana));
static_assert(int32(Kind::ItemPuff) == int32(Kind::ItemSpring) + int32(EBogItem::Puff));
static_assert(int32(Kind::ItemJet) == int32(Kind::ItemSpring) + int32(EBogItem::Jet));
static_assert(int32(Kind::ItemBubble) == int32(Kind::ItemSpring) + int32(EBogItem::Bubble));
static_assert(int32(Kind::ItemBattery) == int32(Kind::ItemSpring) + int32(EBogItem::Battery));
static_assert(int32(Kind::ItemPower) == int32(Kind::ItemSpring) + int32(EBogItem::Power));
static_assert(int32(Kind::ItemSmash) == int32(Kind::ItemSpring) + int32(EBogItem::Smash));
static_assert(int32(Kind::ItemCrash) == int32(Kind::ItemSpring) + int32(EBogItem::Crash));
static_assert(int32(Kind::ItemCandy) == int32(Kind::ItemSpring) + int32(EBogItem::Candy));
static_assert(int32(Kind::ItemFlip) == int32(Kind::ItemSpring) + int32(EBogItem::Flip));

FBogCoursePartInfo ItemInfo(EBogItem Item)
{
    const auto& Def = BogItem(Item);
    FBogCoursePartInfo Info{Def.Name, Def.Detail, TEXT("直径（cm）"), nullptr, 18., 140., 0., 0., FLinearColor(.96f, .49f, .42f),
        Category::Effect, Shape::Zone, FMath::Max(18., Def.Radius), 0., 0., false, Def.Model};

    if (Def.Group == EBogItemGroup::Good || Def.Group == EBogItemGroup::Candy) Info.Color = FLinearColor(.38f, .88f, .52f);
    if (Def.IsSolid())
    {
        Info.Category = Category::Obstacle;
        Info.Color = FLinearColor(.32f, .75f, .78f);
        Info.Shape = Shape::Circle;
    }

    switch (Item)
    {
    case EBogItem::Spring:
        Info.PowerLabel = TEXT("弹射速度（cm/s）"); Info.PowerMin = 35.; Info.PowerMax = 650.; Info.DefaultPower = 325.;
        break;
    case EBogItem::Triangle:
        Info.Shape = Shape::Triangle; Info.SizeLabel = TEXT("外径（cm）"); Info.bAngle = true;
        break;
    case EBogItem::Box:
        Info.Shape = Shape::Box; Info.SizeLabel = TEXT("边长（cm）"); Info.bAngle = true;
        break;
    case EBogItem::Bar:
        Info.Shape = Shape::Segment; Info.SizeLabel = TEXT("长度（cm）"); Info.SizeMax = 480.; Info.DefaultSize = 110.; Info.bAngle = true;
        break;
    case EBogItem::Wind:
        Info.Description = TEXT("持续沿箭头吹风。风区长度可调。");
        Info.SizeLabel = TEXT("风区长度（cm）"); Info.SizeMin = 40.; Info.SizeMax = 400.; Info.DefaultSize = 135.;
        Info.PowerLabel = TEXT("风力（cm/s²）"); Info.PowerMin = 0.; Info.PowerMax = 1800.; Info.DefaultPower = 820.; Info.bAngle = true;
        Info.Color = FLinearColor(.24f, .77f, 1.f);
        break;
    case EBogItem::Bomb:
        Info.PowerLabel = TEXT("冲击速度（cm/s）"); Info.PowerMin = 25.; Info.PowerMax = 1200.; Info.DefaultPower = 630.;
        break;
    case EBogItem::Well:
        Info.PowerLabel = TEXT("引力（cm/s²）"); Info.PowerMin = 0.; Info.PowerMax = 2600.; Info.DefaultPower = 1250.;
        break;
    case EBogItem::Jet:
        Info.PowerLabel = TEXT("推进速度（cm/s）"); Info.PowerMin = 30.; Info.PowerMax = 900.; Info.DefaultPower = 420.; Info.DefaultAngle = -90.; Info.bAngle = true;
        break;
    case EBogItem::Candy:
        Info.PowerLabel = TEXT("属性变化"); Info.PowerMin = -1.; Info.PowerMax = 1.; Info.DefaultPower = 1.;
        break;
    default: break;
    }
    return Info;
}
}

TOptional<EBogItem> BogCourse::ItemType(EBogCoursePart Part)
{
    if (Part < Kind::ItemSpring || Part >= Kind::Count) return {};
    return EBogItem(int32(Part) - int32(Kind::ItemSpring));
}

const FBogCoursePartInfo& BogCourse::Info(EBogCoursePart Part)
{
    if (Part < Kind::ItemSpring) return TrackParts[int32(Part)];
    static const auto Items = []
    {
        TArray<FBogCoursePartInfo> Result;
        for (int32 I = 0; I < int32(EBogItem::Count); ++I) Result.Add(ItemInfo(EBogItem(I)));
        return Result;
    }();
    return Items[int32(Part) - int32(Kind::ItemSpring)];
}

FBogCoursePart BogCourse::MakePart(EBogCoursePart Part, FVector2D Position)
{
    const auto& Def = Info(Part);
    FBogCoursePart Result;
    Result.Kind = Part;
    Result.Position = Position;
    Result.Size = Def.DefaultSize;
    Result.Power = Def.DefaultPower;
    Result.Angle = Def.DefaultAngle;
    return Result;
}

FVector2D BogCourse::Direction(const FBogCoursePart& Part, double ExtraAngle)
{
    return BogItemAngleAxis(Part.Angle + ExtraAngle);
}

FVector2D BogCourse::ClampMachineSize(FVector2D Dimensions)
{
    return {FMath::Clamp(Dimensions.X, MinMachineSize, MaxMachineSize), FMath::Clamp(Dimensions.Y, MinMachineSize, MaxMachineSize)};
}

FBogCoursePart BogCourse::MovingPart(const FBogCoursePart& Part, double Time, bool bSwitched)
{
    auto Pose = Part;
    switch (Part.Kind)
    {
    case Kind::Arm: Pose.Angle += FMath::Fmod(Time * Part.Power, 360.); break;
    case Kind::Slider:
        Pose.Position += Direction(Part, 90.) * FMath::Min(75., Part.Size * .38) * FMath::Sin(Time * Part.Power * UE_TWO_PI);
        break;
    case Kind::Flipper: Pose.Angle += 48. * FMath::Sin(Time * Part.Power * UE_TWO_PI); break;
    case Kind::Fork: Pose.Angle += bSwitched ? 28. : -28.; break;
    default: break;
    }
    return Pose;
}

BogCourse::FSegments BogCourse::Segments(const FBogCoursePart& Part)
{
    FSegments Result;
    const auto Along = Direction(Part);
    const FVector2D Up(-Along.Y, Along.X);
    const double H = Part.Size * .5;
    const auto Point = [&](double X, double Y) { return Part.Position + Along * X + Up * Y; };
    const auto Add = [&](double X1, double Y1, double X2, double Y2) { Result.Add({Point(X1, Y1), Point(X2, Y2)}); };
    switch (Info(Part.Kind).Shape)
    {
    case Shape::Segment:
    case Shape::Fork: Add(-H, 0., H, 0.); break;
    case Shape::Triangle:
        Add(0., H, -.866 * H, -.5 * H);
        Add(-.866 * H, -.5 * H, .866 * H, -.5 * H);
        Add(.866 * H, -.5 * H, 0., H);
        break;
    case Shape::Box:
        Add(-H, -H, H, -H); Add(H, -H, H, H); Add(H, H, -H, H); Add(-H, H, -H, -H);
        break;
    case Shape::Tube:
    {
        const double Space = Part.Power * .5 + SurfaceHalfWidth;
        Add(-H, Space, H, Space); Add(-H, -Space, H, -Space);
        break;
    }
    case Shape::Crown:
    {
        const double Gap = FMath::Clamp(Part.Power*.5 + SurfaceHalfWidth, 17., H - 10.);
        for (const double Side : {-1., 1.})
        {
            Add(Side * H, H * .35, Side * H * .72, 0.);
            Add(Side * H * .72, 0., Side * Gap, -H * .26);
        }
        break;
    }
    case Shape::Chute:
        Add(-H, H, -H, -H * .18); Add(-H, -H * .18, -H * .55, -H * .52);
        Add(-H * .55, -H * .52, H * .55, -H * .52); Add(H * .55, -H * .52, H, -H * .18);
        Add(H, -H * .18, H, H);
        break;
    default: break;
    }
    return Result;
}

bool BogCourse::HitPart(const FBogCoursePart& Part, FVector2D Point)
{
    if (Part.Kind == Kind::Start) return FVector2D::DistSquared(Part.Position, Point) <= FMath::Square(22.);
    const auto ShapeKind = Info(Part.Kind).Shape;
    if (ShapeKind == Shape::Circle || ShapeKind == Shape::Zone) return FVector2D::DistSquared(Part.Position, Point) <= FMath::Square(
        (Part.Kind == Kind::ItemWind ? 27. : Part.Size * .5) + 7.);
    if (ShapeKind == Shape::Triangle || ShapeKind == Shape::Box)
    {
        const auto D = Direction(Part);
        const auto Offset = Point - Part.Position;
        return FMath::Abs(FVector2D::DotProduct(D, Offset)) <= Part.Size * .5 + 6. &&
            FMath::Abs(FVector2D::CrossProduct(D, Offset)) <= Part.Size * .5 + 6.;
    }
    for (const auto& Edge : Segments(MovingPart(Part, 0., false)))
    {
        const auto Line = Edge.B - Edge.A;
        const double T = FMath::Clamp(FVector2D::DotProduct(Point - Edge.A, Line) / Line.SizeSquared(), 0., 1.);
        if (FVector2D::DistSquared(Point, Edge.A + Line * T) <= FMath::Square(17.)) return true;
    }
    return FVector2D::DistSquared(Part.Position, Point) <= FMath::Square(16.);
}

