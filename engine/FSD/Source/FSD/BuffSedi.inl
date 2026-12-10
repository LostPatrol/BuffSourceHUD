// Find a visible SEDI 1.7 status icon or its positive row without replacing its widgets.

// Only the soft-loaded resolver imports the foreign widget packages.
constexpr TCHAR SediInterfacePath[] = TEXT("/Game/BuffSourceHUD/BPI_BuffSedi");
constexpr TCHAR SediResolverPath[] = TEXT("/Game/BuffSourceHUD/BP_BuffSediResolver");
constexpr TCHAR SediItemPath[] = TEXT("/Game/ModContentSEDI/Widgets/WBP_StatusItem");
constexpr TCHAR SediPanelPath[] = TEXT("/Game/ModContentSEDI/Widgets/WBP_StatusEffects");
constexpr TCHAR SediMessage[] = TEXT("ResolveSediTarget");
// Cache the optional resolver and reuse the two cursors across synchronous HUD walks.
constexpr TCHAR SediResolverField[] = TEXT("SediResolver");
constexpr TCHAR SediSearchIndex[] = TEXT("SediSearchIndex");
constexpr TCHAR CurrentWidget[] = TEXT("CurrentWidget");

// Supply the owning actor or component to world-context Blueprint library calls.
void HudWorldContext(UEdGraph* Graph, UEdGraphNode* CallNode)
{
    if (auto* Context = CallNode->FindPin(TEXT("WorldContextObject")))
    {
        auto* Self = Node<UK2Node_Self>(Graph);
        Self->AllocateDefaultPins();
        Wire(Pin(Self, TEXT("self")), Context);
    }
}

// Convert an object into its owning UObject when crossing a nested widget tree.
UEdGraphPin* WidgetOuter(UEdGraph* Graph, UEdGraphPin* Widget)
{
    auto* Outer = Call(Graph, System::StaticClass(), TEXT("GetOuterObject"));
    Wire(Widget, Outer, TEXT("Object"));
    return Out(Outer);
}

// Require a displayed viewport ancestor so collapsed or detached rows are ignored.
void MakeSediVisibility(UBlueprint* Resolver)
{
    auto* Entry = Function(Resolver, TEXT("FindVisibleWidget"));
    auto* Graph = Entry->GetGraph();
    auto* Target = Input(Entry, TEXT("Widget"), K2::PC_Object, UWidget::StaticClass());
    auto* Current = Read(Graph, nullptr, CurrentWidget);
    auto* Exists = Branch(Graph, Store(Graph, Then(Entry), CurrentWidget, Target), Valid(Graph, Current));
    auto* Visible = Branch(Graph, Then(Exists), Out(Call(Graph, UWidget::StaticClass(), TEXT("IsVisible"), nullptr, Current)));
    auto* ParentWidget = Out(Call(Graph, UWidget::StaticClass(), TEXT("GetParent"), nullptr, Current));
    auto* HasParent = Branch(Graph, Then(Visible), Valid(Graph, ParentWidget));
    Wire(Store(Graph, Then(HasParent), CurrentWidget, ParentWidget), Exists, TEXT("execute"));

    auto* User = CastTo(Graph, Current, UUserWidget::StaticClass());
    auto* IsUser = Branch(Graph, Pin(HasParent, TEXT("else")), Valid(Graph, User));
    auto* InViewport = Branch(Graph, Then(IsUser), Out(Call(Graph, UUserWidget::StaticClass(), TEXT("IsInViewport"), nullptr, User)));
    ReturnObject(Graph, Then(InViewport), UWidget::StaticClass(), Target);

    // Nested user widgets are outer objects of their own named widget trees.
    auto* Tree = CastTo(Graph, WidgetOuter(Graph, Current), UWidgetTree::StaticClass());
    auto* HasTree = Branch(Graph, Pin(IsUser, TEXT("else")), Valid(Graph, Tree));
    Wire(Pin(InViewport, TEXT("else")), HasTree, TEXT("execute"));
    auto* Owner = CastTo(Graph, WidgetOuter(Graph, Tree), UUserWidget::StaticClass());
    Wire(Store(Graph, Then(HasTree), CurrentWidget, Owner), Exists, TEXT("execute"));
    for (auto* Hidden : {Exists, Visible, HasTree})
        ReturnObject(Graph, Pin(Hidden, TEXT("else")), UWidget::StaticClass());
}

