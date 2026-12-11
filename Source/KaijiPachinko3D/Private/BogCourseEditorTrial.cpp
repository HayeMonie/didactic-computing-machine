#include "BogCourseEditorData.h"
#include "Algo/Count.h"

namespace
{
using namespace BogCourse;
using Kind = EBogCoursePart;
using Shape = EBogCourseShape;

double Attr(const FTrialBall& Ball, EBogCandy Attribute, double Scale = .07)
{
    return 1. + Scale * Ball.Effects.Attr[int32(Attribute)];
}

double SegmentFraction(FVector2D Position, const FSegment& Segment)
{
    const FVector2D Vector = Segment.B - Segment.A;
    const double LengthSquared = Vector.SizeSquared();
    return LengthSquared > UE_SMALL_NUMBER
        ? FMath::Clamp(FVector2D::DotProduct(Position - Segment.A, Vector) / LengthSquared, 0., 1.) : 0.;
}

bool SweepsSphere(FVector From, FVector To, FVector Center, double Radius)
{
    const FVector Path = To - From;
    const double LengthSquared = Path.SizeSquared();
    const double Fraction = LengthSquared > UE_SMALL_NUMBER
        ? FMath::Clamp(FVector::DotProduct(Center - From, Path) / LengthSquared, 0., 1.) : 0.;
    return FVector::DistSquared(From + Path * Fraction, Center) <= FMath::Square(Radius);
}

double ResolveContact(FTrialBall& Ball, FVector Normal, double Penetration, FVector SurfaceVelocity)
{
    Ball.Position += Normal * Penetration;
    const double Into = FVector::DotProduct(Ball.Velocity - SurfaceVelocity, Normal);
    if (Into < 0.)
        Ball.Velocity -= Normal * Into * (Into < -85. ? 1. + .26 * Attr(Ball, EBogCandy::Bounce) : 1.);
    return Into;
}

bool PushOut(FTrialBall& Ball, FVector Point, FVector FallbackNormal, double Radius,
    FVector SurfaceVelocity, FVector& Normal, double& Into)
{
    const FVector Offset = Ball.Position - Point;
    const double Distance = Offset.Size();
    const double Reach = Ball.Radius() + Radius;
    if (Distance >= Reach) return false;
    Normal = Distance > UE_SMALL_NUMBER ? Offset / Distance : FallbackNormal;
    Into = ResolveContact(Ball, Normal, Reach - Distance, SurfaceVelocity);
    return true;
}

bool PushOutCylinder(FTrialBall& Ball, const FBogCoursePart& Part, FVector Center, const FQuat& Tilt,
    FVector Up, FVector& Normal, double& Into)
{
    const FVector Local = Tilt.UnrotateVector(Ball.Position - Center);
    const double HalfDepth = Part.Kind == Kind::Disk ? 13. : 9.;
    const double Radius = Part.Size * .5;
    const FVector Radial(Local.X, Local.Y, 0.);
    const double Length = Radial.Size();
    const double Edge = Length - Radius;
    const double Cap = FMath::Abs(Local.Z) - HalfDepth;
    if (Edge > 0. || Cap > 0.)
    {
        FVector Closest = Edge > 0. ? Radial * (Radius / Length) : Radial;
        Closest.Z = FMath::Clamp(Local.Z, -HalfDepth, HalfDepth);
        return PushOut(Ball, Center + Tilt.RotateVector(Closest), Up, 0., FVector::ZeroVector, Normal, Into);
    }
    Normal = Cap > Edge ? Tilt.RotateVector(FVector(0., 0., Local.Z < 0. ? -1. : 1.)) :
        (Length > UE_SMALL_NUMBER ? Tilt.RotateVector(Radial / Length) : Up);
    Into = ResolveContact(Ball, Normal, Ball.Radius() - FMath::Max(Edge, Cap), FVector::ZeroVector);
    return true;
}
}

