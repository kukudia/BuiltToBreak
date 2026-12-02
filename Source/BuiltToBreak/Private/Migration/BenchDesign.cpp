// Loads P0 benchmark fixtures through the runtime design codec and records the source hash.
#include "Migration/BenchDesign.h"

#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"

namespace BTB::Migration
{
bool LoadBenchDesign(const FString& Path, TArray<FDesignPart>& OutParts, FString& OutHash, FString& OutError)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Path))
    {
        OutError = FString::Printf(TEXT("Cannot read fixture: %s"), *Path);
        return false;
    }
    FString Source;
    FFileHelper::BufferToString(Source, Bytes.GetData(), Bytes.Num());
    Design::FDesignDocument Document;
    if (!Design::FDesignStore::DecodeFixture(Source, Document, OutError))
    {
        return false;
    }
    OutHash = FMD5::HashBytes(Bytes.GetData(), Bytes.Num());
    OutParts = MoveTemp(Document.Parts);
    return true;
}
}
