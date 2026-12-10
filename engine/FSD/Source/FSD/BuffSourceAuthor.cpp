// Author the Blueprint-only source sampler and stock HUD badges.
#include "BuffSourceAuthor.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ClassDynamicCast.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_GetArrayItem.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Message.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "WidgetBlueprint.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, FSD, "FSD");

namespace
{
using K2 = UEdGraphSchema_K2;
using Gameplay = UGameplayStatics;
using System = UKismetSystemLibrary;

// Package the mission initializer, local badge widget, and authority snapshot.
constexpr TCHAR CavePath[] = TEXT("/Game/BuffSourceHUD/InitCave");
constexpr TCHAR WidgetPath[] = TEXT("/Game/BuffSourceHUD/WBP_BuffSources");
constexpr TCHAR SnapshotPath[] = TEXT("/Game/BuffSourceHUD/BP_BuffSourceSnapshot");
// Stock mission HUD imports. The corresponding editor stand-ins stay out of the player Pak.
constexpr TCHAR MainPath[] = TEXT("/Game/UI/MainOnscreenHUD/HUD_Main");
constexpr TCHAR IndicatorPath[] = TEXT("/Game/UI/MainOnscreenHUD/HUD_DamageClass_Indicator");
constexpr TCHAR ItemPath[] = TEXT("/Game/UI/MainOnscreenHUD/HUD_DamageClass_Item");
// The original game artists' outline-free class emblems.
constexpr const TCHAR* Classes[] = {TEXT("Driller"), TEXT("Engineer"), TEXT("Gunner"), TEXT("Scout")};
// A standard four-dwarf lobby can supply at most three teammates to the local player.
constexpr const TCHAR* BadgeNames[] = {TEXT("Provider0"), TEXT("Provider1"), TEXT("Provider2")};
// Render under native HUD scaling using stock-size art and subordinate glyphs.
constexpr float BuffSize = 75.0f;
constexpr float BadgeSize = 20.0f;
// Reclaim the transparent side margins and meet across the antialiased edges.
constexpr float BadgeJoin = 4.0f;
// The stock auras refresh periodically. Avoid per-frame enumeration of the roster.
constexpr TCHAR SampleInterval[] = TEXT("0.20");
// A perk range is reported in metres, while actor distances use Unreal units.
constexpr TCHAR UnitsPerMetre[] = TEXT("100.0");

// Group the exact stock contracts used by separate graphs.
struct StockRefs
{
    UClass* Hud;
    UClass* Indicator;
    UClass* Item;
    UPawnAffliction* LinkAffliction;
    UPawnAffliction* HoldAffliction;
    UPawnStat* LinkRange;
    UPawnStat* HoldRange;
    UPawnStat* HoldStrength;
    UTexture2D* HoldIcon;
    TArray<UPlayerCharacterID*> CharacterIDs;
    TArray<UTexture2D*> ClassIcons;
    UClass* HostLink;
    UClass* HostBoost;
    UClass* HostShield;
    UClass* HostRadiation;
    UClass* HoldComponent;
    UClass* RadiationCloud;
    UPawnAffliction* BoostAffliction;
    UPawnAffliction* RadiationAffliction;
    UPawnAffliction* ShieldAffliction;
};

#include "BuffGraph.inl"

// Save a generated editor asset under the original clean package name.
void Save(UObject* Asset)
{
    auto* Package = Asset->GetOutermost();
    FAssetRegistryModule::AssetCreated(Asset);
    Package->MarkPackageDirty();
    check(UPackage::SavePackage(Package, Asset, RF_Public | RF_Standalone,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension())));
}

// Compile a graph before another graph imports its generated class.
void Compile(UBlueprint* Blueprint, bool bSave = false)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None, &Log);
    checkf(!Log.NumErrors && Blueprint->Status != BS_Error, TEXT("Could not compile %s"), *Blueprint->GetPathName());
    if (bSave) Save(Blueprint);
}

// Create an actor or UMG Blueprint under a cookable package path.
UBlueprint* Make(const TCHAR* Path, UClass* Parent)
{
    const bool bWidget = Parent->IsChildOf(UUserWidget::StaticClass());
    return FKismetEditorUtilities::CreateBlueprint(Parent, CreatePackage(Path),
        FName(*FPackageName::GetLongPackageAssetName(Path)), BPTYPE_Normal,
        bWidget ? UWidgetBlueprint::StaticClass() : UBlueprint::StaticClass(),
        bWidget ? UWidgetBlueprintGeneratedClass::StaticClass() : UBlueprintGeneratedClass::StaticClass(), TEXT("BuffSourceHUD"));
}

