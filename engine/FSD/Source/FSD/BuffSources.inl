// Read native perk ranks and construct the per-effect source lists.

// Create a typed return pin on one local function branch.
void ReturnObject(UEdGraph* Graph, UEdGraphPin* Exec, UClass* Class, UEdGraphPin* Value = nullptr, UObject* Literal = nullptr)
{
    auto* Result = Node<UK2Node_FunctionResult>(Graph);
    Result->AllocateDefaultPins();
    auto* Output = Result->CreateUserDefinedPin(TEXT("Value"), Type(K2::PC_Object, Class), EGPD_Input);
    Wire(Exec, Result, TEXT("execute"));
    if (Value) Wire(Value, Output);
    else Output->DefaultObject = Literal;
}

// Make a wildcard Kismet array operation resolve against its actual element type.
UK2Node_CallArrayFunction* ArrayCall(UEdGraph* Graph, const TCHAR* Name, UEdGraphPin* Array, UEdGraphPin* Exec = nullptr)
{
    auto* Result = Node<UK2Node_CallArrayFunction>(Graph);
    Result->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(Name));
    Result->AllocateDefaultPins();
    Wire(Array, Result, TEXT("TargetArray"));
    if (Exec) Wire(Exec, Result, TEXT("execute"));
    return Result;
}

// Read the indexed value on a path that has already checked array bounds.
UEdGraphPin* ArrayItem(UEdGraph* Graph, UEdGraphPin* Array, UEdGraphPin* Index, const TCHAR* Literal = nullptr)
{
    auto* Result = Node<UK2Node_GetArrayItem>(Graph);
    Result->AllocateDefaultPins();
    Wire(Array, Result->GetTargetArrayPin());
    if (Index) Wire(Index, Result->GetIndexPin());
    else Result->GetIndexPin()->DefaultValue = Literal;
    return Result->GetResultPin();
}

// Map the original character ID to the game's compact class image.
void MakeGlyphLookup(UBlueprint* BP, const StockRefs& Stock)
{
    auto* Entry = Function(BP, TEXT("GlyphFor"));
    auto* Graph = Entry->GetGraph();
    auto* Pawn = Input(Entry, TEXT("Source"), K2::PC_Object, APlayerCharacter::StaticClass());
    auto* Character = Read(Graph, APlayerCharacter::StaticClass(), TEXT("characterID"), Pawn);
    auto* Next = Then(Entry);
    for (int32 Index = 0; Index < Stock.CharacterIDs.Num(); ++Index)
    {
        auto* Equal = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"));
        Wire(Character, Equal, TEXT("A"));
        Pin(Equal, TEXT("B"))->DefaultObject = Stock.CharacterIDs[Index];
        auto* Match = Branch(Graph, Next, Out(Equal));
        ReturnObject(Graph, Then(Match), UTexture2D::StaticClass(), nullptr, Stock.ClassIcons[Index]);
        Next = Pin(Match, TEXT("else"));
    }
    ReturnObject(Graph, Next, UTexture2D::StaticClass());
}

// Return the native linear colour from one tint lookup branch.
void ReturnTint(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Value = nullptr)
{
    auto* Result = Node<UK2Node_FunctionResult>(Graph);
    Result->AllocateDefaultPins();
    auto ColorType = Type(K2::PC_Struct);
    ColorType.PinSubCategoryObject = TBaseStructure<FLinearColor>::Get();
    auto* Output = Result->CreateUserDefinedPin(TEXT("Value"), ColorType, EGPD_Input);
    Wire(Exec, Result, TEXT("execute"));
    if (Value) Wire(Value, Output);
    else Output->DefaultValue = TEXT("(R=1.0,G=1.0,B=1.0,A=1.0)");
}

// Read the stock lobby colour belonging to the class represented by each glyph.
void MakeGlyphTint(UBlueprint* BP, const StockRefs& Stock)
{
    auto* Entry = Function(BP, TEXT("GlyphTintFor"));
    auto* Graph = Entry->GetGraph();
    auto* Texture = Input(Entry, TEXT("Glyph"), K2::PC_Object, UTexture2D::StaticClass());
    auto* Next = Then(Entry);
    for (int32 Index = 0; Index < Stock.ClassIcons.Num(); ++Index)
    {
        auto* Equals = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"));
        Wire(Texture, Equals, TEXT("A"));
        Pin(Equals, TEXT("B"))->DefaultObject = Stock.ClassIcons[Index];
        auto* Match = Branch(Graph, Next, Out(Equals));
        auto* Data = Call(Graph, UPlayerCharacterID::StaticClass(), TEXT("GetCharacterData"));
        Pin(Data, TEXT("self"))->DefaultObject = Stock.CharacterIDs[Index];
        auto* HasData = Branch(Graph, Then(Match), Valid(Graph, Out(Data)));
        auto* Color = Call(Graph, UPlayerCharacterData::StaticClass(), TEXT("GetColor"), nullptr, Out(Data));
        ReturnTint(Graph, Then(HasData), Out(Color));
        ReturnTint(Graph, Pin(HasData, TEXT("else")));
        Next = Pin(Match, TEXT("else"));
    }
    ReturnTint(Graph, Next);
}

