// The controller exclusively owns workshop camera translation; no implicit WASD/arrow movement remains.
#include "Build/BTBWorkshopPawn.h"

ABTBWorkshopPawn::ABTBWorkshopPawn()
{
    bAddDefaultMovementBindings = false;
}
