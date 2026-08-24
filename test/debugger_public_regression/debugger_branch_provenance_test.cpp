#include "debugger/breakpoint/breakpoint_manager.h"
#include "debugger/info/debug_info.h"
#include "debugger/inspector/expression_evaluator.h"
#include "debugger/inspector/scope_inspector.h"
#include "debugger/inspector/variable_inspector.h"
#include "debugger/vm/bvm_simulator.h"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace
{

using namespace apc_debug;

[[noreturn]] void fail(const std::string& message)
{
    std::cerr << "debugger_branch_provenance_test: " << message << '\n';
    std::exit(1);
}

void require(bool condition, const std::string& message)
{
    if (!condition) {
        fail(message);
    }
}

VariableDebugInfo makeVariable(
    const std::string& name,
    const std::string& type,
    const std::string& scopeName,
    ScopeId scopeId,
    size_t beginPC,
    size_t endPC,
    bool isParameter = false
)
{
    VariableDebugInfo variable;
    variable.name = name;
    variable.type = type;
    variable.scopeName = scopeName;
    variable.scopeId = scopeId;
    variable.isParameter = isParameter;
    variable.setAvailabilityRange(beginPC, endPC);
    return variable;
}

const VariableValue* findInspectedVariable(
    const std::vector<VariableValue>& variables,
    const std::string& name
)
{
    for (const auto& variable : variables) {
        if (variable.name == name) {
            return &variable;
        }
    }
    return nullptr;
}

size_t countInspectedVariables(
    const std::vector<VariableValue>& variables,
    const std::string& name
)
{
    size_t count = 0;
    for (const auto& variable : variables) {
        if (variable.name == name) {
            ++count;
        }
    }
    return count;
}

std::shared_ptr<DebugInfo> makeDebugInfo()
{
    auto info = std::make_shared<DebugInfo>();
    info->sourceFilename = "branch.ct";
    info->version = "2.0";

    auto functionScope = std::make_shared<ScopeDebugInfo>(
        "main", ScopeType::FUNCTION
    );
    functionScope->scopeId = 1;
    functionScope->setRange(0, 5);
    VariableDebugInfo expiredVariable;
    expiredVariable.name = "expired";
    expiredVariable.type = "int";
    expiredVariable.scopeName = "main";
    expiredVariable.scopeId = 1;
    expiredVariable.setAvailabilityRange(0, 4);
    functionScope->addVariable(expiredVariable);
    info->addScope(functionScope);

    auto thenScope = std::make_shared<ScopeDebugInfo>(
        "then", ScopeType::CONDITIONAL
    );
    thenScope->scopeId = 2;
    thenScope->setRange(4, 5);
    thenScope->parent = functionScope;
    VariableDebugInfo thenVariable;
    thenVariable.name = "thenOnly";
    thenVariable.type = "int";
    thenVariable.scopeName = "then";
    thenVariable.declLine = 10;
    thenVariable.declColumn = 1;
    thenVariable.isStackVar = true;
    thenVariable.stackOffset = 0;
    thenVariable.scopeId = 2;
    thenScope->addVariable(thenVariable);
    info->addVariable(thenVariable);
    functionScope->children.push_back(thenScope);
    info->addScope(thenScope);

    auto elseScope = std::make_shared<ScopeDebugInfo>(
        "else", ScopeType::CONDITIONAL
    );
    elseScope->scopeId = 3;
    elseScope->setRange(4, 5);
    elseScope->parent = functionScope;
    VariableDebugInfo elseVariable;
    elseVariable.name = "elseOnly";
    elseVariable.type = "int";
    elseVariable.scopeName = "else";
    elseVariable.declLine = 20;
    elseVariable.declColumn = 1;
    elseVariable.isStackVar = true;
    elseVariable.stackOffset = 0;
    elseVariable.scopeId = 3;
    elseScope->addVariable(elseVariable);
    info->addVariable(elseVariable);
    functionScope->children.push_back(elseScope);
    info->addScope(elseScope);

    const std::vector<std::string> opcodes{
        "OP_1", "OP_IF", "OP_ELSE", "OP_ENDIF"
    };
    for (size_t pc = 0; pc < opcodes.size(); ++pc) {
        info->addInstruction(
            pc,
            opcodes[pc],
            "",
            SourceLocation("branch.ct", pc + 1, 1)
        );
    }
    InstructionDebugInfo tail(4, SourceLocation("branch.ct", 10, 1));
    tail.opcode = "OP_1";
    SourceOrigin thenOrigin(SourceLocation("branch.ct", 10, 1));
    thenOrigin.scopeId = 2;
    thenOrigin.originalPC = 2;
    thenOrigin.path = {{1, BranchArm::Then}};
    SourceOrigin elseOrigin(SourceLocation("branch.ct", 20, 1));
    elseOrigin.scopeId = 3;
    elseOrigin.originalPC = 5;
    elseOrigin.path = {{1, BranchArm::Else}};
    tail.origins = {thenOrigin, elseOrigin};
    info->addInstruction(tail);
    info->addVariable(expiredVariable);
    return info;
}

void runPath(bool thenPath)
{
    const std::vector<std::string> bytecode{
        thenPath ? "OP_1" : "OP_0",
        "OP_IF",
        "OP_ELSE",
        "OP_ENDIF",
        "OP_1"
    };
    auto info = makeDebugInfo();
    require(info->validate(), "branch fixture is not valid V2 debug info");
    auto breakpoints = std::make_shared<BreakpointManager>(info);
    const size_t thenBreakpoint =
        breakpoints->addLineBreakpoint("branch.ct", 10);
    const size_t elseBreakpoint =
        breakpoints->addLineBreakpoint("branch.ct", 20);
    require(thenBreakpoint != 0 && elseBreakpoint != 0,
        "failed to resolve both many-to-one line breakpoints");

    BVMSimulator vm(bytecode, info);
    vm.setBreakpointManager(breakpoints);
    vm.run();

    require(vm.getState() == VMState::PAUSED && vm.getPC() == 4,
        "VM did not pause at the hoisted tail");
    require(vm.getCurrentLocation().line == (thenPath ? 10 : 20),
        "runtime trace selected the wrong source origin");
    require(
        breakpoints->getBreakpoint(thenBreakpoint)->getHitCount() ==
            (thenPath ? 1U : 0U),
        "then breakpoint crossed branch paths"
    );
    require(
        breakpoints->getBreakpoint(elseBreakpoint)->getHitCount() ==
            (thenPath ? 0U : 1U),
        "else breakpoint crossed branch paths"
    );

    const auto scope = info->getScopeAtPC(4, vm.getActiveBranchTrace());
    require(scope && scope->scopeId == (thenPath ? 2U : 3U),
        "runtime trace selected the wrong lexical scope");
    const auto variables =
        info->getVariablesInScope(4, vm.getActiveBranchTrace());
    require(variables.size() == 1 &&
                variables.front().name ==
                    (thenPath ? "thenOnly" : "elseOnly"),
        "inactive branch local leaked into variable lookup");
    require(
        info->getVariableInfo(
            thenPath ? "elseOnly" : "thenOnly",
            4,
            vm.getActiveBranchTrace()
        ) == nullptr,
        "scope lookup fell back to an inactive branch variable map copy"
    );
    require(
        info->getVariableInfo(
            "expired", 4, vm.getActiveBranchTrace()
        ) == nullptr,
        "half-open availability exposed a variable at its end PC"
    );

    const std::string activeName = thenPath ? "thenOnly" : "elseOnly";
    const std::string inactiveName = thenPath ? "elseOnly" : "thenOnly";
    const auto inspectedVariables = vm.getScopeInspector()->getVisibleVariables(
        4, vm.getActiveBranchTrace()
    );
    require(
        inspectedVariables.size() == 1 &&
            inspectedVariables.front().name == activeName,
        "ScopeInspector ignored the active branch trace"
    );

    StackState inspectorStack;
    inspectorStack.pushInt(7);
    require(
        vm.getVariableInspector()
                ->readVariable(
                    activeName,
                    inspectorStack,
                    4,
                    vm.getActiveBranchTrace()
                )
                .has_value() &&
            !vm.getVariableInspector()
                 ->readVariable(
                     inactiveName,
                     inspectorStack,
                     4,
                     vm.getActiveBranchTrace()
                 )
                 .has_value(),
        "VariableInspector crossed branch paths"
    );
    require(
        vm.getExpressionEvaluator()
                ->evaluate(
                    activeName,
                    inspectorStack,
                    4,
                    vm.getActiveBranchTrace()
                )
                .success &&
            !vm.getExpressionEvaluator()
                 ->evaluate(
                     inactiveName,
                     inspectorStack,
                     4,
                     vm.getActiveBranchTrace()
                 )
                 .success,
        "ExpressionEvaluator crossed branch paths"
    );
}

void runFunctionProvenanceLookup()
{
    auto info = std::make_shared<DebugInfo>();
    info->sourceFilename = "functions.ct";
    info->version = "2.0";

    FunctionDebugInfo alpha("_alpha");
    alpha.startPC = 9;
    alpha.endPC = 10;
    info->addFunction(alpha);
    FunctionDebugInfo beta("_beta");
    beta.startPC = 9;
    beta.endPC = 10;
    info->addFunction(beta);

    InstructionDebugInfo merged(9, SourceLocation("functions.ct", 3, 1));
    merged.opcode = "OP_1ADD";
    SourceOrigin alphaOrigin(SourceLocation("functions.ct", 3, 1));
    alphaOrigin.functionName = "_alpha";
    alphaOrigin.path = {{1, BranchArm::Then}};
    SourceOrigin betaOrigin(SourceLocation("functions.ct", 7, 1));
    betaOrigin.functionName = "_beta";
    betaOrigin.path = {{1, BranchArm::Else}};
    merged.origins = {alphaOrigin, betaOrigin};
    info->addInstruction(merged);

    const BranchTrace alphaTrace{{1, BranchArm::Then}};
    const BranchTrace betaTrace{{1, BranchArm::Else}};
    const auto* selectedAlpha = info->getFunctionAtPC(9, alphaTrace);
    const auto* selectedBeta = info->getFunctionAtPC(9, betaTrace);
    require(selectedAlpha && selectedAlpha->name == "_alpha" &&
                selectedBeta && selectedBeta->name == "_beta",
        "branch trace did not disambiguate merged function ranges");
    require(info->getFunctionAtPC(9, BranchTrace{{2, BranchArm::Then}}) ==
                nullptr,
        "incompatible function origin fell back to an arbitrary range");

    ScopeInspector scopeInspector(info);
    require(scopeInspector.getCurrentFunction(9, betaTrace) == selectedBeta,
        "ScopeInspector ignored function branch provenance");
}

void runLocalScopeChain()
{
    auto info = std::make_shared<DebugInfo>();
    info->sourceFilename = "locals.ct";
    info->version = "2.0";

    auto globalScope = std::make_shared<ScopeDebugInfo>(
        "global", ScopeType::GLOBAL
    );
    globalScope->scopeId = 10;
    globalScope->setRange(0, 8);
    globalScope->addVariable(
        makeVariable("globalOnly", "int", "global", 10, 0, 8)
    );

    auto functionScope = std::make_shared<ScopeDebugInfo>(
        "sum", ScopeType::FUNCTION
    );
    functionScope->scopeId = 11;
    functionScope->setRange(2, 6);
    functionScope->parent = globalScope;
    globalScope->children.push_back(functionScope);

    const auto parameter = makeVariable(
        "input", "int", "sum", INVALID_SCOPE_ID, 2, 6, true
    );
    const auto secondParameter = makeVariable(
        "other", "int", "sum", INVALID_SCOPE_ID, 2, 6, true
    );
    functionScope->addVariable(
        makeVariable("parentOnly", "int", "sum", 11, 2, 6)
    );
    functionScope->addVariable(
        makeVariable("shadowed", "int", "sum", 11, 2, 6)
    );
    functionScope->addVariable(
        makeVariable("masked", "int", "sum", 11, 2, 6)
    );
    functionScope->addVariable(
        makeVariable("expired", "int", "sum", 11, 2, 3)
    );

    auto blockScope = std::make_shared<ScopeDebugInfo>(
        "body", ScopeType::BLOCK
    );
    blockScope->scopeId = 12;
    blockScope->setRange(2, 6);
    blockScope->parent = functionScope;
    functionScope->children.push_back(blockScope);
    blockScope->addVariable(
        makeVariable("innerOnly", "int", "body", 12, 2, 6)
    );
    blockScope->addVariable(
        makeVariable("shadowed", "bool", "body", 12, 2, 6)
    );
    blockScope->addVariable(
        makeVariable("masked", "bool", "body", 12, 2, 3)
    );

    auto innerBlockScope = std::make_shared<ScopeDebugInfo>(
        "block", ScopeType::BLOCK
    );
    innerBlockScope->scopeId = 13;
    innerBlockScope->setRange(2, 6);
    innerBlockScope->parent = blockScope;
    blockScope->children.push_back(innerBlockScope);

    info->globalScope = globalScope;
    info->addScope(globalScope);
    info->addScope(functionScope);
    info->addScope(blockScope);
    info->addScope(innerBlockScope);

    FunctionDebugInfo function("sum");
    // Keep the compatibility-only parameter out of the scope copy and inspect
    // the function entry, where it must still be projected from the stack.
    function.startPC = 3;
    function.endPC = 6;
    function.scope = functionScope;
    function.scopeId = functionScope->scopeId;
    function.parameters = {parameter, secondParameter};
    info->addFunction(function);

    info->addInstruction(
        3, "OP_1", "", SourceLocation("locals.ct", 4, 1)
    );
    info->addInstruction(
        4, "OP_1", "", SourceLocation("locals.ct", 5, 1)
    );
    require(info->validate(), "locals fixture is not valid V2 debug info");

    StackState stack;
    stack.pushInt(7);
    stack.pushInt(9);
    VariableInspector inspector(info);
    const auto locals = inspector.getLocalVariables(stack, 3);

    require(locals.size() == 5,
        "local enumeration returned the wrong number of bindings");
    require(findInspectedVariable(locals, "innerOnly") != nullptr,
        "innermost block local was not enumerated");
    require(findInspectedVariable(locals, "parentOnly") != nullptr,
        "parent function local was not enumerated");
    require(countInspectedVariables(locals, "input") == 1,
        "function parameter was missing or duplicated");
    const auto* input = findInspectedVariable(locals, "input");
    const auto* other = findInspectedVariable(locals, "other");
    require(input && input->isValid && input->value == "7" &&
                input->stackOffset == 1 && other && other->isValid &&
                other->value == "9" && other->stackOffset == 0,
        "compatibility-only function parameters were projected incorrectly");
    const auto inputAfterEntry = inspector.readVariable("input", stack, 4);
    require(inputAfterEntry && inputAfterEntry->isValid &&
                inputAfterEntry->value == "7" &&
                inputAfterEntry->stackOffset == 1,
        "live explicit parameter was lost after the function entry");
    auto& mixedParameters = info->functions.at("sum").parameters;
    mixedParameters[1].hasExplicitAvailability = false;
    mixedParameters[1].availabilityRanges.clear();
    const auto mixedMetadataInput = inspector.readVariable("input", stack, 4);
    require(mixedMetadataInput && !mixedMetadataInput->isValid,
        "mixed parameter metadata shifted a neighbouring stack offset");

    auto inactiveSameName = makeVariable(
        "input", "int", "inactiveSibling", 99, 2, 6
    );
    info->functions.at("sum").localVars.push_back(inactiveSameName);
    const auto isolatedInput = inspector.readVariable("input", stack, 3);
    require(isolatedInput && isolatedInput->isValid &&
                isolatedInput->value == "7" &&
                isolatedInput->stackOffset == 1,
        "inactive sibling local hid a compatibility parameter");

    blockScope->addVariable(
        makeVariable("other", "bool", "body", 12, 2, 3)
    );
    require(!inspector.readVariable("other", stack, 3),
        "expired inner binding exposed a compatibility parameter");
    const auto inputBesideShadow = inspector.readVariable("input", stack, 3);
    require(inputBesideShadow && inputBesideShadow->isValid &&
                inputBesideShadow->value == "7" &&
                inputBesideShadow->stackOffset == 1,
        "shadowed parameter compressed a neighbouring stack offset");
    blockScope->addVariable(
        makeVariable("input", "bool", "body", 12, 2, 6)
    );
    const auto activeShadow = inspector.readVariable("input", stack, 3);
    require(activeShadow && !activeShadow->isValid &&
                activeShadow->type == "bool",
        "active inner binding exposed an outer parameter value");

    auto outerLegacy = makeVariable(
        "legacyShadow", "int", "block", 12, 2, 6
    );
    outerLegacy.declLine = 2;
    blockScope->addVariable(outerLegacy);
    auto innerLegacy = makeVariable(
        "legacyShadow", "int", "block", 13, 2, 6
    );
    innerLegacy.declLine = 3;
    innerBlockScope->addVariable(innerLegacy);
    outerLegacy.scopeId = INVALID_SCOPE_ID;
    info->functions.at("sum").localVars.push_back(outerLegacy);
    const auto ambiguousLegacy = inspector.readVariable(
        "legacyShadow", stack, 3
    );
    require(ambiguousLegacy && !ambiguousLegacy->isValid,
        "legacy scope metadata exposed a hidden outer local value");

    const auto* shadowed = findInspectedVariable(locals, "shadowed");
    require(shadowed && shadowed->type == "bool",
        "inner binding did not shadow the parent binding");
    require(findInspectedVariable(locals, "masked") == nullptr,
        "expired inner binding exposed an outer binding with the same name");
    require(findInspectedVariable(locals, "expired") == nullptr,
        "half-open variable availability was ignored");
    require(findInspectedVariable(locals, "globalOnly") == nullptr,
        "global variable leaked into local enumeration");
}

} // namespace

int main()
{
    runPath(true);
    runPath(false);
    runFunctionProvenanceLookup();
    runLocalScopeChain();
    std::cout << "debugger_branch_provenance_test: PASS\n";
    return 0;
}