// Declare a visible field for an editor stand-in or an owned Blueprint.
void Member(UBlueprint* Blueprint, const TCHAR* Name, UClass* Class, bool bArray = false)
{
    auto PinType = Type(K2::PC_Object, Class);
    if (bArray) PinType.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(Blueprint, Name, PinType));
}

// Compile an editor-only class for an import provided by the original game.
UClass* StockClass(const TCHAR* Path, UClass* Parent)
{
    auto* Blueprint = Make(Path, Parent);
    Compile(Blueprint, true);
    return Blueprint->GeneratedClass;
}

// Make a typed reference. The release excludes the fixture and resolves the game's object.
template<class T> T* StockAsset(const TCHAR* Path)
{
    auto* Asset = NewObject<T>(CreatePackage(Path), FName(*FPackageName::GetLongPackageAssetName(Path)), RF_Public | RF_Standalone);
    if (auto* Texture = Cast<UTexture2D>(Asset))
    {
        const uint8 Pixel[] = {255, 255, 255, 255};
        Texture->Source.Init(1, 1, 1, 1, TSF_BGRA8, Pixel);
    }
    Save(Asset);
    return Asset;
}

// Declare only the original widget fields and effect assets that the Mod reads.
StockRefs MakeStock()
{
    auto* Item = Make(ItemPath, UUserWidget::StaticClass());
    Member(Item, TEXT("Affliction"), UPawnAffliction::StaticClass());
    Member(Item, TEXT("Icon"), UImage::StaticClass());
    Compile(Item, true);
    auto* Indicator = Make(IndicatorPath, UUserWidget::StaticClass());
    Member(Indicator, TEXT("AfflictionBox_Right"), UHorizontalBox::StaticClass());
    Member(Indicator, TEXT("AfflictionBox_Left"), UHorizontalBox::StaticClass());
    Compile(Indicator, true);
    auto* Hud = Make(MainPath, UFSDMainHUDWidget::StaticClass());
    Member(Hud, TEXT("HUD_DamageClass_Indicator"), Indicator->GeneratedClass);
    Compile(Hud, true);
    StockRefs Stock{
        Hud->GeneratedClass, Indicator->GeneratedClass, Item->GeneratedClass,
        StockAsset<UPawnAffliction>(TEXT("/Game/GameElements/PawnAffliction/PAF_ShieldLink")),
        StockAsset<UPawnAffliction>(TEXT("/Game/GameElements/KPI/Perks/PAF_HoldTheLineIcon")),
        StockAsset<UPawnStat>(TEXT("/Game/GameElements/PawnStats/PST_ShieldLinkRange")),
        StockAsset<UPawnStat>(TEXT("/Game/GameElements/PawnStats/PST_HoldTheLineDistance")),
        StockAsset<UPawnStat>(TEXT("/Game/GameElements/PawnStats/PST_HoldTheLineDamageResistanceOthers")),
        StockAsset<UTexture2D>(TEXT("/Game/UI/Art/Icons/Icons_KPI_Perks/Icon_HoldTheLine")), {}, {},
        StockClass(TEXT("/Game/GameElements/KPI/Perks/STE_ShieldLink"), UStatusEffect::StaticClass()),
        StockClass(TEXT("/Game/GameElements/KPI/Perks/STE_ShieldBoost"), UStatusEffect::StaticClass()),
        StockClass(TEXT("/Game/WeaponsNTools/ShieldGenerator/STE_ShieldRegeneration"), UStatusEffect::StaticClass()),
        StockClass(TEXT("/Game/LevelElements/RoomObjects/Hazards/STE_Radiation_MiniNuke_Player"), UStatusEffect::StaticClass()),
        nullptr,
        StockClass(TEXT("/Game/WeaponsNTools/GrenadeLauncher/BP_MiniNuke_RadiationCloud"), AActor::StaticClass()),
        StockAsset<UPawnAffliction>(TEXT("/Game/GameElements/PawnAffliction/PAF_ShieldBoost")),
        StockAsset<UPawnAffliction>(TEXT("/Game/GameElements/PawnAffliction/PAF_Radiated")),
        StockAsset<UPawnAffliction>(TEXT("/Game/GameElements/PawnAffliction/PAF_ShieldRegeneration"))
    };
    auto* HoldComponent = Make(TEXT("/Game/GameElements/KPI/Perks/BP_HoldTheLine"), UActorComponent::StaticClass());
    Member(HoldComponent, TEXT("PlayersNearby"), APlayerCharacter::StaticClass(), true);
    Compile(HoldComponent, true);
    Stock.HoldComponent = HoldComponent->GeneratedClass;
    for (const auto* Class : Classes)
    {
        Stock.CharacterIDs.Add(StockAsset<UPlayerCharacterID>(*FString::Printf(TEXT("/Game/Character/%sID"), Class)));
        Stock.ClassIcons.Add(StockAsset<UTexture2D>(*FString::Printf(
            TEXT("/Game/UI/Art/Icons/Icons_Server/ClassIcons_No_Outline/Class_Icon_Without_Outline_%s"), Class)));
    }
    return Stock;
}

