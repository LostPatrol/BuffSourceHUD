// Resolve live teammate sources on the host and publish an owner-only HUD snapshot.

// The same effect index names the collector, snapshot field and HUD storage.
struct SourceEffect
{
    const TCHAR* Sources;
    const TCHAR* Gather;
    const TCHAR* Images;
    const TCHAR* Slot;
    const TCHAR* Draw;
};

constexpr SourceEffect PassiveLink{TEXT("PassiveLink"), TEXT("GatherPassiveLink"), TEXT("LinkIcons"), TEXT("LinkView"), TEXT("DrawLink")};
constexpr SourceEffect HoldLine{TEXT("HoldLine"), TEXT("GatherHoldLine"), TEXT("HoldIcons"), TEXT("HoldView"), TEXT("DrawHold")};
constexpr SourceEffect Boost{TEXT("Boost"), TEXT("GatherBoost"), TEXT("BoostIcons"), TEXT("BoostView"), TEXT("DrawBoost")};
constexpr SourceEffect GunnerShield{TEXT("GunnerShield"), TEXT("GatherGunnerShield"), TEXT("ShieldIcons"), TEXT("ShieldView"), TEXT("DrawShield")};
constexpr SourceEffect Radiation{TEXT("Radiation"), TEXT("GatherRadiation"), TEXT("RadiationIcons"), TEXT("RadiationView"), TEXT("DrawRadiation")};
constexpr const SourceEffect* SourceEffects[] = {&PassiveLink, &HoldLine, &Boost, &GunnerShield, &Radiation};

// Reuse the same stock-effect scan across recipients without nesting work indices.
constexpr TCHAR CollectedSources[] = TEXT("CollectedSources");
constexpr TCHAR SourceIndex[] = TEXT("SourceIndex");
constexpr TCHAR SnapshotIndex[] = TEXT("SnapshotIndex");
constexpr TCHAR RecipientIndex[] = TEXT("RecipientIndex");
constexpr TCHAR ImageIndex[] = TEXT("ImageIndex");
constexpr TCHAR SnapshotRecipient[] = TEXT("Recipient");
// An unused snapshot expires after its pawn leaves the active roster.
constexpr TCHAR SnapshotLife[] = TEXT("2.0");

// Emit an array walk with one per-function cursor and an explicit continuation.
struct ArrayWalk
{
    UEdGraph* Graph;
    const TCHAR* IndexField;
    UK2Node_IfThenElse* More;
    UEdGraphPin* Item;
};

ArrayWalk Walk(UEdGraph* Graph, UEdGraphPin* Begin, UEdGraphPin* Array, const TCHAR* IndexField)
{
    auto* Index = Read(Graph, nullptr, IndexField);
    auto* Start = Store(Graph, Begin, IndexField, nullptr, TEXT("0"));
    auto* Bound = Out(ArrayCall(Graph, TEXT("Array_Length"), Array));
    auto* More = Branch(Graph, Start, Math(Graph, TEXT("Less_IntInt"), Index, Bound));
    return {Graph, IndexField, More, ArrayItem(Graph, Array, Index)};
}

// Finish one item and return to the same bounds check.
void NextItem(const ArrayWalk& Loop, std::initializer_list<UEdGraphPin*> Entries)
{
    auto* Index = Read(Loop.Graph, nullptr, Loop.IndexField);
    auto* Add = Math(Loop.Graph, TEXT("Add_IntInt"), Index, nullptr, TEXT("1"));
    auto* Next = Store(Loop.Graph, *Entries.begin(), Loop.IndexField, Add);
    for (auto Item = Entries.begin() + 1; Item != Entries.end(); ++Item)
        Wire(*Item, Next->GetOwningNode(), TEXT("execute"));
    Wire(Next, Loop.More, TEXT("execute"));
}

// Return a typed source list from a Blueprint function.
void ReturnSources(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Sources)
{
    auto* Result = Node<UK2Node_FunctionResult>(Graph);
    Result->AllocateDefaultPins();
    Wire(Exec, Result, TEXT("execute"));
    Wire(Sources, Result->CreateUserDefinedPin(TEXT("Value"), Sources->PinType, EGPD_Input));
}

