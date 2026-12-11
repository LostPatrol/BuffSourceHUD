// Render the source emblems in the live stock Buff row.

// The SEDI progress bar includes vertical padding below the painted icon.
constexpr TCHAR SediIconBottomFraction[] = TEXT("0.72");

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

// Resolve one side of the stock affliction indicator.
void MakeStockRow(UBlueprint* BP, const StockRefs& Stock, bool bDebuff)
{
    auto* Entry = Function(BP, bDebuff ? TEXT("FindDebuffRow") : TEXT("FindBuffRow"));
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
    auto* Row = Read(Graph, Stock.Indicator, bDebuff ? TEXT("AfflictionBox_Left") : TEXT("AfflictionBox_Right"), Indicator);
    ReturnObject(Graph, Then(HasIndicator), UHorizontalBox::StaticClass(), Row);
    for (auto* Missing : {HasController, HasHUD, HasMain, HasIndicator})
        ReturnObject(Graph, Pin(Missing, TEXT("else")), UHorizontalBox::StaticClass());
}

// Find the original icon's canvas for a matching stock affliction.
void MakeEffectCanvas(UBlueprint* BP, const StockRefs& Stock)
{
    auto* Entry = Function(BP, TEXT("FindEffectCanvas"));
    auto* Graph = Entry->GetGraph();
    auto* Row = Input(Entry, TEXT("Row"), K2::PC_Object, UHorizontalBox::StaticClass());
    auto* Effect = Input(Entry, TEXT("Effect"), K2::PC_Object, UPawnAffliction::StaticClass());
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
    Wire(Effect, Compare, TEXT("B"));
    auto* Match = Branch(Graph, Then(HasItem), Out(Compare));
    auto* Icon = Read(Graph, Stock.Item, TEXT("Icon"), Item);
    auto* HasIcon = Branch(Graph, Then(Match), Valid(Graph, Icon));
    auto* Visible = Branch(Graph, Then(HasIcon), Math(Graph, TEXT("BooleanAND"),
        Out(Call(Graph, UWidget::StaticClass(), TEXT("IsVisible"), nullptr, Item)),
        Out(Call(Graph, UWidget::StaticClass(), TEXT("IsVisible"), nullptr, Icon))));
    ReturnObject(Graph, Then(Visible), UCanvasPanel::StaticClass(), CastTo(Graph, Parent(Graph, Icon), UCanvasPanel::StaticClass()));
    ReturnObject(Graph, Pin(More, TEXT("else")), UCanvasPanel::StaticClass());
    auto* Next = Store(Graph, Pin(Match, TEXT("else")), TEXT("SearchIndex"), Math(Graph, TEXT("Add_IntInt"), Index, nullptr, TEXT("1")));
    Wire(Pin(HasItem, TEXT("else")), Next->GetOwningNode(), TEXT("execute"));
    Wire(Pin(HasIcon, TEXT("else")), Next->GetOwningNode(), TEXT("execute"));
    Wire(Pin(Visible, TEXT("else")), Next->GetOwningNode(), TEXT("execute"));
    Wire(Next, More, TEXT("execute"));
}