void FTrial::Reset(const FBogCustomCourse& Course)
{
    State = EState::Ready;
    Elapsed = Accumulator = 0.;
    Balls.Reset();
    bSpatial = Course.IsSpatial();
    Balls.AddDefaulted_GetRef().Position = Course.Parts[0].TrialPosition();
    Parts.Init(FPartState{}, Course.Parts.Num());
    LinkPortals(Course);
}

void FTrial::LinkPortals(const FBogCustomCourse& Course)
{
    int32 Exits[9];
    for (int32& Exit : Exits) Exit = INDEX_NONE;
    for (int32 I = 2; I < Course.Parts.Num(); ++I)
    {
        const auto& Part = Course.Parts[I];
        if (Part.Kind == Kind::PortalOut && Exits[int32(Part.Power)] == INDEX_NONE) Exits[int32(Part.Power)] = I;
    }
    for (int32 I = 2; I < Course.Parts.Num(); ++I)
        if (Course.Parts[I].Kind == Kind::PortalIn) Parts[I].PortalLink = Exits[int32(Course.Parts[I].Power)];
}

void FTrial::Launch(const FBogCustomCourse& Course, int32 BallCount)
{
    Reset(Course);
    BallCount = FMath::Clamp(BallCount, 1, 3);
    for (int32 I = 1; I < BallCount; ++I)
    {
        FVector P = Course.Parts[0].TrialPosition();
        P.X += I == 1 ? -23. : 23.;
        Balls.AddDefaulted_GetRef().Position = P;
    }
    State = EState::Running;
}

void FTrial::Boost()
{
    if (State != EState::Running || !Balls[0].IsActive()) return;
    auto& Ball = Balls[0];
    auto& Effects = Ball.Effects;
    if (Effects.Cage > Elapsed || Effects.Pig > Elapsed || Effects.SkillReady[0] > Elapsed) return;
    const double Steering = Attr(Ball, EBogCandy::Control);
    const FVector Aim = FVector(Ball.Velocity.X * Steering, FMath::Min(-80., Ball.Velocity.Y), Ball.Velocity.Z * Steering).GetSafeNormal();
    Ball.Velocity += Aim * (360. * Attr(Ball, EBogCandy::Accel));
    Effects.SkillReady[0] = Elapsed + (Effects.bNextCooldown ? 3. : 6.);
    Effects.bNextCooldown = false;
}

int32 FTrial::FinishedCount() const
{
    return int32(Algo::CountIf(Balls, [](const FTrialBall& Ball){ return Ball.FinishTime >= 0.; }));
}

bool FTrial::IsConsumed(int32 PartIndex) const { return Parts[PartIndex].bUsed; }
bool FTrial::IsSwitched(int32 PartIndex) const { return Parts[PartIndex].bSwitched; }
int32 FTrial::PortalExit(int32 PartIndex) const { return Parts[PartIndex].PortalLink; }

void FTrial::Advance(const FBogCustomCourse& Course, double DeltaSeconds)
{
    constexpr double Dt = 1. / 240.;
    Accumulator += FMath::Clamp(DeltaSeconds, 0., .1);
    while (State == EState::Running && Accumulator >= Dt)
    {
        Accumulator -= Dt;
        Step(Course, Dt);
    }
}

void FTrial::Step(const FBogCustomCourse& Course, double Dt)
{
    Elapsed += Dt;
    bool bActive = false;
    for (int32 I = 0; I < Balls.Num(); ++I)
    {
        if (Balls[I].IsActive()) StepBall(Course, I, Dt);
        bActive |= Balls[I].IsActive();
    }
    ResolveBallContacts();
    const double TrialLimit = FMath::Max(20., Course.Dimensions.Y / 280.);
    if (!bActive || Elapsed >= TrialLimit)
    {
        if (FinishedCount() > 0) State = EState::Finished;
        else State = bActive ? EState::TimedOut : EState::Missed;
    }
}

