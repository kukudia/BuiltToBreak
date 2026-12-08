#include "Combat/ProjectileLead.h"

namespace BTB::Combat
{
FVector ResolveProjectileAim(const FVector& Muzzle, const FVector& Target, const FVector& MuzzleVelocity,
    const FVector& TargetVelocity, double Speed, double Lifetime, double Range)
{
    const FVector Offset = Target - Muzzle;
    const double C = Offset.SizeSquared();
    if (!(Speed > 0 && Lifetime > 0 && Range > 0 && C > UE_SMALL_NUMBER))
    {
        return Target;
    }

    const FVector RelativeVelocity = TargetVelocity - MuzzleVelocity;
    const double VelocitySquared = RelativeVelocity.SizeSquared();
    const double SpeedSquared = FMath::Square(Speed);
    const double A = VelocitySquared - SpeedSquared;
    const double B = 2 * FVector::DotProduct(Offset, RelativeVelocity);
    double Time = TNumericLimits<double>::Max();
    if (FMath::Abs(A) <= UE_DOUBLE_SMALL_NUMBER * FMath::Max(VelocitySquared, SpeedSquared))
    {
        if (B < 0)
        {
            Time = -C / B;
        }
    }
    else
    {
        const double Discriminant = B * B - 4 * A * C;
        if (Discriminant >= 0)
        {
            // Compute the second root from the product of roots to avoid subtracting nearly equal values.
            const double Root = FMath::Sqrt(Discriminant);
            const double Q = -0.5 * (B + (B >= 0 ? Root : -Root));
            const double First = Q / A;
            const double Second = Q != 0 ? C / Q : 0;
            if (First > 0) Time = First;
            if (Second > 0) Time = FMath::Min(Time, Second);
        }
    }
    if (!(Time > 0 && Time <= Lifetime))
    {
        return Target;
    }

    const FVector RelativeAim = Offset + RelativeVelocity * Time;
    const FVector WorldVelocity = RelativeAim.GetSafeNormal() * Speed + MuzzleVelocity;
    return WorldVelocity.Size() * Time <= Range ? Muzzle + RelativeAim : Target;
}
}