// Match SEDI or either stock column, which can both contain the same affliction on different peers.
void MakeEffectTarget(UBlueprint* BP)
{
    auto* Entry = Function(BP, TEXT("FindEffectTarget"));
    auto* Graph = Entry->GetGraph();
    auto* Affliction = Input(Entry, TEXT("Affliction"), K2::PC_Object, UPawnAffliction::StaticClass());
    auto* Sedi = Call(Graph, BP->GeneratedClass, TEXT("FindSediTarget"), Then(Entry));
    Wire(Affliction, Sedi, TEXT("Affliction"));
    auto* SediTarget = Pin(Sedi, TEXT("Value"));
    auto* Found = Branch(Graph, Then(Sedi), Valid(Graph, SediTarget));
    ReturnObject(Graph, Then(Found), UWidget::StaticClass(), SediTarget);
    auto* Right = Call(Graph, BP->GeneratedClass, TEXT("FindBuffRow"), Pin(Found, TEXT("else")));
    auto* RightRow = Pin(Right, TEXT("Value"));
    auto* HasEffect = Branch(Graph, Then(Right), Valid(Graph, Affliction));
    ReturnObject(Graph, Pin(HasEffect, TEXT("else")), UWidget::StaticClass(), RightRow);

    auto* HasRight = Branch(Graph, Then(HasEffect), Valid(Graph, RightRow));
    auto* RightCanvas = Call(Graph, BP->GeneratedClass, TEXT("FindEffectCanvas"), Then(HasRight));
    Wire(RightRow, RightCanvas, TEXT("Row"));
    Wire(Affliction, RightCanvas, TEXT("Effect"));
    auto* RightTarget = Pin(RightCanvas, TEXT("Value"));
    auto* FoundRight = Branch(Graph, Then(RightCanvas), Valid(Graph, RightTarget));
    ReturnObject(Graph, Then(FoundRight), UWidget::StaticClass(), RightTarget);

    auto* Left = Call(Graph, BP->GeneratedClass, TEXT("FindDebuffRow"), Pin(FoundRight, TEXT("else")));
    Wire(Pin(HasRight, TEXT("else")), Left, TEXT("execute"));
    auto* LeftRow = Pin(Left, TEXT("Value"));
    auto* HasLeft = Branch(Graph, Then(Left), Valid(Graph, LeftRow));
    auto* LeftCanvas = Call(Graph, BP->GeneratedClass, TEXT("FindEffectCanvas"), Then(HasLeft));
    Wire(LeftRow, LeftCanvas, TEXT("Row"));
    Wire(Affliction, LeftCanvas, TEXT("Effect"));
    ReturnObject(Graph, Then(LeftCanvas), UWidget::StaticClass(), Pin(LeftCanvas, TEXT("Value")));
    ReturnObject(Graph, Pin(HasLeft, TEXT("else")), UWidget::StaticClass());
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
    auto* Align = Call(Graph, UHorizontalBoxSlot::StaticClass(), TEXT("SetVerticalAlignment"), Then(Add), Out(Add));
    Pin(Align, TEXT("InVerticalAlignment"))->DefaultValue = TEXT("VAlign_Center");
    return Then(Align);
}

// Overlay the existing badge at the SEDI progress bar's right-bottom viewport position.
UEdGraphPin* PositionSediBadge(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* View, UEdGraphPin* Icon)
{
    auto* InViewport = Branch(Graph, Exec, Out(Call(Graph, UUserWidget::StaticClass(), TEXT("IsInViewport"), nullptr, View)));
    auto* Detach = Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Pin(InViewport, TEXT("else")), View);
    auto* Add = Call(Graph, UUserWidget::StaticClass(), TEXT("AddToViewport"), Then(Detach), View);
    Pin(Add, TEXT("ZOrder"))->DefaultValue = TEXT("20");
    auto* Align = Call(Graph, UUserWidget::StaticClass(), TEXT("SetAlignmentInViewport"), Then(Add), View);
    Pin(Align, TEXT("Alignment"))->DefaultValue = TEXT("(X=1.0,Y=1.0)");

    auto* Geometry = Out(Call(Graph, UWidget::StaticClass(), TEXT("GetCachedGeometry"), nullptr, Icon));
    auto* Size = Call(Graph, USlateBlueprintLibrary::StaticClass(), TEXT("GetLocalSize"));
    Wire(Geometry, Size, TEXT("Geometry"));
    auto* Axes = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("BreakVector2D"));
    Wire(Out(Size), Axes, TEXT("InVec"));
    auto* Corner = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("MakeVector2D"));
    Wire(Pin(Axes, TEXT("X")), Corner, TEXT("X"));
    Wire(Math(Graph, TEXT("Multiply_FloatFloat"), Pin(Axes, TEXT("Y")), nullptr, SediIconBottomFraction), Corner, TEXT("Y"));
    auto* Convert = Call(Graph, USlateBlueprintLibrary::StaticClass(), TEXT("LocalToViewport"));
    HudWorldContext(Graph, Convert);
    Wire(Geometry, Convert, TEXT("Geometry"));
    Wire(Out(Corner), Convert, TEXT("LocalCoordinate"));
    auto* Position = Call(Graph, UUserWidget::StaticClass(), TEXT("SetPositionInViewport"), Then(Align), View);
    Wire(Then(InViewport), Position, TEXT("execute"));
    Wire(Pin(Convert, TEXT("PixelPosition")), Position, TEXT("Position"));
    return Then(Position);
}

