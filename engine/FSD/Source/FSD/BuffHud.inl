// Render the source emblems in the live stock Buff row.

// Place the indicator according to the game's visibility controls.
UK2Node_CallFunction* Visibility(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Widget, const TCHAR* Value)
{
    auto* Node = Call(Graph, UWidget::StaticClass(), TEXT("SetVisibility"), Exec, Widget);
    Pin(Node, TEXT("InVisibility"))->DefaultValue = Value;
    return Node;
}

// Follow the actual parent of an authored or game-owned widget.
UEdGraphPin* Parent(UEdGraph* Graph, UEdGraphPin* Widget)
{
    return Out(Call(Graph, UWidget::StaticClass(), TEXT("GetParent"), nullptr, Widget));
}

// Resolve the active stock indicator and its positive-effect row.
void MakeStockRow(UBlueprint* BP, const StockRefs& Stock)
{
    auto* Entry = Function(BP, TEXT("FindBuffRow"));
    auto* Graph = Entry->GetGraph();
    auto* Controller = Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerController")));
    auto* HasController = Branch(Graph, Then(Entry), Valid(Graph, Controller));
    auto* HUD = CastTo(Graph, Out(Call(Graph, APlayerController::StaticClass(), TEXT("GetHUD"), nullptr, Controller)),
        AFSDHUD::StaticClass());
    auto* HasHUD = Branch(Graph, Then(HasController), Valid(Graph, HUD));
    auto* Main = CastTo(Graph, Out(Call(Graph, AFSDHUD::StaticClass(), TEXT("GetHUDWidget"), nullptr, HUD)), Stock.Hud);
    auto* HasMain = Branch(Graph, Then(HasHUD), Valid(Graph, Main));
    auto* Indicator = Read(Graph, Stock.Hud, TEXT("HUD_DamageClass_Indicator"), Main);
    auto* HasIndicator = Branch(Graph, Then(HasMain), Valid(Graph, Indicator));
    auto* Row = Read(Graph, Stock.Indicator, TEXT("AfflictionBox_Right"), Indicator);
    ReturnObject(Graph, Then(HasIndicator), UHorizontalBox::StaticClass(), Row);
    for (auto* Missing : {HasController, HasHUD, HasMain, HasIndicator})
        ReturnObject(Graph, Pin(Missing, TEXT("else")), UHorizontalBox::StaticClass());
}

// Find the original Shield Link icon canvas so its badge follows the original icon.
void MakeLinkCanvas(UBlueprint* BP, const StockRefs& Stock)
{
    auto* Entry = Function(BP, TEXT("FindLinkCanvas"));
    auto* Graph = Entry->GetGraph();
    auto* Row = Input(Entry, TEXT("Row"), K2::PC_Object, UHorizontalBox::StaticClass());
    auto* Index = Read(Graph, nullptr, TEXT("SearchIndex"));
    auto* Count = Out(Call(Graph, UPanelWidget::StaticClass(), TEXT("GetChildrenCount"), nullptr, Row));
    auto* More = Branch(Graph, Store(Graph, Then(Entry), TEXT("SearchIndex"), nullptr, TEXT("0")),
        Math(Graph, TEXT("Less_IntInt"), Index, Count));
    auto* At = Call(Graph, UPanelWidget::StaticClass(), TEXT("GetChildAt"), nullptr, Row);
    Wire(Index, At, TEXT("Index"));
    auto* Item = CastTo(Graph, Out(At), Stock.Item);
    auto* HasItem = Branch(Graph, Then(More), Valid(Graph, Item));
    auto* Affliction = Read(Graph, Stock.Item, TEXT("Affliction"), Item);
    auto* Compare = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"));
    Wire(Affliction, Compare, TEXT("A"));
    Pin(Compare, TEXT("B"))->DefaultObject = Stock.LinkAffliction;
    auto* Match = Branch(Graph, Then(HasItem), Out(Compare));
    auto* Icon = Read(Graph, Stock.Item, TEXT("Icon"), Item);
    auto* HasIcon = Branch(Graph, Then(Match), Valid(Graph, Icon));
    ReturnObject(Graph, Then(HasIcon), UCanvasPanel::StaticClass(), CastTo(Graph, Parent(Graph, Icon), UCanvasPanel::StaticClass()));
    ReturnObject(Graph, Pin(More, TEXT("else")), UCanvasPanel::StaticClass());
    auto* Next = Store(Graph, Pin(Match, TEXT("else")), TEXT("SearchIndex"), Math(Graph, TEXT("Add_IntInt"), Index, nullptr, TEXT("1")));
    Wire(Pin(HasItem, TEXT("else")), Next->GetOwningNode(), TEXT("execute"));
    Wire(Pin(HasIcon, TEXT("else")), Next->GetOwningNode(), TEXT("execute"));
    Wire(Next, More, TEXT("execute"));
}

