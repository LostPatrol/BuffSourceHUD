// Common K2 operations for the source sampler and HUD graphs.

// Add a node to the authoring graph with room to inspect its ports.
template<class T> T* Node(UEdGraph* Graph)
{
    auto* Result = NewObject<T>(Graph);
    Graph->AddNode(Result, false, false);
    Result->CreateNewGuid();
    Result->NodePosX = (Graph->Nodes.Num() % 5) * 360;
    Result->NodePosY = (Graph->Nodes.Num() / 5) * 180;
    return Result;
}

// Resolve a checked K2 pin by its internal name.
UEdGraphPin* Pin(UEdGraphNode* Item, const TCHAR* Name)
{
    auto* Result = Item->FindPin(FName(Name));
    checkf(Result, TEXT("Missing %s on %s"), Name, *Item->GetName());
    return Result;
}

// Apply the engine's normal connection rules, including automatic conversions.
void Wire(UEdGraphPin* From, UEdGraphPin* To)
{
    checkf(GetDefault<K2>()->TryCreateConnection(From, To), TEXT("Cannot connect %s.%s to %s.%s"),
        *From->GetOwningNode()->GetName(), *From->PinName.ToString(), *To->GetOwningNode()->GetName(), *To->PinName.ToString());
}

// Connect a value to a named pin.
void Wire(UEdGraphPin* From, UEdGraphNode* To, const TCHAR* Name) { Wire(From, Pin(To, Name)); }
// Get the ordinary K2 return pin.
UEdGraphPin* Out(UEdGraphNode* Item) { return Pin(Item, TEXT("ReturnValue")); }
// Get the ordinary K2 continuation pin.
UEdGraphPin* Then(UEdGraphNode* Item) { return Pin(Item, TEXT("then")); }

// Describe one reflected K2 type.
FEdGraphPinType Type(FName Category, UClass* Class = nullptr)
{
    FEdGraphPinType Result;
    Result.PinCategory = Category;
    Result.PinSubCategoryObject = Class;
    return Result;
}

// Build a stock or authored Blueprint invocation.
UK2Node_CallFunction* Call(UEdGraph* Graph, UClass* Class, const TCHAR* Name,
    UEdGraphPin* Exec = nullptr, UEdGraphPin* Target = nullptr)
{
    auto* Function = Class->FindFunctionByName(FName(Name));
    checkf(Function, TEXT("Missing %s.%s"), *Class->GetName(), Name);
    auto* Result = Node<UK2Node_CallFunction>(Graph);
    Result->SetFromFunction(Function);
    Result->AllocateDefaultPins();
    if (Exec) Wire(Exec, Result, TEXT("execute"));
    if (Target) Wire(Target, Result, TEXT("self"));
    return Result;
}

// Read a reflected member on this actor or on another object.
UEdGraphPin* Read(UEdGraph* Graph, UClass* Class, const TCHAR* Name, UEdGraphPin* Target = nullptr)
{
    auto* Result = Node<UK2Node_VariableGet>(Graph);
    if (Target) Result->VariableReference.SetExternalMember(FName(Name), Class);
    else Result->VariableReference.SetSelfMember(FName(Name));
    Result->AllocateDefaultPins();
    if (Target) Wire(Target, Result, TEXT("self"));
    return Pin(Result, Name);
}

// Write one actor-local member and continue execution.
UEdGraphPin* Store(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Field,
    UEdGraphPin* Value = nullptr, const TCHAR* Literal = nullptr)
{
    auto* Set = Node<UK2Node_VariableSet>(Graph);
    Set->VariableReference.SetSelfMember(FName(Field));
    Set->AllocateDefaultPins();
    Wire(Exec, Set, TEXT("execute"));
    if (Value) Wire(Value, Set, Field);
    if (Literal) Pin(Set, Field)->DefaultValue = Literal;
    return Then(Set);
}

// Cast a stock object or widget without mutating it.
UEdGraphPin* CastTo(UEdGraph* Graph, UEdGraphPin* Object, UClass* Class)
{
    auto* Result = Node<UK2Node_DynamicCast>(Graph);
    Result->TargetType = Class;
    Result->SetPurity(true);
    Result->AllocateDefaultPins();
    Wire(Object, Result->GetCastSourcePin());
    return Result->GetCastResultPin();
}

// Check a live object before making a stock method call.
UEdGraphPin* Valid(UEdGraph* Graph, UEdGraphPin* Object)
{
    auto* Result = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
    Wire(Object, Result, TEXT("Object"));
    return Out(Result);
}

// Route execution using an explicit K2 branch.
UK2Node_IfThenElse* Branch(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Cond)
{
    auto* Result = Node<UK2Node_IfThenElse>(Graph);
    Result->AllocateDefaultPins();
    Wire(Exec, Result, TEXT("execute"));
    Wire(Cond, Result, TEXT("Condition"));
    return Result;
}

// Generate a unary or binary Kismet math expression.
UEdGraphPin* Math(UEdGraph* Graph, const TCHAR* Name, UEdGraphPin* A = nullptr,
    UEdGraphPin* B = nullptr, const TCHAR* LiteralB = nullptr)
{
    auto* Result = Call(Graph, UKismetMathLibrary::StaticClass(), Name);
    if (A) Wire(A, Result, TEXT("A"));
    if (B) Wire(B, Result, TEXT("B"));
    if (LiteralB) Pin(Result, TEXT("B"))->DefaultValue = LiteralB;
    return Out(Result);
}

// Generate a local function with optional typed inputs and outputs.
UK2Node_FunctionEntry* Function(UBlueprint* BP, const TCHAR* Name)
{
    auto* Graph = FBlueprintEditorUtils::CreateNewGraph(BP, Name, UEdGraph::StaticClass(), K2::StaticClass());
    FBlueprintEditorUtils::AddFunctionGraph(BP, Graph, true, static_cast<UClass*>(nullptr));
    TArray<UK2Node_FunctionEntry*> Entries;
    Graph->GetNodesOfClass(Entries);
    check(Entries.Num() == 1);
    return Entries[0];
}

// Add one named input to the generated function.
UEdGraphPin* Input(UK2Node_FunctionEntry* Entry, const TCHAR* Name, FName Category, UClass* Class = nullptr)
{
    return Entry->CreateUserDefinedPin(Name, Type(Category, Class), EGPD_Output);
}

// Assign one of the replicated snapshot fields on its owner.
UEdGraphPin* StoreOn(UEdGraph* Graph, UEdGraphPin* Exec, UClass* Class, const TCHAR* Field,
    UEdGraphPin* Target, UEdGraphPin* Value)
{
    auto* Set = Node<UK2Node_VariableSet>(Graph);
    Set->VariableReference.SetExternalMember(FName(Field), Class);
    Set->AllocateDefaultPins();
    Wire(Exec, Set, TEXT("execute"));
    Wire(Target, Set, TEXT("self"));
    Wire(Value, Set, Field);
    return Then(Set);
}