// Reuse an owned widget and reopen it on the current HUD when necessary.
void MakeDraw(UBlueprint* BP, UClass* Widget, const StockRefs& Stock, const SourceEffect& Effect, UPawnAffliction* Affliction)
{
    auto* Entry = Function(BP, Effect.Draw);
    auto* Graph = Entry->GetGraph();
    auto* LinkConfirmed = &Effect == &PassiveLink ? Input(Entry, TEXT("Confirmed"), K2::PC_Boolean) : nullptr;
    auto* Images = Read(Graph, nullptr, Effect.Images);
    auto* View = Read(Graph, nullptr, Effect.Slot);
    auto* Count = ArrayCall(Graph, TEXT("Array_Length"), Images);
    auto* HasIcons = Math(Graph, TEXT("Greater_IntInt"), Out(Count), nullptr, TEXT("0"));
    if (LinkConfirmed)
    {
        // Unmodded hosts still use the original one-candidate fallback.
        HasIcons = Math(Graph, TEXT("BooleanAND"), HasIcons, Math(Graph, TEXT("BooleanOR"), LinkConfirmed,
            Math(Graph, TEXT("EqualEqual_IntInt"), Out(Count), nullptr, TEXT("1"))));
    }
    auto* Active = Branch(Graph, Then(Entry), HasIcons);
    auto* Find = Call(Graph, BP->GeneratedClass, TEXT("FindEffectTarget"), Then(Active));
    Pin(Find, TEXT("Affliction"))->DefaultObject = Affliction;
    auto* Target = Pin(Find, TEXT("Value"));
    auto* ValidTarget = Branch(Graph, Then(Find), Valid(Graph, Target));
    auto* Hide = Branch(Graph, Pin(Active, TEXT("else")), Valid(Graph, View));
    Wire(Pin(ValidTarget, TEXT("else")), Hide, TEXT("execute"));
    Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Then(Hide), View);
    auto* Exists = Branch(Graph, Then(ValidTarget), Valid(Graph, View));
    auto* Create = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"), Pin(Exists, TEXT("else")));
    auto* WidgetPin = Pin(Create, TEXT("WidgetType"));
    WidgetPin->DefaultObject = Widget;
    Create->PinDefaultValueChanged(WidgetPin);
    Wire(Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerController"))), Create, TEXT("OwningPlayer"));
    auto* StoreView = Store(Graph, Then(Create), Effect.Slot, CastTo(Graph, Out(Create), Widget));
    auto* HasView = Branch(Graph, StoreView, Valid(Graph, View));
    Wire(Then(Exists), HasView, TEXT("execute"));

    auto* Panel = Affliction ? CastTo(Graph, Target, UCanvasPanel::StaticClass()) : CastTo(Graph, Target, UHorizontalBox::StaticClass());
    auto* Ready = Then(HasView);
    UEdGraphPin* SediPosition = nullptr;
    if (Affliction)
    {
        auto* NativeCanvas = Branch(Graph, Ready, Valid(Graph, Panel));
        Ready = Then(NativeCanvas);
        SediPosition = PositionSediBadge(Graph, Pin(NativeCanvas, TEXT("else")), View, Target);
    }
    auto* Attached = Branch(Graph, Ready, Math(Graph, TEXT("EqualEqual_ObjectObject"), Parent(Graph, View), Panel));
    auto* Detach = Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Pin(Attached, TEXT("else")), View);
    auto* Add = Affliction ? AttachCanvas(Graph, Then(Detach), View, Panel) :
        AttachHold(Graph, Then(Detach), View, Panel, Widget, Stock.HoldIcon);
    auto* Paint = Call(Graph, BP->GeneratedClass, TEXT("PaintBadges"), Add);
    Wire(Then(Attached), Paint, TEXT("execute"));
    if (SediPosition) Wire(SediPosition, Paint, TEXT("execute"));
    Wire(View, Paint, TEXT("View"));
    Wire(Images, Paint, TEXT("Images"));
}