void FTrial::StepBall(const FBogCustomCourse& Course, int32 BallIndex, double Dt)
{
    auto& Ball = Balls[BallIndex];
    ApplyBallEffects(Ball, BallIndex, Dt);
    if (Ball.Effects.Cage > Elapsed) return;
    FVector Previous = Ball.Position;
    Ball.Velocity.Y -= 850. * Dt;
    Ball.Velocity *= 1. - .035 * Dt;
    Ball.Velocity = Ball.Velocity.GetClampedToMaxSize(1150. * Attr(Ball, EBogCandy::Top));
    Ball.Position += Ball.Velocity * Dt;

    for (int32 I = 2; I < Course.Parts.Num(); ++I)
    {
        const auto& Part = Course.Parts[I];
        auto& Runtime = Parts[I];
        const auto ShapeKind = Info(Part.Kind).Shape;
        const FVector2D PlaneAxis = Direction(Part);
        const FQuat Tilt = Part.TrialTilt();
        const FVector Axis = Tilt.RotateVector(FVector(PlaneAxis, 0.));
        const FVector Up = Tilt.RotateVector(FVector(-PlaneAxis.Y, PlaneAxis.X, 0.));
        const FVector DepthAxis = Tilt.GetAxisZ();
        const FVector Center = Part.TrialPosition();
        const double TriggerRadius = Part.Size * .5 + Ball.Radius();

        if (Part.Kind == Kind::ItemWind)
        {
            const FVector Offset = Ball.Position - Center;
            const double Along = FVector::DotProduct(Offset, Axis);
            if (Along >= 0. && Along <= Part.Size && FMath::Abs(FVector::DotProduct(Offset, Up)) <= BogWindHalfWidth &&
                FMath::Abs(FVector::DotProduct(Offset, DepthAxis)) <= BogWindHalfWidth)
                Ball.Velocity += Axis * (Part.Power * Dt / Attr(Ball, EBogCandy::Weight) / Attr(Ball, EBogCandy::Anchor));
            continue;
        }

        if (Runtime.ZoneUntil > Elapsed)
        {
            const FVector Towards = Center - Ball.Position;
            const double Distance = Towards.Size();
            if (Part.Kind == Kind::ItemWell && BallIndex != Runtime.Owner && Distance > 1. && Distance <= BogWellRadius)
                Ball.Velocity += Towards * (Part.Power * Dt / Distance / Attr(Ball, EBogCandy::Anchor));
            else if (Part.Kind == Kind::ItemGlue && Distance <= FMath::Max(28., Part.Size))
                Ball.Velocity *= FMath::Exp(-6. * Dt / Attr(Ball, EBogCandy::Adapt));
        }

        if (ShapeKind == Shape::Zone)
        {
            if (Part.Kind == Kind::PortalIn && Runtime.PortalLink != INDEX_NONE && Ball.PortalReady <= Elapsed &&
                SweepsSphere(Previous, Ball.Position, Center, TriggerRadius))
            {
                const auto& Exit = Course.Parts[Runtime.PortalLink];
                const FVector ExitAxis = Exit.TrialTilt().RotateVector(FVector(Direction(Exit), 0.));
                Ball.Position = Exit.TrialPosition() + ExitAxis * (Exit.Size * .5 + Ball.Radius() + 3.);
                Ball.Velocity = ExitAxis * FMath::Clamp(Ball.Velocity.Size(), 180., 900.);
                Ball.PortalReady = Elapsed + .35;
                Previous = Ball.Position;
            }
            else if (!Runtime.bUsed && SweepsSphere(Previous, Ball.Position, Center, TriggerRadius))
            {
                if (auto Item = ItemType(Part.Kind); Item.IsSet()) ApplyItem(Part, I, Item.GetValue(), BallIndex);
                if (Ball.Effects.Cage > Elapsed) break;
            }
            continue;
        }

        if (ShapeKind == Shape::Circle)
        {
            FVector Normal;
            double Into;
            const bool bContact = bSpatial ? PushOutCylinder(Ball, Part, Center, Tilt, Up, Normal, Into) :
                PushOut(Ball, Center, Up, Part.Size * .5, FVector::ZeroVector, Normal, Into);
            if (!bContact) continue;
            if (Part.Kind == Kind::ItemSpring && Into < -25. && Elapsed >= Runtime.JumpReady[BallIndex])
            {
                Ball.Velocity += Normal * (Part.Power * Attr(Ball, EBogCandy::Spring));
                Runtime.JumpReady[BallIndex] = Elapsed + .18;
            }
            if (Part.Kind == Kind::Disk)
            {
                const FVector Tangent = FVector::CrossProduct(Normal, DepthAxis);
                const double Target = -FMath::DegreesToRadians(Part.Power) * Part.Size * .5;
                const double Slip = Target - FVector::DotProduct(Ball.Velocity, Tangent);
                Ball.Velocity += Tangent * Slip * (Into < -30. ? .43 : 1. - FMath::Exp(-14. * Dt));
            }
            continue;
        }

        if (Part.Kind == Kind::Gate && FVector::DotProduct(Ball.Velocity, Up) <= 0.) continue;
        const auto Pose = MovingPart(Part, Elapsed, Runtime.bSwitched);
        const auto OldPose = MovingPart(Part, Elapsed - Dt, Runtime.bSwitched);
        const FSegments Edges = Segments(Pose);
        const bool bMoving = Part.Kind == Kind::Arm || Part.Kind == Kind::Flipper || Part.Kind == Kind::Slider;
        const FSegments OldEdges = bMoving ? Segments(OldPose) : FSegments{};
        const auto ToWorld = [&](FVector2D Point, double Depth)
        {
            return Center + Tilt.RotateVector(FVector(Point - Part.Position, Depth));
        };
        const double CoreHalfDepth = Part.Kind == Kind::Rail || Part.Kind == Kind::Belt || Part.Kind == Kind::Jump ? 7. : 0.;
        for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
        {
            const auto& Segment = Edges[Edge];
            const FVector Local = Tilt.UnrotateVector(Ball.Position - Center);
            const double Fraction = SegmentFraction(Part.Position + FVector2D(Local.X, Local.Y), Segment);
            const double Depth = FMath::Clamp(Local.Z, -CoreHalfDepth, CoreHalfDepth);
            const FVector Contact = ToWorld(FMath::Lerp(Segment.A, Segment.B, Fraction), Depth);
            const FVector Motion = bMoving
                ? (Contact - ToWorld(FMath::Lerp(OldEdges[Edge].A, OldEdges[Edge].B, Fraction), Depth)) / Dt : FVector::ZeroVector;
            FVector Normal;
            double Into;
            if (!PushOut(Ball, Contact, Up, SurfaceHalfWidth, Motion, Normal, Into)) continue;
            if (Part.Kind == Kind::Fork && Into < -25. && Elapsed >= Runtime.SwitchReadyAt)
            {
                Runtime.bSwitched = !Runtime.bSwitched;
                Runtime.SwitchReadyAt = Elapsed + Part.Power;
            }
            const bool bJump = Part.Kind == Kind::Jump || (Part.Kind == Kind::SpringChute && Edge == 2);
            if (bJump && Into < -32. && FVector::DotProduct(Normal, Up) > .55 && Elapsed >= Runtime.JumpReady[BallIndex])
            {
                Ball.Velocity += Normal * (Part.Power * Attr(Ball, EBogCandy::Spring));
                Runtime.JumpReady[BallIndex] = Elapsed + .3;
            }

            const FVector Tangent = FVector::CrossProduct(Normal, DepthAxis).GetSafeNormal();
            const double Current = FVector::DotProduct(Ball.Velocity, Tangent);
            if (Part.Kind == Kind::Belt)
            {
                const double Target = FVector::DotProduct(Axis, Tangent) * Part.Power;
                Ball.Velocity += Tangent * (Target - Current) * (1. - FMath::Exp(-14. * Dt));
            }
            if (Part.Kind == Kind::Gravel)
            {
                if (Into < -65.) Ball.Velocity -= Tangent * Current * .25;
                // Keep enough slip for the marble to keep moving on a shallow slope.
                Ball.Velocity -= Tangent * Current * (1. - FMath::Exp(-3.3 * Dt / Attr(Ball, EBogCandy::Adapt)));
            }
            if (Part.Kind == Kind::Rail || Part.Kind == Kind::ItemBar)
                Ball.Velocity -= Tangent * Current * (1. - FMath::Exp(-.38 * Dt / Attr(Ball, EBogCandy::Slick)));
            if (bMoving && Into < -50.) Ball.Velocity += Motion.GetClampedToMaxSize(420.) * .13;
        }
    }

    const FVector2D Limits = Course.Dimensions * .5 - FVector2D(Ball.Radius() + 2., Ball.Radius() + 2.);
    if (FMath::Abs(Ball.Position.X) > Limits.X)
    {
        Ball.Position.X = FMath::Clamp(Ball.Position.X, -Limits.X, Limits.X);
        if (Ball.Position.X * Ball.Velocity.X > 0.) Ball.Velocity.X *= -.48;
    }
    if (Ball.Position.Y > Limits.Y)
    {
        Ball.Position.Y = Limits.Y;
        Ball.Velocity.Y = -FMath::Abs(Ball.Velocity.Y) * .45;
    }

    const auto& Goal = Course.Parts[1];
    if (Previous.Y >= Goal.Position.Y && Ball.Position.Y < Goal.Position.Y)
    {
        const double Fraction = (Previous.Y - Goal.Position.Y) / (Previous.Y - Ball.Position.Y);
        const double CrossingX = FMath::Lerp(Previous.X, Ball.Position.X, Fraction);
        const double CrossingDepth = FMath::Lerp(Previous.Z, Ball.Position.Z, Fraction);
        if (FMath::Abs(CrossingX - Goal.Position.X) <= Goal.Size * .5 &&
            FMath::Abs(CrossingDepth - Goal.Depth) <= FinishHalfDepth + Ball.Radius())
        {
            Ball.Position = {CrossingX, Goal.Position.Y, CrossingDepth};
            Ball.FinishTime = Elapsed - (1. - Fraction) * Dt;
        }
    }
    if (Ball.IsActive() && Ball.Position.Y < -Limits.Y) Ball.bMissed = true;
}

