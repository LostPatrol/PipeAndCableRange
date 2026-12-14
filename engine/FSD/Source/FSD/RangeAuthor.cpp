// Author the mission-local placement rings and their filtered registry.
#include "RangeAuthor.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "K2Node_CallFunction.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableGet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, FSD, "FSD");

namespace
{
using K2 = UEdGraphSchema_K2;
using MathLib = UKismetMathLibrary;

constexpr TCHAR InitPath[] = TEXT("/Game/PipeAndCableRange/InitCave");
constexpr TCHAR Inner[] = TEXT("MinimumBoundary");
constexpr TCHAR Outer[] = TEXT("MaximumBoundary");

// This placeholder resolves to the stock material at runtime. Never distribute it.
UMaterial* MaterialFixture(const TCHAR* Path)
{
    auto* Package = CreatePackage(Path);
    auto* Object = NewObject<UMaterial>(Package, FName(*FPackageName::GetLongPackageAssetName(Path)), RF_Public | RF_Standalone);
    FAssetRegistryModule::AssetCreated(Object);
    check(UPackage::SavePackage(Package, Object, RF_Public | RF_Standalone,
        *FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension())));
    return Object;
}
#include "RangeGraph.inl"

// Generate an actor-only asset with no dependency on the editor module at runtime.
UBlueprint* Blueprint(const TCHAR* Path)
{
    return FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), CreatePackage(Path),
        FName(*FPackageName::GetLongPackageAssetName(Path)), BPTYPE_Normal,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), TEXT("PipeAndCableRange"));
}

// Compile an authored asset and write the source package when complete.
void Compile(UBlueprint* Asset, bool bSave = false)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Asset);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Asset, EBlueprintCompileOptions::None, &Log);
    checkf(!Log.NumErrors && Asset->Status != BS_Error, TEXT("Could not compile %s"), *Asset->GetPathName());
    if (bSave)
    {
        auto* Package = Asset->GetOutermost();
        FAssetRegistryModule::AssetCreated(Asset);
        Package->MarkPackageDirty();
        check(UPackage::SavePackage(Package, Asset, RF_Public | RF_Standalone,
            *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension())));
    }
}

void AddBoundary(USimpleConstructionScript* SCS, USCS_Node* Root, const TCHAR* Name, UMaterial* Material)
{
    auto* Component = SCS->CreateNode(UStaticMeshComponent::StaticClass(), Name);
    auto* Mesh = CastChecked<UStaticMeshComponent>(Component->ComponentTemplate);
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    check(Mesh->GetStaticMesh());
    Mesh->SetMaterial(0, Material);
    Mesh->SetCollisionProfileName(TEXT("NoCollision"));
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
    Mesh->bReceivesDecals = false;
    Mesh->SetVisibility(false);
    Root->AddChildNode(Component);
}

// Both engine spheres have a 50 cm radius. The stock lengths are in centimetres.
UEdGraphPin* SetBoundary(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Name, UEdGraphPin* Length)
{
    auto* Component = Read(Graph, nullptr, Name);
    auto* SetVisible = Call(Graph, USceneComponent::StaticClass(), TEXT("SetVisibility"), Exec, Component);
    if (!Length)
    {
        Pin(SetVisible, TEXT("bNewVisibility"))->DefaultValue = TEXT("false");
        return Then(SetVisible);
    }
    auto* Positive = Math(Graph, TEXT("Greater_FloatFloat"), Length, nullptr, TEXT("0.0"));
    Wire(Positive, SetVisible, TEXT("bNewVisibility"));
    auto* Factor = Math(Graph, TEXT("Multiply_FloatFloat"), Length, nullptr, TEXT("0.02"));
    auto* Scale = Call(Graph, MathLib::StaticClass(), TEXT("MakeVector"));
    for (const auto* Axis : {TEXT("X"), TEXT("Y"), TEXT("Z")}) Wire(Factor, Scale, Axis);
    auto* Ready = Branch(Graph, Then(SetVisible), Positive);
    auto* Resize = Call(Graph, USceneComponent::StaticClass(), TEXT("SetWorldScale3D"), Then(Ready), Component);
    Wire(Out(Scale), Resize, TEXT("NewScale"));
    return Then(Resize);
}

