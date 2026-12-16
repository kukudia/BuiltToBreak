// Reload the complete bank in a separate editor session, including the loop flags used at runtime.
#include "BTBAudioTypes.h"
#include "Sound/SoundWave.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBAudioBankTest, "BTB.Audio.Bank",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBAudioBankTest::RunTest(const FString& Parameters)
{
    using namespace BTB::Audio;
    for (int32 Index = 0; Index < static_cast<int32>(EBTBSfx::Count); ++Index)
    {
        const auto Id = static_cast<EBTBSfx>(Index);
        USoundWave* Wave = LoadWave(Id);
        if (TestNotNull(BTB::Audio::GetName(Id), Wave))
        {
            TestTrue(Wave->GetName(), Wave->Duration > 0.0f);
            TestEqual(Wave->GetName(), bool(Wave->bLooping), Id >= EBTBSfx::Menu);
            TestEqual(Wave->GetName(), int32(Wave->NumChannels), Id >= EBTBSfx::Menu && Id <= EBTBSfx::Battle ? 2 : 1);
        }
    }
    return true;
}
#endif