void FTrial::ApplyItem(const FBogCoursePart& Part, int32 PartIndex, EBogItem Item, int32 BallIndex)
{
    auto& Ball = Balls[BallIndex];
    auto& Effects = Ball.Effects;
    auto& Runtime = Parts[PartIndex];
    const auto Group = BogItem(Item).Group;
    if ((Item == EBogItem::Smash || Item == EBogItem::Crash) && LeadingTarget(BallIndex) == INDEX_NONE) return;
    Runtime.bUsed = true;
    if (Group == EBogItemGroup::Bad && Effects.Bubble > Elapsed)
    {
        Effects.Bubble = 0.;
        return;
    }
    switch (Item)
    {
    case EBogItem::Cage:
        Effects.Cage = Elapsed + 1.35;
        Effects.Ghost = Elapsed + 1.;
        Ball.Velocity = FVector::ZeroVector;
        break;
    case EBogItem::Bomb:
        for (auto& Other : Balls)
        {
            if (!Other.IsActive() || Other.Effects.Cage > Elapsed) continue;
            const auto Offset = Other.Position - Part.TrialPosition();
            const double Distance = Offset.Size();
            if (Distance > BogBombRadius) continue;
            const auto Away = Distance > 1. ? Offset / Distance : FVector(0., -1., 0.);
            Other.Velocity += Away * Part.Power * (1. - .45 * Distance / BogBombRadius) /
                Attr(Other, EBogCandy::Weight) / Attr(Other, EBogCandy::Anchor);
        }
        break;
    case EBogItem::Glue:
        Ball.Velocity *= .2;
        Effects.Glue = Elapsed + 2.;
        Runtime.ZoneUntil = Elapsed + 3.5;
        break;
    case EBogItem::Well:
        Effects.Cage = Elapsed + .5;
        Ball.Velocity = FVector::ZeroVector;
        Runtime.Owner = BallIndex;
        Runtime.ZoneUntil = Elapsed + BogWellDuration;
        break;
    case EBogItem::Pig: Effects.Pig = Elapsed + 4.5; break;
    case EBogItem::Banana:
        Ball.Velocity *= 1.45;
        Effects.Confuse = Elapsed + 3.;
        Effects.Banana = Elapsed;
        break;
    case EBogItem::Puff:
        Effects.PuffLayers = FMath::Min(Effects.PuffLayers + 1, 3);
        Effects.Puff = Elapsed + 4.5;
        Ball.Velocity *= .76;
        break;
    case EBogItem::Flip: Ball.Velocity.X *= -1.; break;
    case EBogItem::Jet:
        Ball.JetImpulse = Part.TrialTilt().RotateVector(FVector(Direction(Part), 0.)) * Part.Power;
        Effects.JetAt = Elapsed + .2;
        break;
    case EBogItem::Bubble: Effects.Bubble = Elapsed + 3.; break;
    case EBogItem::Battery:
        if (Effects.SkillReady[0] > Elapsed + .3) Effects.SkillReady[0] = Elapsed + (Effects.SkillReady[0] - Elapsed) * .5;
        else Effects.bNextCooldown = true;
        break;
    case EBogItem::Power: Effects.Power = Elapsed + 7.; break;
    case EBogItem::Smash: Effects.SmashAt = Elapsed + .25; break;
    case EBogItem::Crash:
        Effects.CrashUntil = Elapsed + 3.;
        Effects.CrashJump = Elapsed + .35;
        Ball.Velocity.Y = 245.;
        break;
    case EBogItem::Candy:
        Effects.Attr[Part.Option] = FMath::Clamp(Effects.Attr[Part.Option] + int32(Part.Power), -6, 6);
        break;
    default: break;
    }
}