void BuildDisplay(UK2Node_FunctionEntry* Entry)
{
    auto* Graph = Entry->GetGraph();
    auto* Start = Call(Graph, ATrackBuilderSegment::StaticClass(), TEXT("GetStartTransform"), nullptr,
        Pin(Entry, TEXT("Segment")));
    auto* Split = Call(Graph, MathLib::StaticClass(), TEXT("BreakTransform"));
    Wire(Out(Start), Split, TEXT("InTransform"));
    auto* Move = Call(Graph, AActor::StaticClass(), TEXT("K2_SetActorLocation"), Then(Entry));
    Wire(Pin(Split, TEXT("Location")), Move, TEXT("NewLocation"));
    auto* Updated = SetBoundary(Graph, Then(Move), Outer, Pin(Entry, TEXT("Maximum")));
    SetBoundary(Graph, Updated, Inner, Pin(Entry, TEXT("Minimum")));
}

// Resolve only the equipped item on the local pawn. No mission or objective lookups.
void BuildRefresh(UBlueprint* BP, UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Player = CastTo(Graph, Out(Call(Graph, UGameplayStatics::StaticClass(), TEXT("GetPlayerCharacter"))),
        APlayerCharacter::StaticClass());
    auto* Hide = Call(Graph, BP->SkeletonGeneratedClass, TEXT("HideRange"));
    auto Require = [&](UEdGraphPin* Condition) {
        auto* Test = Branch(Graph, Exec, Condition);
        Wire(Pin(Test, TEXT("else")), Hide, TEXT("execute"));
        Exec = Then(Test);
    };
    Require(Valid(Graph, Player));
    auto* Equipped = Call(Graph, APlayerCharacter::StaticClass(), TEXT("GetEquippedItem"), nullptr, Player);
    auto* Builder = CastTo(Graph, Out(Equipped), ATrackBuilderItem::StaticClass());
    Require(Valid(Graph, Builder));
    Require(Read(Graph, ATrackBuilderItem::StaticClass(), TEXT("bIsPlacingSegment"), Builder));
    auto* Segment = Read(Graph, ATrackBuilderItem::StaticClass(), TEXT("NextSegment"), Builder);
    Require(Valid(Graph, Segment));
    auto* Pipe = CastTo(Graph, Segment, APipelineSegment::StaticClass());
    auto* Kind = Branch(Graph, Exec, Valid(Graph, Pipe));
    Exec = Then(Kind);
    auto* PipeLimit = Read(Graph, APipelineSegment::StaticClass(), TEXT("MaxValidLength"), Pipe);
    Require(Math(Graph, TEXT("Greater_FloatFloat"), PipeLimit, nullptr, TEXT("0.0")));
    auto* Display = Call(Graph, BP->SkeletonGeneratedClass, TEXT("ShowRange"), Exec);
    Wire(Segment, Display, TEXT("Segment"));
    Wire(Read(Graph, APipelineSegment::StaticClass(), TEXT("MinValidLength"), Pipe), Display, TEXT("Minimum"));
    Wire(PipeLimit, Display, TEXT("Maximum"));

    Exec = Pin(Kind, TEXT("else"));
    auto* Cable = CastTo(Graph, Segment, AFuelLineSegment::StaticClass());
    Require(Valid(Graph, Cable));
    auto* CableLimit = Read(Graph, AFuelLineSegment::StaticClass(), TEXT("MaxLength"), Cable);
    Require(Math(Graph, TEXT("Greater_FloatFloat"), CableLimit, nullptr, TEXT("0.0")));
    auto* CableDisplay = Call(Graph, BP->SkeletonGeneratedClass, TEXT("ShowRange"), Exec);
    Wire(Segment, CableDisplay, TEXT("Segment"));
    Wire(CableLimit, CableDisplay, TEXT("Maximum"));
}

// Preserve the two original EMP intensity levels on a private instance per mesh.
UEdGraphPin* TintBoundary(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* ComponentName, FLinearColor Tint)
{
    auto* Mesh = Read(Graph, nullptr, ComponentName);
    auto* Instance = Call(Graph, UPrimitiveComponent::StaticClass(), TEXT("CreateDynamicMaterialInstance"), Exec, Mesh);
    auto* Ready = Branch(Graph, Then(Instance), Valid(Graph, Out(Instance)));
    auto* Next = Then(Ready);
    for (const TCHAR* Key : {TEXT("Color1"), TEXT("Color2")})
    {
        const float Intensity = FCString::Strcmp(Key, TEXT("Color1")) == 0 ? 1.f : 0.098039f;
        auto* Set = Call(Graph, UMaterialInstanceDynamic::StaticClass(), TEXT("SetVectorParameterValue"), Next, Out(Instance));
        Pin(Set, TEXT("ParameterName"))->DefaultValue = Key;
        auto Color = Tint * Intensity;
        Color.A = 1.f;
        Pin(Set, TEXT("Value"))->DefaultValue = Color.ToString();
        Next = Then(Set);
    }
    return Next;
}