// Build a compact overlay that can decorate a stock icon or supply a missing icon.
UClass* MakeWidget()
{
    auto* Blueprint = CastChecked<UWidgetBlueprint>(Make(WidgetPath, UUserWidget::StaticClass()));
    auto* Tree = Blueprint->WidgetTree;
    auto* Root = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
    Root->SetVisibility(ESlateVisibility::HitTestInvisible);
    Tree->RootWidget = Root;
    auto* Back = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("EffectSlot"));
    Back->bIsVariable = true;
    Back->SetWidthOverride(BuffSize);
    Back->SetHeightOverride(BuffSize);
    Back->SetVisibility(ESlateVisibility::Collapsed);
    Root->AddChildToOverlay(Back);
    auto* Buff = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("EffectIcon"));
    Buff->bIsVariable = true;
    Back->AddChild(Buff);
    auto* Badges = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Providers"));
    auto* Slot = Root->AddChildToOverlay(Badges);
    Slot->SetHorizontalAlignment(HAlign_Right);
    Slot->SetVerticalAlignment(VAlign_Bottom);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(BadgeNames); ++Index)
    {
        auto* Size = Tree->ConstructWidget<USizeBox>();
        Size->SetWidthOverride(BadgeSize);
        Size->SetHeightOverride(BadgeSize);
        auto* BadgeSlot = Badges->AddChildToHorizontalBox(Size);
        if (Index > 0) BadgeSlot->SetPadding(FMargin(-BadgeJoin, 0.0f, 0.0f, 0.0f));
        auto* Icon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), BadgeNames[Index]);
        Icon->bIsVariable = true;
        Size->AddChild(Icon);
        Size->SetVisibility(ESlateVisibility::Collapsed);
    }
    Compile(Blueprint, true);
    return Blueprint->GeneratedClass;
}

#include "BuffSources.inl"
#include "BuffAuthority.inl"
#include "BuffSedi.inl"
#include "BuffHud.inl"

// Keep the editor fixtures out of both the release whitelist and the cooked registry.
bool WriteRegistry(const FString& InputPath, const FString& OutputPath)
{
    TUniquePtr<FArchive> Input(IFileManager::Get().CreateFileReader(*InputPath));
    FAssetRegistryState State;
    if (!Input || !State.Load(*Input)) return false;
    const TSet<FName> Packages{FName(CavePath), FName(WidgetPath), FName(SnapshotPath), FName(SediInterfacePath), FName(SediResolverPath)};
    FAssetRegistrySerializationOptions Options;
    Options.bSerializeAssetRegistry = true;
    Options.bSerializePackageData = true;
    State.PruneAssetData(Packages, {}, Options);
    for (const auto Package : Packages)
        if (!State.GetAssetsByPackageName(Package).Num()) return false;
    TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*OutputPath));
    return Output && State.Save(*Output, Options);
}
}

// Run the local editor authoring or Cook registry stage.
int32 UBuffSourceAuthorCommandlet::Main(const FString& Params)
{
    FString In, Out;
    if (FParse::Value(*Params, TEXT("RegistryInput="), In) && FParse::Value(*Params, TEXT("RegistryOutput="), Out))
        return WriteRegistry(In, Out) ? 0 : 1;
    const auto Stock = MakeStock();
    auto* SediInterface = MakeSediInterface();
    MakeSediResolver(SediInterface);
    MakeController(Stock, MakeWidget(), MakeSnapshot(), SediInterface);
    UE_LOG(LogTemp, Display, TEXT("BUFF_SOURCE_HUD_GENERATED"));
    return 0;
}