// Enumerate the exact foreign class and return only a visible icon or Buff row.
void MakeSediSearch(UBlueprint* Resolver, UClass* Class, bool bBuffRow)
{
    auto* Entry = Function(Resolver, bBuffRow ? TEXT("FindSediBuffRow") : TEXT("FindSediAffliction"));
    auto* Graph = Entry->GetGraph();
    auto* Find = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("GetAllWidgetsOfClass"), Then(Entry));
    HudWorldContext(Graph, Find);
    auto* ClassPin = Pin(Find, TEXT("WidgetClass"));
    ClassPin->DefaultObject = Class;
    Find->PinDefaultValueChanged(ClassPin);
    Pin(Find, TEXT("TopLevelOnly"))->DefaultValue = TEXT("false");
    auto Loop = Walk(Graph, Then(Find), Pin(Find, TEXT("FoundWidgets")), SediSearchIndex);
    auto* Item = CastTo(Graph, Loop.Item, Class);
    auto* HasItem = Branch(Graph, Then(Loop.More), Valid(Graph, Item));
    auto* Ready = Then(HasItem);
    UK2Node_IfThenElse* Match = nullptr;
    if (!bBuffRow)
    {
        auto* Effect = Input(Entry, TEXT("Affliction"), K2::PC_Object, UPawnAffliction::StaticClass());
        auto* Actual = Read(Graph, Class, TEXT("Affliction"), Item);
        Match = Branch(Graph, Ready, Math(Graph, TEXT("EqualEqual_ObjectObject"), Actual, Effect));
        Ready = Then(Match);
    }
    auto* Target = Read(Graph, Class, bBuffRow ? TEXT("EffectsBoxRight") : TEXT("IconBarPretty"), Item);
    auto* Inspect = Call(Graph, Resolver->GeneratedClass, TEXT("FindVisibleWidget"), Ready);
    Wire(Target, Inspect, TEXT("Widget"));
    auto* Result = Pin(Inspect, TEXT("Value"));
    auto* Visible = Branch(Graph, Then(Inspect), Valid(Graph, Result));
    ReturnObject(Graph, Then(Visible), UWidget::StaticClass(), Result);
    if (Match)
        NextItem(Loop, {Pin(HasItem, TEXT("else")), Pin(Match, TEXT("else")), Pin(Visible, TEXT("else"))});
    else
        NextItem(Loop, {Pin(HasItem, TEXT("else")), Pin(Visible, TEXT("else"))});
    ReturnObject(Graph, Pin(Loop.More, TEXT("else")), UWidget::StaticClass());
}

// Expose one dependency-free interface; a null affliction requests the positive row.
UClass* MakeSediInterface()
{
    auto* Interface = FKismetEditorUtilities::CreateBlueprint(UInterface::StaticClass(), CreatePackage(SediInterfacePath),
        FName(*FPackageName::GetLongPackageAssetName(SediInterfacePath)), BPTYPE_Interface,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), TEXT("BuffSourceHUD"));
    auto* Entry = Function(Interface, SediMessage);
    Input(Entry, TEXT("Affliction"), K2::PC_Object, UPawnAffliction::StaticClass());
    ReturnObject(Entry->GetGraph(), Then(Entry), UWidget::StaticClass());
    Compile(Interface, true);
    return Interface->GeneratedClass;
}

// Author against foreign field signatures, excluded from the packaged asset registry.
void MakeSediResolver(UClass* Interface)
{
    auto* Item = Make(SediItemPath, UUserWidget::StaticClass());
    Member(Item, TEXT("Affliction"), UPawnAffliction::StaticClass());
    Member(Item, TEXT("IconBarPretty"), UProgressBar::StaticClass());
    Compile(Item, true);
    auto* Panel = Make(SediPanelPath, UUserWidget::StaticClass());
    Member(Panel, TEXT("EffectsBoxRight"), UHorizontalBox::StaticClass());
    Compile(Panel, true);

    auto* Resolver = Make(SediResolverPath, UActorComponent::StaticClass());
    Member(Resolver, CurrentWidget, UWidget::StaticClass());
    check(FBlueprintEditorUtils::AddMemberVariable(Resolver, SediSearchIndex, Type(K2::PC_Int)));
    Compile(Resolver);
    MakeSediVisibility(Resolver);
    Compile(Resolver);
    MakeSediSearch(Resolver, Item->GeneratedClass, false);
    MakeSediSearch(Resolver, Panel->GeneratedClass, true);
    Compile(Resolver);

    auto* Graph = FBlueprintEditorUtils::CreateNewGraph(Resolver, SediMessage, UEdGraph::StaticClass(), K2::StaticClass());
    FBlueprintEditorUtils::CreateFunctionGraph(Resolver, Graph, false, Interface);
    auto& Description = Resolver->ImplementedInterfaces.AddDefaulted_GetRef();
    Description.Interface = Interface;
    Description.Graphs.Add(Graph);
    TArray<UK2Node_FunctionEntry*> Entries;
    Graph->GetNodesOfClass(Entries);
    check(Entries.Num() == 1);
    auto* Entry = Entries[0];
    auto* Effect = Pin(Entry, TEXT("Affliction"));
    auto* IsEffect = Branch(Graph, Then(Entry), Valid(Graph, Effect));
    auto* FindIcon = Call(Graph, Resolver->GeneratedClass, TEXT("FindSediAffliction"), Then(IsEffect));
    Wire(Effect, FindIcon, TEXT("Affliction"));
    auto* FindRow = Call(Graph, Resolver->GeneratedClass, TEXT("FindSediBuffRow"), Pin(IsEffect, TEXT("else")));
    auto* Result = FBlueprintEditorUtils::FindOrCreateFunctionResultNode(Entry);
    Pin(Result, TEXT("execute"))->BreakAllPinLinks();
    Wire(Then(FindIcon), Result, TEXT("execute"));
    Wire(Pin(FindIcon, TEXT("Value")), Result, TEXT("Value"));
    auto* RowResult = Node<UK2Node_FunctionResult>(Graph);
    RowResult->FunctionReference = Result->FunctionReference;
    RowResult->AllocateDefaultPins();
    Wire(Then(FindRow), RowResult, TEXT("execute"));
    Wire(Pin(FindRow, TEXT("Value")), RowResult, TEXT("Value"));
    Compile(Resolver, true);
}