// Read a replicated stock stat by data asset.
UEdGraphPin* Stat(UEdGraph* Graph, UEdGraphPin* Component, UPawnStat* Asset)
{
    auto* Getter = Call(Graph, UPawnStatsComponent::StaticClass(), TEXT("GetStatValue"), nullptr, Component);
    Pin(Getter, TEXT("Stat"))->DefaultObject = Asset;
    return Out(Getter);
}

// Match the native metre range to the two replicated character locations.
UEdGraphPin* Covers(UEdGraph* Graph, UEdGraphPin* Metres, UEdGraphPin* Distance)
{
    auto* Range = Math(Graph, TEXT("Multiply_FloatFloat"), Metres, nullptr, UnitsPerMetre);
    return Math(Graph, TEXT("BooleanAND"), Math(Graph, TEXT("Greater_FloatFloat"), Metres, nullptr, TEXT("0.0")),
        Math(Graph, TEXT("LessEqual_FloatFloat"), Distance, Range));
}

// Read the corresponding original affliction flag.
UEdGraphPin* HasEffect(UEdGraph* Graph, UEdGraphPin* Component, UPawnAffliction* Effect)
{
    auto* CallEffect = Call(Graph, UPawnAfflictionComponent::StaticClass(), TEXT("IsAfflictedBy"), nullptr, Component);
    Pin(CallEffect, TEXT("Affliction"))->DefaultObject = Effect;
    return Out(CallEffect);
}

// Consider each teammate once, using the source's own equipped perk stats.
void MakeConsiderSource(UBlueprint* BP, const StockRefs& Stock)
{
    auto* Entry = Function(BP, TEXT("ConsiderSource"));
    auto* Graph = Entry->GetGraph();
    auto* Local = Input(Entry, TEXT("Recipient"), K2::PC_Object, APlayerCharacter::StaticClass());
    auto* Source = Input(Entry, TEXT("Source"), K2::PC_Object, APlayerCharacter::StaticClass());
    auto* Linked = Input(Entry, TEXT("LinkActive"), K2::PC_Boolean);
    auto* IsOther = Branch(Graph, Then(Entry), Math(Graph, TEXT("BooleanAND"), Valid(Graph, Source),
        Math(Graph, TEXT("NotEqual_ObjectObject"), Local, Source)));
    auto* Standing = Branch(Graph, Then(IsOther),
        Math(Graph, TEXT("Not_PreBool"), Out(Call(Graph, APlayerCharacter::StaticClass(), TEXT("IsDown"), nullptr, Source))));
    auto* Stats = Read(Graph, APlayerCharacter::StaticClass(), TEXT("PawnStatsComponent"), Source);
    auto* HasStats = Branch(Graph, Then(Standing), Valid(Graph, Stats));
    auto* GlyphCall = Call(Graph, BP->GeneratedClass, TEXT("GlyphFor"), Then(HasStats));
    Wire(Source, GlyphCall, TEXT("Source"));
    auto* Glyph = Pin(GlyphCall, TEXT("Value"));
    auto* HasGlyph = Branch(Graph, Then(GlyphCall), Valid(Graph, Glyph));
    auto* Distance = Call(Graph, AActor::StaticClass(), TEXT("GetDistanceTo"), nullptr, Source);
    Wire(Local, Distance, TEXT("OtherActor"));

    // An original passive affliction on the recipient distinguishes the link from the active overcharge.
    auto* Link = Branch(Graph, Then(HasGlyph), Math(Graph, TEXT("BooleanAND"), Linked,
        Covers(Graph, Stat(Graph, Stats, Stock.LinkRange), Out(Distance))));
    auto* AddLink = ArrayCall(Graph, TEXT("Array_Add"), Read(Graph, nullptr, TEXT("LinkIcons")), Then(Link));
    Wire(Glyph, AddLink, TEXT("NewItem"));

    // The original Hold the Line indicator lives on the provider. Combine it with the recipient's range.
    auto* SourceAffliction = Read(Graph, APlayerCharacter::StaticClass(), TEXT("PawnAfflictionComponent"), Source);
    auto* HasSourceAffliction = Branch(Graph, Pin(Link, TEXT("else")), Valid(Graph, SourceAffliction));
    Wire(Then(AddLink), HasSourceAffliction, TEXT("execute"));
    auto* Hold = Branch(Graph, Then(HasSourceAffliction), Math(Graph, TEXT("BooleanAND"),
        HasEffect(Graph, SourceAffliction, Stock.HoldAffliction), Math(Graph, TEXT("BooleanAND"),
        Math(Graph, TEXT("Greater_FloatFloat"), Stat(Graph, Stats, Stock.HoldStrength), nullptr, TEXT("0.0")),
        Covers(Graph, Stat(Graph, Stats, Stock.HoldRange), Out(Distance)))));
    auto* AddHold = ArrayCall(Graph, TEXT("Array_Add"), Read(Graph, nullptr, TEXT("HoldIcons")), Then(Hold));
    Wire(Glyph, AddHold, TEXT("NewItem"));
}

