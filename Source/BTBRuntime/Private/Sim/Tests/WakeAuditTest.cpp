// Covers the independent wake audit and its CSV report.
#include "Sim/WakeAudit.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

using namespace BTB::Sim;

namespace
{
FActivationSettings AuditSettings()
{
    FActivationSettings Settings;
    Settings.SleepSpeedCmPerSec = 1.0f;
    Settings.SleepDistanceCm = 30000.0f;
    Settings.WakeDistanceCm = 28000.0f;
    Settings.SleepDelaySeconds = 1.0f;
    return Settings;
}

FActivationInput QuietAuditInput()
{
    FActivationInput Input;
    Input.DistanceToPlayerCm = 40000.0f;
    return Input;
}

int32 RegisterSleeping(FActivationSet& Set, TArray<FActivationInput>& Inputs)
{
    const int32 Slot = Set.RegisterUnit();
    Inputs.SetNum(FMath::Max(Inputs.Num(), Slot + 1));
    Inputs[Slot] = QuietAuditInput();
    Set.Step(Inputs, 1.0f);
    return Slot;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWakeAuditTest, "BTB.Sim.WakeAudit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWakeAuditTest::RunTest(const FString& Parameters)
{
    FActivationSet Set(4, AuditSettings());
    TArray<FActivationInput> Inputs;
    const int32 Sleeping = RegisterSleeping(Set, Inputs);
    TestTrue(TEXT("Unit sleeps before the audit"), Set.GetState(Sleeping) == EUnitState::Sleeping);

    TArray<FWakeViolation> Violations;
    FWakeAudit::Verify(Set, Inputs, Violations);
    TestEqual(TEXT("A quiet sleeping unit passes the audit"), Violations.Num(), 0);

    // Changing an input without stepping the set is exactly the missed-wake situation the audit must expose.
    Inputs[Sleeping].bDamaged = true;
    FWakeAudit::Verify(Set, Inputs, Violations);
    if (!TestEqual(TEXT("Damage is reported"), Violations.Num(), 1))
    {
        return false;
    }
    TestEqual(TEXT("Violation names the slot"), Violations[0].Slot, Sleeping);
    TestTrue(TEXT("Violation names the damage reason"), Violations[0].ExpectedReason == EWakeReason::Damage);
    TestTrue(TEXT("Violation records the sleeping state"), Violations[0].State == EUnitState::Sleeping);

    Inputs[Sleeping].bDamaged = false;
    Inputs[Sleeping].DistanceToPlayerCm = 28000.0f;
    FWakeAudit::Verify(Set, Inputs, Violations);
    TestTrue(TEXT("Player proximity is reported"),
        Violations.Num() == 1 && Violations[0].ExpectedReason == EWakeReason::PlayerProximity);

    Inputs[Sleeping].DistanceToPlayerCm = 40000.0f;
    Inputs[Sleeping].bInWeaponRange = true;
    FWakeAudit::Verify(Set, Inputs, Violations);
    TestTrue(TEXT("Weapon range is reported"),
        Violations.Num() == 1 && Violations[0].ExpectedReason == EWakeReason::WeaponRange);

    Inputs[Sleeping].bInWeaponRange = false;
    Inputs[Sleeping].bHasPendingOrders = true;
    FWakeAudit::Verify(Set, Inputs, Violations);
    TestTrue(TEXT("Order change is reported"),
        Violations.Num() == 1 && Violations[0].ExpectedReason == EWakeReason::OrderChange);

    Inputs[Sleeping].bHasPendingOrders = false;
    Set.QueueWake(Sleeping, EWakeReason::NeighborStateChange);
    FWakeAudit::Verify(Set, Inputs, Violations);
    TestTrue(TEXT("Queued neighbor change is reported"),
        Violations.Num() == 1 && Violations[0].ExpectedReason == EWakeReason::NeighborStateChange);

    // Active units are outside this audit's contract even when their inputs would wake them.
    const int32 Active = Set.RegisterUnit();
    Inputs.SetNum(FMath::Max(Inputs.Num(), Active + 1));
    Inputs[Active] = QuietAuditInput();
    Inputs[Active].bDamaged = true;
    FWakeAudit::Verify(Set, Inputs, Violations);
    TestEqual(TEXT("Only sleeping units are audited"), Violations.Num(), 1);
    TestEqual(TEXT("The sleeping unit is the one reported"), Violations[0].Slot, Sleeping);

    // Verify post-step auditing can still see an event that has left the live mask.
    TArray<uint8> PreStepMasks;
    PreStepMasks.SetNumZeroed(Set.GetCapacity());
    PreStepMasks[Sleeping] = Set.GetPendingWakeMask(Sleeping);
    Set.Step(Inputs, 0.0f);
    FWakeAudit::Verify(Set, Inputs, Violations, PreStepMasks);
    TestTrue(TEXT("A correctly handled wake is not a violation"), Violations.IsEmpty());
    Set.Step(Inputs, 1.0f);
    FWakeAudit::Verify(Set, Inputs, Violations, PreStepMasks);
    TestTrue(TEXT("A sleeping unit with a captured event is still reported"),
        Violations.Num() == 1 && Violations[0].ExpectedReason == EWakeReason::NeighborStateChange);

    // CSV report uses the fixed header and names both the state and reason.
    auto& Files = IFileManager::Get();
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("WakeTests") / FGuid::NewGuid().ToString();
    if (!TestTrue(TEXT("Create audit directory"), Files.MakeDirectory(*Dir, true)))
    {
        return false;
    }
    struct FCleanup
    {
        FString Dir;
        ~FCleanup() { IFileManager::Get().DeleteDirectory(*Dir, false, true); }
    } Cleanup{Dir};

    const FString Path = Dir / TEXT("wake.csv");
    if (!TestTrue(TEXT("Audit report writes"), FWakeAudit::WriteCsv(Path, Violations)))
    {
        return false;
    }
    FString Report;
    if (!TestTrue(TEXT("Audit report reads back"), FFileHelper::LoadFileToString(Report, *Path)))
    {
        return false;
    }
    TestTrue(TEXT("Report starts with the fixed header"),
        Report.StartsWith(TEXT("slot,state,expectedReason\n")));
    TestTrue(TEXT("Report names the sleeping slot and reason"),
        Report.Contains(FString::Printf(TEXT("%d,Sleeping,NeighborStateChange"), Sleeping)));
    TestEqual(TEXT("State names are stable"), FString(FWakeAudit::ToStateName(EUnitState::Static)),
        FString(TEXT("Static")));
    TestEqual(TEXT("Reason names are stable"), FString(FWakeAudit::ToReasonName(EWakeReason::TimeSkipEnd)),
        FString(TEXT("TimeSkipEnd")));
    return true;
}
#endif
