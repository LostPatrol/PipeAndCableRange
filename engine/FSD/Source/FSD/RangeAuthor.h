// Editor-only declarations for the stock /Script/FSD placement API.
#pragma once

#include "Commandlets/Commandlet.h"
#include "GameFramework/Character.h"
#include "RangeAuthor.generated.h"

UCLASS(BlueprintType)
class AItem : public AActor
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class APlayerCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure)
    AItem* GetEquippedItem() const { return nullptr; }
};

UCLASS(BlueprintType)
class ATrackBuilderSegment : public AActor
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure)
    FTransform GetStartTransform() const { return FTransform::Identity; }
};

UCLASS(BlueprintType)
class APipelineSegment : public ATrackBuilderSegment
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly)
    float MinValidLength;
    UPROPERTY(BlueprintReadOnly)
    float MaxValidLength;
};

UCLASS(BlueprintType)
class AFuelLineSegment : public ATrackBuilderSegment
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly)
    float MaxLength;
};

UCLASS(BlueprintType)
class ATrackBuilderItem : public AItem
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly)
    bool bIsPlacingSegment;
    UPROPERTY(BlueprintReadOnly)
    ATrackBuilderSegment* NextSegment;
};

UCLASS()
class URangeAuthorCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    int32 Main(const FString& Params) override;
};