int32 FTrial::LeadingTarget(int32 BallIndex) const
{
    int32 Index = INDEX_NONE;
    double Lowest = Balls[BallIndex].Position.Y + 28.;
    for (int32 I = 0; I < Balls.Num(); ++I)
    {
        if (I != BallIndex && Balls[I].IsActive() && Balls[I].Position.Y < Lowest)
        {
            Lowest = Balls[I].Position.Y;
            Index = I;
        }
    }
    return Index;
}

void FTrial::ApplyBallEffects(FTrialBall& Ball, int32 BallIndex, double Dt)
{
    auto& Effects = Ball.Effects;
    if (Effects.Cage > Elapsed) return;
    if (Effects.Glue > Elapsed) Ball.Velocity *= FMath::Exp(-5. * Dt / Attr(Ball, EBogCandy::Adapt));
    if (Effects.Confuse > Elapsed)
    {
        Ball.Velocity.X += 520. * FMath::Sin((Elapsed - Effects.Banana) * 16.) * Dt / Attr(Ball, EBogCandy::Turn);
        if (Elapsed - Effects.Banana > .4) Ball.Velocity = Ball.Velocity.GetClampedToMaxSize(405.);
    }
    if (Effects.Pig > Elapsed) Ball.Velocity.X *= FMath::Exp(-1.8 * Dt);
    if (Effects.Puff <= Elapsed) Effects.PuffLayers = 0;
    Ball.PuffRadius = double(Effects.PuffLayers) * 2.5;
    if (Effects.PuffLayers) Ball.Velocity *= FMath::Exp(-.35 * Effects.PuffLayers * Dt);
    if (Effects.JetAt > 0. && Effects.JetAt <= Elapsed)
    {
        Ball.Velocity += Ball.JetImpulse * Attr(Ball, EBogCandy::Accel);
        Effects.JetAt = 0.;
        Effects.JetUntil = Elapsed + 1.5;
    }
    if (Effects.JetUntil > Elapsed) Ball.Velocity += Ball.JetImpulse * (.65 * Dt);
    if (Effects.SmashAt > 0. && Effects.SmashAt <= Elapsed)
    {
        Effects.SmashAt = 0.;
        Effects.SmashTarget = LeadingTarget(BallIndex);
        Effects.SmashUntil = Elapsed + 1.1;
    }
    if (Effects.SmashUntil > Elapsed && Balls.IsValidIndex(Effects.SmashTarget) && Balls[Effects.SmashTarget].IsActive())
    {
        auto& Target = Balls[Effects.SmashTarget];
        const auto Offset = Target.Position - Ball.Position;
        Ball.Velocity += Offset.GetSafeNormal() * (1650. * Dt);
        if (Offset.SizeSquared() < FMath::Square(Target.Radius() + Ball.Radius() + 5.))
        {
            Effects.SmashUntil = 0.;
            for (int32 I = 0; I < Balls.Num(); ++I)
            {
                if (I == BallIndex || !Balls[I].IsActive()) continue;
                const auto Away = Balls[I].Position - Ball.Position;
                if (Away.SizeSquared() < FMath::Square(105.))
                    Balls[I].Velocity += Away.GetSafeNormal() * (I == Effects.SmashTarget ? 540. : 270.);
            }
        }
    }
    if (Effects.CrashUntil > Elapsed && Effects.CrashJump > 0. && Effects.CrashJump <= Elapsed)
    {
        Effects.CrashJump = -1.;
        if (const int32 Target = LeadingTarget(BallIndex); Target != INDEX_NONE)
            Ball.Velocity = (Balls[Target].Position - Ball.Position + FVector(0., -45., 0.)).GetSafeNormal() * 740.;
    }
}