// Update the three small role images, collapsing unused slots.
void MakeBadgePaint(UBlueprint* BP, UClass* Widget)
{
    auto* Entry = Function(BP, TEXT("PaintBadges"));
    auto* Graph = Entry->GetGraph();
    auto* View = Input(Entry, TEXT("View"), K2::PC_Object, Widget);
    auto TypeArray = Type(K2::PC_Object, UTexture2D::StaticClass());
    TypeArray.ContainerType = EPinContainerType::Array;
    auto* Images = Entry->CreateUserDefinedPin(TEXT("Images"), TypeArray, EGPD_Output);
    TArray<UEdGraphPin*, TInlineAllocator<2>> Next{Then(Entry)};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(BadgeNames); ++Index)
    {
        const FString Literal = FString::FromInt(Index);
        auto* Check = ArrayCall(Graph, TEXT("Array_IsValidIndex"), Images);
        Pin(Check, TEXT("IndexToTest"))->DefaultValue = Literal;
        auto* HasImage = Branch(Graph, Next[0], Out(Check));
        if (Next.Num() == 2) Wire(Next[1], HasImage, TEXT("execute"));
        auto* Icon = Read(Graph, Widget, BadgeNames[Index], View);
        auto* Slot = Parent(Graph, Icon);
        auto* Texture = ArrayItem(Graph, Images, nullptr, *Literal);
        auto* Set = Call(Graph, UImage::StaticClass(), TEXT("SetBrushFromTexture"), Then(HasImage), Icon);
        Wire(Texture, Set, TEXT("Texture"));
        auto* Tint = Call(Graph, BP->GeneratedClass, TEXT("GlyphTintFor"), Then(Set));
        Wire(Texture, Tint, TEXT("Glyph"));
        auto* Paint = Call(Graph, UImage::StaticClass(), TEXT("SetColorAndOpacity"), Then(Tint), Icon);
        Wire(Pin(Tint, TEXT("Value")), Paint, TEXT("InColorAndOpacity"));
        auto* Show = Visibility(Graph, Then(Paint), Slot, TEXT("HitTestInvisible"));
        auto* Hide = Visibility(Graph, Pin(HasImage, TEXT("else")), Slot, TEXT("Collapsed"));
        Next = {Then(Show), Then(Hide)};
    }
}

// Anchor a badge at the bottom-right of the original icon canvas.
UEdGraphPin* AttachCanvas(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* View, UEdGraphPin* Canvas)
{
    auto* Add = Call(Graph, UCanvasPanel::StaticClass(), TEXT("AddChildToCanvas"), Exec, Canvas);
    Wire(View, Add, TEXT("Content"));
    auto* Slot = Out(Add);
    auto* Anchor = Call(Graph, UCanvasPanelSlot::StaticClass(), TEXT("SetAnchors"), Then(Add), Slot);
    Pin(Anchor, TEXT("InAnchors"))->DefaultValue = TEXT("(Minimum=(X=1.0,Y=1.0),Maximum=(X=1.0,Y=1.0))");
    auto* Align = Call(Graph, UCanvasPanelSlot::StaticClass(), TEXT("SetAlignment"), Then(Anchor), Slot);
    Pin(Align, TEXT("InAlignment"))->DefaultValue = TEXT("(X=1.0,Y=1.0)");
    auto* Auto = Call(Graph, UCanvasPanelSlot::StaticClass(), TEXT("SetAutoSize"), Then(Align), Slot);
    Pin(Auto, TEXT("InbAutoSize"))->DefaultValue = TEXT("true");
    return Then(Auto);
}