// Iterate the original mission roster and rebuild the two short source lists.
void MakeSample(UBlueprint* BP, const StockRefs& Stock)
{
    auto* Entry = Function(BP, TEXT("SampleSources"));
    auto* Graph = Entry->GetGraph();
    auto* SampleHost = Call(Graph, BP->GeneratedClass, TEXT("SampleAuthority"), Then(Entry));
    auto* ClearLink = ArrayCall(Graph, TEXT("Array_Clear"), Read(Graph, nullptr, TEXT("LinkIcons")), Then(SampleHost));
    auto* ClearHold = ArrayCall(Graph, TEXT("Array_Clear"), Read(Graph, nullptr, TEXT("HoldIcons")), Then(ClearLink));
    auto* Local = CastTo(Graph, Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerPawn"))), APlayerCharacter::StaticClass());
    auto* State = CastTo(Graph, Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetGameState"))), AFSDGameState::StaticClass());
    auto* HasLocal = Branch(Graph, Then(ClearHold), Math(Graph, TEXT("BooleanAND"), Valid(Graph, Local), Valid(Graph, State)));
    auto* Alive = Branch(Graph, Then(HasLocal),
        Math(Graph, TEXT("Not_PreBool"), Out(Call(Graph, APlayerCharacter::StaticClass(), TEXT("IsDown"), nullptr, Local))));
    auto* Affliction = Read(Graph, APlayerCharacter::StaticClass(), TEXT("PawnAfflictionComponent"), Local);
    auto* LocalStats = Read(Graph, APlayerCharacter::StaticClass(), TEXT("PawnStatsComponent"), Local);
    auto* HasAffliction = Branch(Graph, Then(Alive), Math(Graph, TEXT("BooleanAND"), Valid(Graph, Affliction), Valid(Graph, LocalStats)));
    // An equipped local perk can generate this same passive affliction without a remote provider.
    auto* Link = Math(Graph, TEXT("BooleanAND"), HasEffect(Graph, Affliction, Stock.LinkAffliction),
        Math(Graph, TEXT("LessEqual_FloatFloat"), Stat(Graph, LocalStats, Stock.LinkRange), nullptr, TEXT("0.0")));
    auto* List = Read(Graph, AFSDGameState::StaticClass(), TEXT("ActivePlayerCharacters"), State);
    auto* Count = ArrayCall(Graph, TEXT("Array_Length"), List);
    auto* Index = Read(Graph, nullptr, TEXT("RosterIndex"));
    auto* More = Branch(Graph, Store(Graph, Then(HasAffliction), TEXT("RosterIndex"), nullptr, TEXT("0")),
        Math(Graph, TEXT("Less_IntInt"), Index, Out(Count)));
    auto* Consider = Call(Graph, BP->GeneratedClass, TEXT("ConsiderSource"), Then(More));
    Wire(Local, Consider, TEXT("Recipient"));
    Wire(ArrayItem(Graph, List, Index), Consider, TEXT("Source"));
    Wire(Link, Consider, TEXT("LinkActive"));
    auto* Advance = Store(Graph, Then(Consider), TEXT("RosterIndex"), Math(Graph, TEXT("Add_IntInt"), Index, nullptr, TEXT("1")));
    Wire(Advance, More, TEXT("execute"));
    auto* Draw = Call(Graph, BP->GeneratedClass, TEXT("DrawSources"), Pin(More, TEXT("else")));
    Wire(Local, Draw, TEXT("Recipient"));
    for (auto* Ignore : {HasLocal, Alive, HasAffliction}) Wire(Pin(Ignore, TEXT("else")), Draw, TEXT("execute"));
}