// Use the game instance roster on authority and clients alike.
UEdGraphPin* MissionState(UEdGraph* Graph)
{
    return CastTo(Graph, Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetGameState"))), AFSDGameState::StaticClass());
}

// Read the exact native stack credited to the dwarf or its deployed actor.
UEdGraphPin* HasActorStack(UEdGraph* Graph, UEdGraphPin* Status, UClass* Effect, UEdGraphPin* Owner)
{
    auto* Stack = Call(Graph, UStatusEffectsComponent::StaticClass(), TEXT("GetStackAmount"), nullptr, Status);
    Pin(Stack, TEXT("StatusEffect"))->DefaultObject = Effect;
    Wire(Owner, Stack, TEXT("Owner"));
    return Math(Graph, TEXT("Greater_IntInt"), Out(Stack), nullptr, TEXT("0"));
}

// Locate a stock component by its cooked class, including Blueprint subclasses.
UEdGraphPin* Component(UEdGraph* Graph, UEdGraphPin* Actor, UClass* Class)
{
    auto* Find = Call(Graph, AActor::StaticClass(), TEXT("GetComponentByClass"), nullptr, Actor);
    Pin(Find, TEXT("ComponentClass"))->DefaultObject = Class;
    return CastTo(Graph, Out(Find), Class);
}

// Gather sources only when the game records the recipient in the matching effect.
void MakeCollector(UBlueprint* BP, const StockRefs& Stock, const SourceEffect& Effect)
{
    auto* Entry = Function(BP, Effect.Gather);
    auto* Graph = Entry->GetGraph();
    auto* Recipient = Input(Entry, TEXT("Recipient"), K2::PC_Object, APlayerCharacter::StaticClass());
    auto* Sources = Read(Graph, nullptr, CollectedSources);
    auto* Clear = ArrayCall(Graph, TEXT("Array_Clear"), Sources, Then(Entry));
    auto* Status = Read(Graph, APlayerCharacter::StaticClass(), TEXT("StatusEffectsComponent"), Recipient);
    auto* Ready = Branch(Graph, Then(Clear), Valid(Graph, Status));
    auto* Begin = Then(Ready);
    UEdGraphPin* Candidates = nullptr;
    if (&Effect == &GunnerShield)
    {
        Candidates = Out(Call(Graph, APlayerCharacter::StaticClass(), TEXT("GetActiveShieldGenerators"), nullptr, Recipient));
    }
    else if (&Effect == &Radiation)
    {
        auto* Clouds = Call(Graph, Gameplay::StaticClass(), TEXT("GetAllActorsOfClass"), Begin);
        Pin(Clouds, TEXT("ActorClass"))->DefaultObject = Stock.RadiationCloud;
        Candidates = Pin(Clouds, TEXT("OutActors"));
        Begin = Then(Clouds);
    }
    else
    {
        Candidates = Read(Graph, AFSDGameState::StaticClass(), TEXT("ActivePlayerCharacters"), MissionState(Graph));
    }

    auto Loop = Walk(Graph, Begin, Candidates, SourceIndex);
    auto* HasActor = Branch(Graph, Then(Loop.More), Valid(Graph, Loop.Item));
    auto* Actor = Loop.Item;
    auto* Source = Actor;
    if (&Effect == &GunnerShield || &Effect == &Radiation)
        Source = CastTo(Graph, Out(Call(Graph, AActor::StaticClass(), TEXT("GetInstigator"), nullptr, Actor)), APlayerCharacter::StaticClass());
    auto* Other = Branch(Graph, Then(HasActor), Math(Graph, TEXT("BooleanAND"), Valid(Graph, Source),
        Math(Graph, TEXT("NotEqual_ObjectObject"), Recipient, Source)));
    auto* MatchExec = Then(Other);
    UEdGraphPin* Match = nullptr;
    UK2Node_IfThenElse* HasHold = nullptr;
    if (&Effect == &HoldLine)
    {
        auto* Hold = Component(Graph, Source, Stock.HoldComponent);
        HasHold = Branch(Graph, MatchExec, Valid(Graph, Hold));
        MatchExec = Then(HasHold);
        auto* Nearby = ArrayCall(Graph, TEXT("Array_Contains"), Read(Graph, Stock.HoldComponent, TEXT("PlayersNearby"), Hold));
        Wire(Recipient, Nearby, TEXT("ItemToFind"));
        Match = Out(Nearby);
    }
    else if (&Effect == &GunnerShield || &Effect == &Radiation)
    {
        // Native overlap membership can outlive a shield's actual resistance grant.
        Match = HasActorStack(Graph, Status, &Effect == &GunnerShield ? Stock.HostShield : Stock.HostRadiation, Actor);
    }
    else
        Match = HasActorStack(Graph, Status, &Effect == &PassiveLink ? Stock.HostLink : Stock.HostBoost, Source);

    auto* SameEffect = Branch(Graph, MatchExec, Match);
    auto* Add = ArrayCall(Graph, TEXT("Array_AddUnique"), Sources, Then(SameEffect));
    Wire(Source, Add, TEXT("NewItem"));
    if (HasHold)
        NextItem(Loop, {Then(Add), Pin(Other, TEXT("else")), Pin(HasActor, TEXT("else")), Pin(SameEffect, TEXT("else")), Pin(HasHold, TEXT("else"))});
    else
        NextItem(Loop, {Then(Add), Pin(Other, TEXT("else")), Pin(HasActor, TEXT("else")), Pin(SameEffect, TEXT("else"))});
    ReturnSources(Graph, Pin(Loop.More, TEXT("else")), Sources);
    ReturnSources(Graph, Pin(Ready, TEXT("else")), Sources);
}

// Replicate live provider pawn references only to the affected player's connection.
UClass* MakeSnapshot()
{
    auto* BP = Make(SnapshotPath, AActor::StaticClass());
    Member(BP, SnapshotRecipient, APlayerCharacter::StaticClass());
    BP->NewVariables.Last().PropertyFlags |= CPF_Net;
    for (const auto* Effect : SourceEffects)
    {
        Member(BP, Effect->Sources, APlayerCharacter::StaticClass(), true);
        BP->NewVariables.Last().PropertyFlags |= CPF_Net;
    }
    Compile(BP);
    auto* Defaults = CastChecked<AActor>(BP->GeneratedClass->GetDefaultObject());
    Defaults->SetReplicates(true);
    Defaults->bOnlyRelevantToOwner = true;
    Defaults->NetUpdateFrequency = 5.0f;
    Defaults->MinNetUpdateFrequency = 2.0f;
    Save(BP);
    return BP->GeneratedClass;
}

// Locate the snapshot belonging to the pawn, including the listen host's own pawn.
void MakeFindSnapshot(UBlueprint* BP, UClass* Snapshot)
{
    auto* Entry = Function(BP, TEXT("FindSnapshot"));
    auto* Graph = Entry->GetGraph();
    auto* Recipient = Input(Entry, TEXT("Recipient"), K2::PC_Object, APlayerCharacter::StaticClass());
    auto* Find = Call(Graph, Gameplay::StaticClass(), TEXT("GetAllActorsOfClass"), Then(Entry));
    Pin(Find, TEXT("ActorClass"))->DefaultObject = Snapshot;
    auto Loop = Walk(Graph, Then(Find), Pin(Find, TEXT("OutActors")), SnapshotIndex);
    auto* Relay = CastTo(Graph, Loop.Item, Snapshot);
    auto* Exists = Branch(Graph, Then(Loop.More), Valid(Graph, Relay));
    auto* Owner = Read(Graph, Snapshot, SnapshotRecipient, Relay);
    auto* Same = Branch(Graph, Then(Exists), Math(Graph, TEXT("EqualEqual_ObjectObject"), Owner, Recipient));
    ReturnObject(Graph, Then(Same), Snapshot, Relay);
    NextItem(Loop, {Pin(Same, TEXT("else")), Pin(Exists, TEXT("else"))});
    ReturnObject(Graph, Pin(Loop.More, TEXT("else")), Snapshot);
}

// Open the actor channel with the intended recipient's player controller as owner.
void MakeSpawnSnapshot(UBlueprint* BP, UClass* Snapshot)
{
    auto* Entry = Function(BP, TEXT("SpawnSnapshot"));
    auto* Graph = Entry->GetGraph();
    auto* Recipient = Input(Entry, TEXT("Recipient"), K2::PC_Object, APlayerCharacter::StaticClass());
    auto* Controller = CastTo(Graph, Out(Call(Graph, APawn::StaticClass(), TEXT("GetController"), nullptr, Recipient)),
        APlayerController::StaticClass());
    auto* HasController = Branch(Graph, Then(Entry), Valid(Graph, Controller));
    auto* Spawn = Call(Graph, Gameplay::StaticClass(), TEXT("BeginDeferredActorSpawnFromClass"), Then(HasController));
    Pin(Spawn, TEXT("ActorClass"))->DefaultObject = Snapshot;
    Pin(Spawn, TEXT("CollisionHandlingOverride"))->DefaultValue = TEXT("AlwaysSpawn");
    Wire(Controller, Spawn, TEXT("Owner"));
    auto* Transform = Out(Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("MakeTransform")));
    Wire(Transform, Spawn, TEXT("SpawnTransform"));
    auto* Actor = Out(Spawn);
    auto* Finish = Call(Graph, Gameplay::StaticClass(), TEXT("FinishSpawningActor"), Then(Spawn));
    Wire(Actor, Finish, TEXT("Actor"));
    Wire(Transform, Finish, TEXT("SpawnTransform"));
    auto* Relay = CastTo(Graph, Out(Finish), Snapshot);
    auto* Spawned = Branch(Graph, Then(Finish), Valid(Graph, Relay));
    ReturnObject(Graph, StoreOn(Graph, Then(Spawned), Snapshot, SnapshotRecipient, Relay, Recipient), Snapshot, Relay);
    ReturnObject(Graph, Pin(HasController, TEXT("else")), Snapshot);
    ReturnObject(Graph, Pin(Spawned, TEXT("else")), Snapshot);
}