void FTrial::ResolveBallContacts()
{
    for (int32 I = 0; I < Balls.Num(); ++I)
    {
        auto& A = Balls[I];
        if (!A.IsActive() || A.Effects.Ghost > Elapsed) continue;
        for (int32 J = I + 1; J < Balls.Num(); ++J)
        {
            auto& B = Balls[J];
            if (!B.IsActive() || B.Effects.Ghost > Elapsed) continue;
            const FVector Offset = A.Position - B.Position;
            const double Distance = Offset.Size();
            const double Depth = A.Radius() + B.Radius() - Distance;
            if (Depth <= 0.) continue;
            const FVector Normal = Distance > UE_SMALL_NUMBER ? Offset / Distance : FVector::ForwardVector;
            const bool bAPinned = A.Effects.Cage > Elapsed, bBPinned = B.Effects.Cage > Elapsed;
            if (bAPinned && bBPinned) continue;
            if (!bAPinned) A.Position += Normal * (Depth * (bBPinned ? 1. : .5));
            if (!bBPinned) B.Position -= Normal * (Depth * (bAPinned ? 1. : .5));
            const double Into = FVector::DotProduct(B.Velocity - A.Velocity, Normal);
            if (Into <= 0.) continue;
            const double ImpactA = Attr(A, EBogCandy::Impact) * (A.Effects.Power > Elapsed ? 1.5 : 1.);
            const double ImpactB = Attr(B, EBogCandy::Impact) * (B.Effects.Power > Elapsed ? 1.5 : 1.);
            if (!bAPinned) A.Velocity += Normal * (Into * .68 * ImpactB / Attr(A, EBogCandy::Weight));
            if (!bBPinned) B.Velocity -= Normal * (Into * .68 * ImpactA / Attr(B, EBogCandy::Weight));
            if (A.Effects.CrashUntil > Elapsed && A.Effects.CrashJump < 0.)
            {
                A.Effects.CrashUntil = 0.;
                B.Velocity.Y += 440.;
            }
            if (B.Effects.CrashUntil > Elapsed && B.Effects.CrashJump < 0.)
            {
                B.Effects.CrashUntil = 0.;
                A.Velocity.Y += 440.;
            }
        }
    }
}