// Insert a missing recipient entry into the original Buff strip.
UEdGraphPin* AttachHold(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* View, UEdGraphPin* Row,
    UClass* Widget, UTexture2D* Texture)
{
    auto* Icon = Read(Graph, Widget, TEXT("EffectIcon"), View);
    auto* Slot = Read(Graph, Widget, TEXT("EffectSlot"), View);
    auto* Set = Call(Graph, UImage::StaticClass(), TEXT("SetBrushFromTexture"), Exec, Icon);
    Pin(Set, TEXT("Texture"))->DefaultObject = Texture;
    auto* Show = Visibility(Graph, Then(Set), Slot, TEXT("HitTestInvisible"));
    auto* Add = Call(Graph, UHorizontalBox::StaticClass(), TEXT("AddChildToHorizontalBox"), Then(Show), Row);
    Wire(View, Add, TEXT("Content"));
    return Then(Add);
}

// Reuse an owned widget and reopen it on the current HUD when necessary.
void MakeDraw(UBlueprint* BP, UClass* Widget, const StockRefs& Stock, bool bLink)
{
    const auto* ViewField = bLink ? TEXT("LinkView") : TEXT("HoldView");
    const auto* ImageField = bLink ? TEXT("LinkIcons") : TEXT("HoldIcons");
    auto* Entry = Function(BP, bLink ? TEXT("DrawLink") : TEXT("DrawHold"));
    auto* Graph = Entry->GetGraph();
    auto* Images = Read(Graph, nullptr, ImageField);
    auto* View = Read(Graph, nullptr, ViewField);
    auto* Count = ArrayCall(Graph, TEXT("Array_Length"), Images);
    // Overlapping Shield Link perks can produce one shared native effect with no replicated owner.
    auto* Active = Branch(Graph, Then(Entry), Math(Graph, bLink ? TEXT("EqualEqual_IntInt") : TEXT("Greater_IntInt"),
        Out(Count), nullptr, bLink ? TEXT("1") : TEXT("0")));
    auto* RowCall = Call(Graph, BP->GeneratedClass, TEXT("FindBuffRow"), Then(Active));
    auto* Row = Pin(RowCall, TEXT("Value"));
    auto* HasRow = Branch(Graph, Then(RowCall), Valid(Graph, Row));
    auto* Ready = Then(HasRow);
    UEdGraphPin* Target = Row;
    if (bLink)
    {
        auto* Find = Call(Graph, BP->GeneratedClass, TEXT("FindLinkCanvas"), Ready);
        Wire(Row, Find, TEXT("Row"));
        Target = Pin(Find, TEXT("Value"));
        Ready = Then(Find);
    }
    auto* ValidTarget = Branch(Graph, Ready, Valid(Graph, Target));
    auto* Hide = Branch(Graph, Pin(Active, TEXT("else")), Valid(Graph, View));
    for (auto* Unavailable : {HasRow, ValidTarget}) Wire(Pin(Unavailable, TEXT("else")), Hide, TEXT("execute"));
    Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Then(Hide), View);
    auto* Exists = Branch(Graph, Then(ValidTarget), Valid(Graph, View));
    auto* Create = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"), Pin(Exists, TEXT("else")));
    auto* WidgetPin = Pin(Create, TEXT("WidgetType"));
    WidgetPin->DefaultObject = Widget;
    Create->PinDefaultValueChanged(WidgetPin);
    Wire(Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerController"))), Create, TEXT("OwningPlayer"));
    auto* StoreView = Store(Graph, Then(Create), ViewField, CastTo(Graph, Out(Create), Widget));
    auto* Attached = Branch(Graph, Then(Exists), Math(Graph, TEXT("EqualEqual_ObjectObject"), Parent(Graph, View), Target));
    auto* HasView = Branch(Graph, StoreView, Valid(Graph, View));
    Wire(Pin(Attached, TEXT("else")), HasView, TEXT("execute"));
    auto* Add = bLink ? AttachCanvas(Graph, Then(HasView), View, Target) :
        AttachHold(Graph, Then(HasView), View, Row, Widget, Stock.HoldIcon);
    auto* Paint = Call(Graph, BP->GeneratedClass, TEXT("PaintBadges"), Add);
    Wire(Then(Attached), Paint, TEXT("execute"));
    Wire(View, Paint, TEXT("View"));
    Wire(Images, Paint, TEXT("Images"));
}