// Draw the authority results when present and keep the current guest-only fallback.
void MakeDrawSources(UBlueprint* BP)
{
    auto* Entry = Function(BP, TEXT("DrawSources"));
    auto* Graph = Entry->GetGraph();
    auto* Recipient = Input(Entry, TEXT("Recipient"), K2::PC_Object, APlayerCharacter::StaticClass());
    auto* ReadSnapshot = Call(Graph, BP->GeneratedClass, TEXT("FindSnapshot"), Then(Entry));
    Wire(Recipient, ReadSnapshot, TEXT("Recipient"));
    auto* Relay = Pin(ReadSnapshot, TEXT("Value"));
    auto* Exec = Then(ReadSnapshot);
    for (const auto* Effect : SourceEffects)
    {
        if (Effect != &PassiveLink && Effect != &HoldLine)
            Exec = Then(ArrayCall(Graph, TEXT("Array_Clear"), Read(Graph, nullptr, Effect->Images), Exec));
        auto* ReadImages = Call(Graph, BP->GeneratedClass, *FString::Printf(TEXT("Read%sImages"), Effect->Sources), Exec);
        Wire(Relay, ReadImages, TEXT("Snapshot"));
        Exec = Then(ReadImages);
    }
    for (const auto* Effect : SourceEffects)
    {
        auto* Draw = Call(Graph, BP->GeneratedClass, Effect->Draw, Exec);
        if (Effect == &PassiveLink) Wire(Valid(Graph, Relay), Draw, TEXT("Confirmed"));
        Exec = Then(Draw);
    }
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
    auto* Exec = Then(End);
    UEdGraphPin* Missing = nullptr;
    for (const auto* Effect : SourceEffects)
    {
        auto* View = Read(Graph, nullptr, Effect->Slot);
        auto* Exists = Branch(Graph, Exec, Valid(Graph, View));
        if (Missing) Wire(Missing, Exists, TEXT("execute"));
        Exec = Then(Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Then(Exists), View));
        Missing = Pin(Exists, TEXT("else"));
    }
}

// Generate the local HUD and the listen-server sampler in the same Blueprint.
void MakeController(const StockRefs& Stock, UClass* Widget, UClass* Snapshot, UClass* SediInterface)
{
    auto* BP = Make(CavePath, AActor::StaticClass());
    for (const auto* Effect : SourceEffects)
    {
        Member(BP, Effect->Images, UTexture2D::StaticClass(), true);
        Member(BP, Effect->Slot, Widget);
    }
    Member(BP, CollectedSources, APlayerCharacter::StaticClass(), true);
    Member(BP, TEXT("CurrentSnapshot"), Snapshot);
    Member(BP, SediResolverField, UActorComponent::StaticClass());
    for (const auto* Index : {TEXT("RosterIndex"), TEXT("SearchIndex"), SourceIndex, SnapshotIndex, RecipientIndex, ImageIndex})
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Index, Type(K2::PC_Int)));
    Compile(BP);
    MakeGlyphLookup(BP, Stock);
    MakeGlyphTint(BP, Stock);
    Compile(BP);
    MakeStockRow(BP, Stock, false);
    MakeStockRow(BP, Stock, true);
    MakeEffectCanvas(BP, Stock);
    MakeSediLookup(BP, SediInterface);
    MakeBadgePaint(BP, Widget);
    MakeFindSnapshot(BP, Snapshot);
    MakeSpawnSnapshot(BP, Snapshot);
    for (const auto* Effect : SourceEffects)
    {
        MakeCollector(BP, Stock, *Effect);
        MakeSnapshotImages(BP, Snapshot, *Effect);
    }
    Compile(BP);
    MakeEffectTarget(BP);
    Compile(BP);
    MakeConsiderSource(BP, Stock);
    MakeDraw(BP, Widget, Stock, PassiveLink, Stock.LinkAffliction);
    MakeDraw(BP, Widget, Stock, HoldLine, nullptr);
    MakeDraw(BP, Widget, Stock, Boost, Stock.BoostAffliction);
    MakeDraw(BP, Widget, Stock, GunnerShield, Stock.ShieldAffliction);
    MakeDraw(BP, Widget, Stock, Radiation, Stock.RadiationAffliction);
    MakeRefreshSnapshot(BP, Snapshot);
    Compile(BP);
    MakeAuthoritySampler(BP);
    MakeDrawSources(BP);
    Compile(BP);
    MakeSample(BP, Stock);
    MakeTimer(BP);
    Compile(BP, true);
}