// Publish freshly sampled state and keep the snapshot alive while the pawn is active.
void MakeRefreshSnapshot(UBlueprint* BP, UClass* Snapshot)
{
    auto* Entry = Function(BP, TEXT("RefreshSnapshot"));
    auto* Graph = Entry->GetGraph();
    auto* Recipient = Input(Entry, TEXT("Recipient"), K2::PC_Object, APlayerCharacter::StaticClass());
    auto* Check = Branch(Graph, Then(Entry), Valid(Graph, Recipient));
    auto* Find = Call(Graph, BP->GeneratedClass, TEXT("FindSnapshot"), Then(Check));
    Wire(Recipient, Find, TEXT("Recipient"));
    auto* SaveFound = Store(Graph, Then(Find), TEXT("CurrentSnapshot"), Pin(Find, TEXT("Value")));
    auto* Relay = Read(Graph, nullptr, TEXT("CurrentSnapshot"));
    auto* Known = Branch(Graph, SaveFound, Valid(Graph, Relay));
    auto* Spawn = Call(Graph, BP->GeneratedClass, TEXT("SpawnSnapshot"), Pin(Known, TEXT("else")));
    Wire(Recipient, Spawn, TEXT("Recipient"));
    auto* Ready = Branch(Graph, Store(Graph, Then(Spawn), TEXT("CurrentSnapshot"), Pin(Spawn, TEXT("Value"))), Valid(Graph, Relay));
    Wire(Then(Known), Ready, TEXT("execute"));
    auto* Lifetime = Call(Graph, AActor::StaticClass(), TEXT("SetLifeSpan"), Then(Ready), Relay);
    Pin(Lifetime, TEXT("InLifespan"))->DefaultValue = SnapshotLife;
    auto* Exec = Then(Lifetime);
    for (const auto* Effect : SourceEffects)
    {
        auto* Gather = Call(Graph, BP->GeneratedClass, Effect->Gather, Exec);
        Wire(Recipient, Gather, TEXT("Recipient"));
        Exec = StoreOn(Graph, Then(Gather), Snapshot, Effect->Sources, Relay, Pin(Gather, TEXT("Value")));
    }
}