void MakeController()
{
    auto* BP = Blueprint(InitPath);
    auto* SCS = BP->SimpleConstructionScript;
    auto* Root = SCS->CreateNode(USceneComponent::StaticClass(), TEXT("Anchor"));
    SCS->AddNode(Root);
    auto* RangeMaterial = MaterialFixture(TEXT("/Game/WeaponsNTools/SentryGun/M_TurretEMP_RangeIndicator"));
    AddBoundary(SCS, Root, Outer, RangeMaterial);
    AddBoundary(SCS, Root, Inner, RangeMaterial);
    auto* Hide = Function(BP, TEXT("HideRange"));
    auto* Show = Function(BP, TEXT("ShowRange"));
    Show->CreateUserDefinedPin(TEXT("Segment"), Type(K2::PC_Object, ATrackBuilderSegment::StaticClass()), EGPD_Output);
    Show->CreateUserDefinedPin(TEXT("Minimum"), Type(K2::PC_Float), EGPD_Output);
    Show->CreateUserDefinedPin(TEXT("Maximum"), Type(K2::PC_Float), EGPD_Output);
    Compile(BP);

    auto* Visible = Call(Hide->GetGraph(), USceneComponent::StaticClass(), TEXT("IsVisible"), nullptr,
        Read(Hide->GetGraph(), nullptr, Outer));
    auto* Active = Branch(Hide->GetGraph(), Then(Hide), Out(Visible));
    auto* Hidden = SetBoundary(Hide->GetGraph(), Then(Active), Outer, nullptr);
    SetBoundary(Hide->GetGraph(), Hidden, Inner, nullptr);
    BuildDisplay(Show);
    auto* Graph = BP->UbergraphPages[0];
    TArray<UK2Node_Event*> Events;
    Graph->GetNodesOfClass(Events);
    auto EventExec = [&](FName EventName) {
        auto** Found = Events.FindByPredicate([EventName](const UK2Node_Event* Event) {
            return Event->EventReference.GetMemberName() == EventName;
        });
        check(Found);
        return Then(*Found);
    };
    auto* Tinted = TintBoundary(Graph, EventExec(TEXT("ReceiveBeginPlay")), Outer, FLinearColor(0.f, 1.f, 0.083333f));
    TintBoundary(Graph, Tinted, Inner, FLinearColor(1.f, 0.f, 0.015f));
    BuildRefresh(BP, Graph, EventExec(TEXT("ReceiveTick")));
    Compile(BP, true);
}
// Ship just the registry entries owned by the local initializer.
bool WriteRegistry(const FString& InputPath, const FString& OutputPath)
{
    TUniquePtr<FArchive> Input(IFileManager::Get().CreateFileReader(*InputPath));
    FAssetRegistryState State;
    if (!Input || !State.Load(*Input))
    {
        UE_LOG(LogTemp, Error, TEXT("Could not read cooked registry %s"), *InputPath);
        return false;
    }
    const TSet<FName> Packages{FName(InitPath)};
    FAssetRegistrySerializationOptions Options;
    Options.bSerializeAssetRegistry = true;
    Options.bSerializePackageData = true;
    State.PruneAssetData(Packages, {}, Options);
    for (const auto Package : Packages)
    {
        if (State.GetAssetsByPackageName(Package).Num()) continue;
        UE_LOG(LogTemp, Error, TEXT("Cooked registry lost %s"), *Package.ToString());
        return false;
    }
    TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*OutputPath));
    return Output && State.Save(*Output, Options) && !Output->IsError();
}
}

// Execute only the requested editor authoring or registry operation.
int32 URangeAuthorCommandlet::Main(const FString& Params)
{
    FString Input;
    FString Output;
    if (FParse::Value(*Params, TEXT("RegistryInput="), Input))
    {
        return FParse::Value(*Params, TEXT("RegistryOutput="), Output) && WriteRegistry(Input, Output) ? 0 : 1;
    }
    MakeController();
    UE_LOG(LogTemp, Display, TEXT("PCR_GENERATED"));
    return 0;
}