// Start the local controller's sampler as soon as the mission loader creates it.
void MakeTimer(UBlueprint* BP)
{
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Begin = Node<UK2Node_Event>(Graph);
    Begin->EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), AActor::StaticClass());
    Begin->bOverrideFunction = true;
    Begin->AllocateDefaultPins();
    auto* Self = Node<UK2Node_Self>(Graph);
    Self->AllocateDefaultPins();
    auto* Timer = Call(Graph, System::StaticClass(), TEXT("K2_SetTimer"), Then(Begin));
    Wire(Pin(Self, TEXT("self")), Timer, TEXT("Object"));
    Pin(Timer, TEXT("FunctionName"))->DefaultValue = TEXT("SampleSources");
    Pin(Timer, TEXT("Time"))->DefaultValue = SampleInterval;
    Pin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("true");

    auto* End = Node<UK2Node_Event>(Graph);
    End->EventReference.SetExternalMember(TEXT("ReceiveEndPlay"), AActor::StaticClass());
    End->bOverrideFunction = true;
    End->AllocateDefaultPins();
    auto* Link = Read(Graph, nullptr, TEXT("LinkView"));
    auto* Hold = Read(Graph, nullptr, TEXT("HoldView"));
    auto* HasLink = Branch(Graph, Then(End), Valid(Graph, Link));
    auto* RemoveLink = Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Then(HasLink), Link);
    auto* HasHold = Branch(Graph, Pin(HasLink, TEXT("else")), Valid(Graph, Hold));
    Wire(Then(RemoveLink), HasHold, TEXT("execute"));
    Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Then(HasHold), Hold);
}

// Generate the full Blueprint without runtime native code or custom replication.
void MakeController(const StockRefs& Stock, UClass* Widget)
{
    auto* BP = Make(CavePath, AActor::StaticClass());
    Member(BP, TEXT("LinkIcons"), UTexture2D::StaticClass(), true);
    Member(BP, TEXT("HoldIcons"), UTexture2D::StaticClass(), true);
    Member(BP, TEXT("LinkView"), Widget);
    Member(BP, TEXT("HoldView"), Widget);
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RosterIndex"), Type(K2::PC_Int)));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SearchIndex"), Type(K2::PC_Int)));
    Compile(BP);
    MakeGlyphLookup(BP, Stock);
    MakeGlyphTint(BP, Stock);
    Compile(BP);
    MakeStockRow(BP, Stock);
    MakeLinkCanvas(BP, Stock);
    MakeBadgePaint(BP, Widget);
    Compile(BP);
    MakeConsiderSource(BP, Stock);
    MakeDraw(BP, Widget, Stock, true);
    MakeDraw(BP, Widget, Stock, false);
    Compile(BP);
    MakeSample(BP, Stock);
    MakeTimer(BP);
    Compile(BP, true);
}
