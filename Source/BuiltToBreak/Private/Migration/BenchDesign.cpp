
#include "Migration/BenchDesign.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace BTB::Migration
{
bool LoadBenchDesign(const FString& Path, TArray<FDesignPart>& OutParts, FString& OutHash, FString& OutError)
{
	TArray<uint8> Bytes;
	FString Source;
	TSharedPtr<FJsonObject> Root;
	if (FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		FFileHelper::BufferToString(Source, Bytes.GetData(), Bytes.Num());
	}
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source), Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("Cannot read design JSON: %s"), *Path);
		return false;
	}

	double Version = 0;
	FString DesignId;
	const TArray<TSharedPtr<FJsonValue>>* Blocks = nullptr;
	if (!Root->TryGetNumberField(TEXT("schemaVersion"), Version) || Version != 1 ||
		!Root->TryGetStringField(TEXT("designId"), DesignId) || DesignId.IsEmpty() ||
		!Root->TryGetArrayField(TEXT("blocks"), Blocks) || Blocks->IsEmpty())
	{
		OutError = TEXT("Expected a nonempty v1 design");
		return false;
	}

	TArray<FDesignPart> Parts;
	Parts.Reserve(Blocks->Num());
	TSet<FString> Seen;
	const TCHAR* Fields[] = {TEXT("z"), TEXT("x"), TEXT("y"), TEXT("posZ"), TEXT("posX"), TEXT("posY"),
		TEXT("rotZ"), TEXT("rotX"), TEXT("rotY"), TEXT("rotW")};
	for (const TSharedPtr<FJsonValue>& Value : *Blocks)
	{
		const TSharedPtr<FJsonObject>* Block = nullptr;
		FDesignPart Part;
		if (!Value->TryGetObject(Block) || !Block->IsValid() ||
			!(*Block)->TryGetStringField(TEXT("id"), Part.Id) || Part.Id.IsEmpty() || Seen.Contains(Part.Id) ||
			!(*Block)->TryGetStringField(TEXT("partId"), Part.TypeId) || Part.TypeId.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Invalid or duplicate part at index %d (%s)"), Parts.Num(), *Part.Id);
			return false;
		}

		double N[UE_ARRAY_COUNT(Fields)];
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Fields); ++Index)
		{
			if (!(*Block)->TryGetNumberField(Fields[Index], N[Index]) || !FMath::IsFinite(N[Index]) ||
				(Index < 3 && (N[Index] <= 0 || FMath::FloorToDouble(N[Index]) != N[Index])))
			{
				OutError = FString::Printf(TEXT("Invalid %s on part %s"), Fields[Index], *Part.Id);
				return false;
			}
		}

		const FQuat Rotation(N[6], N[7], N[8], N[9]);
		if (!FMath::IsNearlyEqual(Rotation.SizeSquared(), 1.0, 0.002))
		{
			OutError = FString::Printf(TEXT("Invalid rotation on part %s"), *Part.Id);
			return false;
		}
		// Source axes are Unity right/up/forward. UE expects forward/right/up and centimeters.
		Part.LocalTransform = FTransform(Rotation.GetNormalized(), 100.0 * FVector(N[3], N[4], N[5]),
			FVector(N[0], N[1], N[2]));
		Seen.Add(Part.Id);
		Parts.Add(MoveTemp(Part));
	}

	OutHash = FMD5::HashBytes(Bytes.GetData(), Bytes.Num());
	OutParts = MoveTemp(Parts);
	return true;
}
}