// Construct a class path without a hard import into the local HUD Blueprint.
UEdGraphPin* SediSoftClass(UEdGraph* Graph, const TCHAR* Package)
{
    auto* MakePath = Call(Graph, System::StaticClass(), TEXT("MakeSoftClassPath"));
    Pin(MakePath, TEXT("PathString"))->DefaultValue = FString::Printf(TEXT("%s.%s_C"), Package, *FPackageName::GetLongPackageAssetName(Package));
    auto* Convert = Call(Graph, System::StaticClass(), TEXT("Conv_SoftClassPathToSoftClassRef"));
    Wire(Out(MakePath), Convert, TEXT("SoftClassPath"));
    return Out(Convert);
}

// Load the adapter only after the SEDI widget class already exists in memory.
void MakeSediLookup(UBlueprint* BP, UClass* Interface)
{
    auto* Entry = Function(BP, TEXT("FindSediTarget"));
    auto* Graph = Entry->GetGraph();
    auto* Effect = Input(Entry, TEXT("Affliction"), K2::PC_Object, UPawnAffliction::StaticClass());
    auto* Resolver = Read(Graph, nullptr, SediResolverField);
    auto* Ready = Branch(Graph, Then(Entry), Valid(Graph, Resolver));
    auto* Detect = Call(Graph, System::StaticClass(), TEXT("Conv_SoftClassReferenceToClass"));
    Wire(SediSoftClass(Graph, SediPanelPath), Detect, TEXT("SoftClass"));
    auto* ClassValid = Call(Graph, System::StaticClass(), TEXT("IsValidClass"));
    Wire(Out(Detect), ClassValid, TEXT("Class"));
    auto* Available = Branch(Graph, Pin(Ready, TEXT("else")), Out(ClassValid));
    auto* Load = Call(Graph, System::StaticClass(), TEXT("LoadClassAsset_Blocking"), Then(Available));
    Wire(SediSoftClass(Graph, SediResolverPath), Load, TEXT("AssetClass"));
    auto* AsComponent = Node<UK2Node_ClassDynamicCast>(Graph);
    AsComponent->TargetType = UActorComponent::StaticClass();
    AsComponent->SetPurity(true);
    AsComponent->AllocateDefaultPins();
    Wire(Out(Load), AsComponent->GetCastSourcePin());
    auto* Loaded = Branch(Graph, Then(Load), AsComponent->GetBoolSuccessPin());
    auto* Add = Call(Graph, AActor::StaticClass(), TEXT("AddComponentByClass"), Then(Loaded));
    Wire(AsComponent->GetCastResultPin(), Add, TEXT("Class"));
    Wire(Out(Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"))), Add, TEXT("RelativeTransform"));
    Pin(Add, TEXT("bManualAttachment"))->DefaultValue = TEXT("true");
    auto* StoreComponent = Store(Graph, Then(Add), SediResolverField, Out(Add));

    auto* Find = Node<UK2Node_Message>(Graph);
    Find->FunctionReference.SetExternalMember(SediMessage, Interface);
    Find->AllocateDefaultPins();
    Wire(Then(Ready), Find, TEXT("execute"));
    Wire(StoreComponent, Find, TEXT("execute"));
    Wire(Resolver, Find, TEXT("self"));
    Wire(Effect, Find, TEXT("Affliction"));
    ReturnObject(Graph, Then(Find), UWidget::StaticClass(), Pin(Find, TEXT("Value")));
    ReturnObject(Graph, Pin(Available, TEXT("else")), UWidget::StaticClass());
    ReturnObject(Graph, Pin(Loaded, TEXT("else")), UWidget::StaticClass());
}
