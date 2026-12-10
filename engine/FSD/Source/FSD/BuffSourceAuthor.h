// Declare the editor commandlet and the stock reflection types referenced by its graphs.
#pragma once

#include "Blueprint/UserWidget.h"
#include "Commandlets/Commandlet.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "BuffSourceAuthor.generated.h"

UCLASS()
class UBuffSourceAuthorCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    // Generate the owned Blueprints or filter the Cook asset registry.
    int32 Main(const FString& Params) override;
};

UCLASS(Abstract, Blueprintable)
class UFSDMainHUDWidget : public UUserWidget
{
    GENERATED_BODY()
};

UCLASS(Blueprintable)
class AFSDHUD : public AHUD
{
    GENERATED_BODY()
public:
    // Resolve the current stock mission HUD widget.
    UFUNCTION(BlueprintPure, BlueprintImplementableEvent)
    UFSDMainHUDWidget* GetHUDWidget() const;
};

UCLASS(BlueprintType)
class UPawnStat : public UDataAsset
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class UPawnAffliction : public UDataAsset
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class UPawnStatsComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    // Read a native stat, including changes from an equipped perk.
    UFUNCTION(BlueprintPure)
    float GetStatValue(UPawnStat* Stat) const { return 0.0f; }
};

UCLASS(BlueprintType)
class UPawnAfflictionComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    // Read the recipient's active stock affliction.
    UFUNCTION(BlueprintPure)
    bool IsAfflictedBy(UPawnAffliction* Affliction) const { return false; }
};

UCLASS(BlueprintType)
class UPlayerAfflictionComponent : public UPawnAfflictionComponent
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class UPlayerCharacterData : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    // Resolve the original class tint used by the game.
    UFUNCTION(BlueprintPure)
    FLinearColor GetColor() const { return FLinearColor::White; }
};

UCLASS(BlueprintType)
class UPlayerCharacterID : public UDataAsset
{
    GENERATED_BODY()
public:
    // Read the stock identity's interface data.
    UFUNCTION(BlueprintPure)
    UPlayerCharacterData* GetCharacterData() const { return nullptr; }
};

UCLASS(Abstract, Blueprintable)
class UStatusEffect : public UObject
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class UStatusEffectsComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    // Query the live stock stack attributed to this specific actor.
    UFUNCTION(BlueprintPure)
    int32 GetStackAmount(TSubclassOf<UStatusEffect> StatusEffect, AActor* Owner) const { return 0; }
};

UCLASS(BlueprintType)
class AShieldGeneratorActor : public AActor
{
    GENERATED_BODY()
};

UCLASS(BlueprintType)
class APlayerCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    // The stock character identity resolves the class glyph.
    UPROPERTY(BlueprintReadOnly)
    UPlayerCharacterID* characterID = nullptr;

    // Perk stats are copied to the host and remote gameplay pawns.
    UPROPERTY(BlueprintReadOnly)
    UPawnStatsComponent* PawnStatsComponent = nullptr;

    // The native effect list controls visibility of the original badge.
    UPROPERTY(BlueprintReadOnly)
    UPlayerAfflictionComponent* PawnAfflictionComponent = nullptr;

    // Authority owns the effect stack and its source actors.
    UPROPERTY(BlueprintReadOnly)
    UStatusEffectsComponent* StatusEffectsComponent = nullptr;

    // Read the original shields currently protecting this dwarf.
    UFUNCTION(BlueprintPure)
    TArray<AShieldGeneratorActor*> GetActiveShieldGenerators() { return {}; }

    // Ignore providers who have been incapacitated.
    UFUNCTION(BlueprintPure)
    bool IsDown() const { return false; }
};

UCLASS(BlueprintType)
class AFSDGameState : public AGameStateBase
{
    GENERATED_BODY()
public:
    // The game maintains the mission's possessed dwarves.
    UPROPERTY(BlueprintReadOnly)
    TArray<APlayerCharacter*> ActivePlayerCharacters;
};