// On the listen server, sample every possessed dwarf before updating the local HUD.
void MakeAuthoritySampler(UBlueprint* BP)
{
    auto* Entry = Function(BP, TEXT("SampleAuthority"));
    auto* Graph = Entry->GetGraph();
    auto* Authority = Branch(Graph, Then(Entry), Out(Call(Graph, AActor::StaticClass(), TEXT("HasAuthority"))));
    auto* Mode = Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetGameMode")));
    auto* Server = Branch(Graph, Then(Authority), Valid(Graph, Mode));
    auto* State = MissionState(Graph);
    auto* Ready = Branch(Graph, Then(Server), Valid(Graph, State));
    auto* Roster = Read(Graph, AFSDGameState::StaticClass(), TEXT("ActivePlayerCharacters"), State);
    auto Loop = Walk(Graph, Then(Ready), Roster, RecipientIndex);
    auto* Refresh = Call(Graph, BP->GeneratedClass, TEXT("RefreshSnapshot"), Then(Loop.More));
    Wire(Loop.Item, Refresh, TEXT("Recipient"));
    NextItem(Loop, {Then(Refresh)});
}

// Convert received pawn references to the same class glyphs as the local observer.
void MakeSnapshotImages(UBlueprint* BP, UClass* Snapshot, const SourceEffect& Effect)
{
    auto* Entry = Function(BP, *FString::Printf(TEXT("Read%sImages"), Effect.Sources));
    auto* Graph = Entry->GetGraph();
    auto* Relay = Input(Entry, TEXT("Snapshot"), K2::PC_Object, Snapshot);
    auto* List = Read(Graph, Snapshot, Effect.Sources, Relay);
    auto* Images = Read(Graph, nullptr, Effect.Images);
    auto* Available = Branch(Graph, Then(Entry), Valid(Graph, Relay));
    // The original local observer remains in use whenever the host relay is absent.
    auto* Clear = ArrayCall(Graph, TEXT("Array_Clear"), Images, Then(Available));
    auto Loop = Walk(Graph, Then(Clear), List, ImageIndex);
    auto* Source = Branch(Graph, Then(Loop.More), Valid(Graph, Loop.Item));
    auto* Glyph = Call(Graph, BP->GeneratedClass, TEXT("GlyphFor"), Then(Source));
    Wire(Loop.Item, Glyph, TEXT("Source"));
    auto* Icon = Pin(Glyph, TEXT("Value"));
    auto* Present = Branch(Graph, Then(Glyph), Valid(Graph, Icon));
    auto* Add = ArrayCall(Graph, TEXT("Array_Add"), Images, Then(Present));
    Wire(Icon, Add, TEXT("NewItem"));
    NextItem(Loop, {Then(Add), Pin(Source, TEXT("else")), Pin(Present, TEXT("else"))});
}
