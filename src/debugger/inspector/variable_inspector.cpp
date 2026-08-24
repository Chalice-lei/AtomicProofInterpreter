#include "variable_inspector.h"

#include "../../util/type_utils.h"

#include <algorithm>

namespace apc_debug
{
namespace
{
bool isLikelyText(const std::string& s)
{
    if (s.empty()) {
        return false;
    }
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return (c >= 32 && c <= 126);
    });
}

VariableValue makeUnavailableValue(
    const std::string& varName,
    const std::string& varType
)
{
    VariableValue result;
    result.name = varName;
    result.type = varType;
    result.value = "<unavailable>";
    result.stackOffset = -1;
    result.isValid = false;
    return result;
}

const VariableDebugInfo* findFunctionVariable(
    const FunctionDebugInfo& function,
    const std::string& variableName
)
{
    auto local = std::find_if(
        function.localVars.begin(),
        function.localVars.end(),
        [&](const VariableDebugInfo& variable) {
            return variable.name == variableName;
        }
    );
    if (local != function.localVars.end()) {
        return &*local;
    }
    auto parameter = std::find_if(
        function.parameters.begin(),
        function.parameters.end(),
        [&](const VariableDebugInfo& variable) {
            return variable.name == variableName;
        }
    );
    return parameter != function.parameters.end() ? &*parameter : nullptr;
}

std::vector<VariableDebugInfo> collectProjectedVariables(
    const FunctionDebugInfo& func,
    size_t currentLine,
    size_t currentPC
)
{
    size_t firstLocalLine = 0;
    std::vector<VariableDebugInfo> orderedVars;

    for (const auto& localVar : func.localVars) {
        if (firstLocalLine == 0 || localVar.declLine < firstLocalLine) {
            firstLocalLine = localVar.declLine;
        }
        if ((currentLine == 0 || localVar.declLine < currentLine) &&
            localVar.isAvailableAtPC(currentPC)) {
            orderedVars.push_back(localVar);
        }
    }

    if (orderedVars.empty() && currentLine > 0 &&
        (firstLocalLine == 0 || currentLine <= firstLocalLine) &&
        currentPC == func.startPC) {
        for (const auto& parameter : func.parameters) {
            if (parameter.isAvailableAtPC(currentPC)) {
                orderedVars.push_back(parameter);
            }
        }
    }

    return orderedVars;
}
} // namespace


VariableInspector::VariableInspector(std::shared_ptr<DebugInfo> debugInfo)
    : m_debugInfo(debugInfo)
{}

std::string VariableInspector::formatValue(
    const std::string& rawValue,
    const std::string& type
)
{
    if (type == "int" || type == "number" || type == "Number") {
        if (rawValue.empty()) {
            return "0";
        }
        return rawValue;
    } else if (type == "bool" || type == "boolean" || type == "Boolean") {
        return (rawValue == "1" || rawValue == "true") ? "true" : "false";
    } else if (type == "string" || type == "String") {
        return "\"" + rawValue + "\"";
    } else if (type == "address" || type == "Address") {
        // 优先可读文本，否则按 pubkeyhash 语义
        if (isLikelyText(rawValue)) {
            return "\"" + rawValue + "\"";
        }
        if (rawValue.rfind("pubkeyhash:0x", 0) == 0) {
            return rawValue;
        }
        return "\"" + rawValue + "\"";
    } else if (type == "hex" || type == "Hex") {
        return "0x" + rawValue;
    } else if (type.find("hex") == 0) {
        // hexN
        return "0x" + rawValue;
    } else {
        return rawValue;
    }
}

std::optional<VariableValue> VariableInspector::readVariable(
    const std::string& varName,
    const StackState& stack,
    size_t currentPC
)
{
    return readVariable(varName, stack, currentPC, BranchTrace{});
}

std::optional<VariableValue> VariableInspector::readVariable(
    const std::string& varName,
    const StackState& stack,
    size_t currentPC,
    const BranchTrace& branchTrace
)
{
    if (!m_debugInfo) {
        return std::nullopt;
    }

    const auto visibleVariables =
        m_debugInfo->getVariablesInScope(currentPC, branchTrace);
    const auto activeScope =
        m_debugInfo->getScopeAtPC(currentPC, branchTrace);
    const auto* func = m_debugInfo->getFunctionAtPC(
        currentPC, branchTrace
    );
    const auto visibleIt = std::find_if(
        visibleVariables.begin(),
        visibleVariables.end(),
        [&varName](const VariableDebugInfo& variable) {
            return variable.name == varName;
        }
    );
    std::vector<const ScopeDebugInfo*> activeScopeChain;
    for (auto current = activeScope;
         current && current->type != ScopeType::GLOBAL;
         current = current->parent.lock()) {
        if (std::find(
                activeScopeChain.begin(),
                activeScopeChain.end(),
                current.get()
            ) != activeScopeChain.end()) {
            break;
        }
        activeScopeChain.push_back(current.get());
        if (current->type == ScopeType::FUNCTION) {
            break;
        }
    }
    const auto hasScopedBinding = [&](const std::string& name) {
        for (const auto* current : activeScopeChain) {
            if (std::any_of(
                    current->variables.begin(),
                    current->variables.end(),
                    [&](const VariableDebugInfo& variable) {
                        return variable.name == name;
                    }
                )) {
                return true;
            }
        }
        return false;
    };
    const auto isScopeOnActiveChain = [&](ScopeId scopeId) {
        return scopeId != INVALID_SCOPE_ID &&
               std::any_of(
                   activeScopeChain.begin(),
                   activeScopeChain.end(),
                   [&](const ScopeDebugInfo* scope) {
                       return scope->scopeId == scopeId;
                   }
               );
    };
    const auto isCompatibilityParameter = [&](const std::string& name) {
        return func && !hasScopedBinding(name) &&
               std::any_of(
                   func->parameters.begin(),
                   func->parameters.end(),
                   [&](const VariableDebugInfo& parameter) {
                       return parameter.name == name &&
                              parameter.isAvailableAtPC(currentPC);
                   }
               );
    };
    const auto isSameVisibleBinding = [&activeScopeChain](
        const VariableDebugInfo& candidate,
        const VariableDebugInfo& visible
    ) {
        if (candidate.scopeId != INVALID_SCOPE_ID &&
            visible.scopeId != INVALID_SCOPE_ID) {
            return candidate.scopeId == visible.scopeId;
        }
        if (candidate.isParameter != visible.isParameter ||
            (!candidate.type.empty() && !visible.type.empty() &&
             candidate.type != visible.type)) {
            return false;
        }
        if (!candidate.scopeName.empty() && !visible.scopeName.empty() &&
            candidate.scopeName != visible.scopeName) {
            return false;
        }
        if (candidate.declLine > 0 && visible.declLine > 0) {
            return candidate.declLine == visible.declLine &&
                   candidate.declColumn == visible.declColumn;
        }

        // With incomplete legacy metadata, a name is safe only when the
        // active lexical chain contains a single declaration for it.
        size_t declarationCount = 0;
        for (const auto* scope : activeScopeChain) {
            declarationCount += static_cast<size_t>(std::count_if(
                scope->variables.begin(),
                scope->variables.end(),
                [&](const VariableDebugInfo& variable) {
                    return variable.name == visible.name;
                }
            ));
        }
        return declarationCount <= 1;
    };
    if (activeScope && visibleIt == visibleVariables.end() &&
        !isCompatibilityParameter(varName)) {
        return std::nullopt;
    }
    if (!activeScope && !branchTrace.empty() &&
        !m_debugInfo->getSourceLocation(currentPC, branchTrace).isValid()) {
        return std::nullopt;
    }

    if (func) {
        SourceLocation loc =
            m_debugInfo->getSourceLocation(currentPC, branchTrace);
        std::vector<VariableDebugInfo> orderedVars =
            collectProjectedVariables(*func, loc.line, currentPC);
        if (activeScope) {
            orderedVars.erase(
                std::remove_if(
                    orderedVars.begin(),
                    orderedVars.end(),
                    [&](const VariableDebugInfo& candidate) {
                        // A hidden outer binding still occupies a physical
                        // stack slot. Remove only bindings owned by scopes
                        // outside the active lexical chain.
                        if (candidate.scopeId != INVALID_SCOPE_ID) {
                            return !isScopeOnActiveChain(candidate.scopeId);
                        }
                        // Parameters remain physical stack slots even while
                        // an inner declaration shadows their names.
                        if (candidate.isParameter) {
                            return false;
                        }
                        return std::none_of(
                            visibleVariables.begin(),
                            visibleVariables.end(),
                            [&](const VariableDebugInfo& visible) {
                                return visible.name == candidate.name &&
                                       isSameVisibleBinding(
                                           candidate, visible
                                       );
                            }
                        );
                    }
                ),
                orderedVars.end()
            );
        }
        // An inactive sibling local can make the legacy projection non-empty
        // before scope filtering and then disappear. Restore entry parameters,
        // plus later live parameters when complete V2 lifetime metadata proves
        // the entire parameter layout. Mixed legacy/V2 metadata is ambiguous.
        const bool hasCompleteExplicitParameterLayout =
            !func->parameters.empty() &&
            std::all_of(
                func->parameters.begin(),
                func->parameters.end(),
                [](const VariableDebugInfo& parameter) {
                    return parameter.hasExplicitAvailability;
                }
            );
        if (orderedVars.empty() &&
            (currentPC == func->startPC ||
             hasCompleteExplicitParameterLayout)) {
            for (const auto& parameter : func->parameters) {
                // Shadowing changes name resolution, not physical layout.
                // Retain every live parameter slot so neighbouring offsets do
                // not move when one parameter is hidden by an inner binding.
                if (parameter.isAvailableAtPC(currentPC) &&
                    (currentPC == func->startPC ||
                     parameter.hasExplicitAvailability)) {
                    orderedVars.push_back(parameter);
                }
            }
        }

        if (!orderedVars.empty() && orderedVars.size() <= stack.size()) {
            size_t firstStackIndex = stack.size() - orderedVars.size();
            for (size_t i = 0; i < orderedVars.size(); ++i) {
                const auto& candidate = orderedVars[i];
                if (candidate.name != varName) {
                    continue;
                }
                const bool matchesVisibleBinding =
                    visibleIt != visibleVariables.end() &&
                    isSameVisibleBinding(candidate, *visibleIt);
                const bool matchesCompatibilityParameter =
                    visibleIt == visibleVariables.end() &&
                    candidate.isParameter &&
                    isCompatibilityParameter(candidate.name);
                if (!matchesVisibleBinding &&
                    !matchesCompatibilityParameter) {
                    continue;
                }
                size_t bottomIndex = firstStackIndex + i;
                size_t depth = stack.size() - 1 - bottomIndex;
                return readStackValue(
                    static_cast<int>(depth),
                    candidate.name,
                    candidate.type,
                    stack
                );
            }
        }

        if (visibleIt != visibleVariables.end()) {
            return makeUnavailableValue(varName, visibleIt->type);
        }
        if (const auto* functionVariable =
                findFunctionVariable(*func, varName)) {
            return makeUnavailableValue(varName, functionVariable->type);
        }
    }

    const auto* varInfo = m_debugInfo->getVariableInfo(
        varName, currentPC, branchTrace
    );
    if (!varInfo) {
        return std::nullopt;
    }

    if (func && varInfo->isParameter) {
        SourceLocation loc =
            m_debugInfo->getSourceLocation(currentPC, branchTrace);
        size_t firstLocalLine = 0;
        for (const auto& localVar : func->localVars) {
            if (firstLocalLine == 0 || localVar.declLine < firstLocalLine) {
                firstLocalLine = localVar.declLine;
            }
        }
        if (firstLocalLine > 0 && loc.line > firstLocalLine) {
            return makeUnavailableValue(varName, varInfo->type);
        }
    }

    if (varInfo->isStackVar && varInfo->stackOffset >= 0) {
        return readStackValue(
            varInfo->stackOffset, varName, varInfo->type, stack
        );
    }

    // 非栈变量暂返回无效值
    return makeUnavailableValue(varName, varInfo->type);
}

std::optional<VariableValue> VariableInspector::readStackValue(
    int stackOffset,
    const std::string& varName,
    const std::string& varType,
    const StackState& stack
)
{
    if (stackOffset < 0 || stackOffset >= static_cast<int>(stack.size())) {
        return std::nullopt;
    }

    StackElement element = stack.peek(static_cast<size_t>(stackOffset));

    VariableValue result;
    result.name = varName;
    result.type = varType;
    result.rawValue = extractRawValue(element, varType);
    result.value = formatValue(result.rawValue, varType);
    result.stackOffset = stackOffset;
    result.isValid = true;

    if (isArrayType(varType)) {
        auto arrayValue = parseArrayType(varName, varType, element);
        if (arrayValue) {
            return arrayValue;
        }
    } else if (isCompoundType(varType)) {
        auto compoundValue = parseCompoundType(varName, varType, element);
        if (compoundValue) {
            return compoundValue;
        }
    }

    return result;
}

std::vector<VariableValue>
VariableInspector::getAllVariables(const StackState& stack, size_t currentPC)
{
    return getAllVariables(stack, currentPC, BranchTrace{});
}

std::vector<VariableValue> VariableInspector::getAllVariables(
    const StackState& stack,
    size_t currentPC,
    const BranchTrace& branchTrace
)
{
    std::vector<VariableValue> result;

    if (!m_debugInfo) {
        return result;
    }

    auto scopedVars =
        m_debugInfo->getVariablesInScope(currentPC, branchTrace);
    if (!scopedVars.empty()) {
        for (const auto& varInfo : scopedVars) {
            auto varValue = readVariable(
                varInfo.name, stack, currentPC, branchTrace
            );
            if (varValue) {
                result.push_back(*varValue);
            }
        }
        return result;
    }

    // 作用域查询失败：退化遍历全局变量表
    for (const auto& [name, varInfo] : m_debugInfo->variables) {
        (void)varInfo;
        auto varValue = readVariable(name, stack, currentPC, branchTrace);
        if (varValue) {
            result.push_back(*varValue);
        }
    }

    return result;
}

std::vector<VariableValue>
VariableInspector::getLocalVariables(const StackState& stack, size_t currentPC)
{
    return getLocalVariables(stack, currentPC, BranchTrace{});
}

std::vector<VariableValue> VariableInspector::getLocalVariables(
    const StackState& stack,
    size_t currentPC,
    const BranchTrace& branchTrace
)
{
    std::vector<VariableValue> result;

    if (!m_debugInfo) {
        return result;
    }

    auto scope = m_debugInfo->getScopeAtPC(currentPC, branchTrace);
    if (!scope) {
        const auto* function = m_debugInfo->getFunctionAtPC(
            currentPC, branchTrace
        );
        const auto location =
            m_debugInfo->getSourceLocation(currentPC, branchTrace);
        if (!function ||
            (!branchTrace.empty() && !location.isValid())) {
            return result;
        }

        const auto projected = collectProjectedVariables(
            *function,
            location.line,
            currentPC
        );
        if (!projected.empty() && projected.size() <= stack.size()) {
            const size_t firstStackIndex = stack.size() - projected.size();
            for (size_t index = 0; index < projected.size(); ++index) {
                const size_t bottomIndex = firstStackIndex + index;
                const size_t depth = stack.size() - 1 - bottomIndex;
                auto value = readStackValue(
                    static_cast<int>(depth),
                    projected[index].name,
                    projected[index].type,
                    stack
                );
                if (value) {
                    result.push_back(*value);
                }
            }
        } else {
            for (const auto& variable : projected) {
                result.push_back(
                    makeUnavailableValue(variable.name, variable.type)
                );
            }
        }
        return result;
    }

    std::vector<VariableDebugInfo> localVariables;
    std::vector<std::string> visibleNames;
    std::vector<const ScopeDebugInfo*> visitedScopes;

    // Walk from the innermost lexical scope towards its function. Recording
    // a name before checking its PC range preserves lexical shadowing: an
    // expired inner binding must not reveal an outer binding with that name.
    for (auto currentScope = scope;
         currentScope && currentScope->type != ScopeType::GLOBAL;) {
        if (std::find(
                visitedScopes.begin(),
                visitedScopes.end(),
                currentScope.get()
            ) != visitedScopes.end()) {
            break;
        }
        visitedScopes.push_back(currentScope.get());

        for (const auto& variable : currentScope->variables) {
            if (std::find(
                    visibleNames.begin(), visibleNames.end(), variable.name
                ) != visibleNames.end()) {
                continue;
            }
            visibleNames.push_back(variable.name);
            if (variable.isAvailableAtPC(currentPC)) {
                localVariables.push_back(variable);
            }
        }

        if (currentScope->type == ScopeType::FUNCTION) {
            break;
        }
        currentScope = currentScope->parent.lock();
    }

    // V2 duplicates parameters in the function scope. Keep the function
    // table as a compatibility fallback for older producers, while applying
    // the same shadowing and PC-availability rules.
    if (scope->type != ScopeType::GLOBAL) {
        if (const auto* function = m_debugInfo->getFunctionAtPC(
                currentPC, branchTrace
            )) {
            for (const auto& parameter : function->parameters) {
                if (std::find(
                        visibleNames.begin(),
                        visibleNames.end(),
                        parameter.name
                    ) != visibleNames.end()) {
                    continue;
                }
                visibleNames.push_back(parameter.name);
                if (parameter.isAvailableAtPC(currentPC)) {
                    localVariables.push_back(parameter);
                }
            }
        }
    }

    for (const auto& varInfo : localVariables) {
        auto varValue = readVariable(
            varInfo.name, stack, currentPC, branchTrace
        );
        // Parameters are consumed as execution advances. Keep the existing
        // locals contract by omitting consumed parameters while still
        // exposing parameters that can be inspected at the current PC.
        if (varValue && (!varInfo.isParameter || varValue->isValid)) {
            result.push_back(*varValue);
        }
    }

    return result;
}

std::vector<VariableValue>
VariableInspector::getGlobalVariables(const StackState& stack, size_t currentPC)
{
    (void)currentPC;
    std::vector<VariableValue> result;
    if (!m_debugInfo || !m_debugInfo->globalScope) {
        return result;
    }

    for (const auto& varInfo : m_debugInfo->globalScope->variables) {
        if (varInfo.isStackVar && varInfo.stackOffset >= 0) {
            auto value = readStackValue(
                varInfo.stackOffset,
                varInfo.name,
                varInfo.type,
                stack
            );
            result.push_back(
                value ? *value
                      : makeUnavailableValue(varInfo.name, varInfo.type)
            );
        } else {
            result.push_back(makeUnavailableValue(varInfo.name, varInfo.type));
        }
    }
    return result;
}

std::optional<VariableValue> VariableInspector::parseCompoundType(
    const std::string& varName,
    const std::string& varType,
    const StackElement& element
)
{
    // 复合类型可能跨多个栈元素；当前仅返回原始值
    VariableValue result;
    result.name = varName;
    result.type = varType;
    result.rawValue = extractRawValue(element, varType);
    result.value = formatValue(result.rawValue, varType);
    result.isValid = true;
    result.stackOffset = -1;

    // TODO: 从 DebugInfo 取结构体定义并解析字段

    return result;
}

std::optional<VariableValue> VariableInspector::parseArrayType(
    const std::string& varName,
    const std::string& varType,
    const StackElement& element
)
{
    auto arrayInfo = parseArrayTypeName(varType);
    if (!arrayInfo) {
        return std::nullopt;
    }

    VariableValue result;
    result.name = varName;
    result.type = varType;
    result.rawValue = extractRawValue(element, varType);
    result.value = formatValue(result.rawValue, varType);
    result.isValid = true;
    result.stackOffset = -1; // 数组可能跨多个栈元素

    // TODO: 解析数组元素

    return result;
}

std::string VariableInspector::parseBasicType(
    const std::string& rawValue,
    const std::string& type
)
{
    return formatValue(rawValue, type);
}

std::string VariableInspector::extractRawValue(
    const StackElement& element,
    const std::string& varType
)
{
    // 原始值语义按类型分发；hex/hexN 不带 0x（formatValue 会补）
    if (varType == "int" || varType == "number" || varType == "Number") {
        auto v = element.toInt();
        return v ? std::to_string(*v) : "0";
    }

    if (varType == "bool" || varType == "boolean" || varType == "Boolean") {
        auto v = element.toInt();
        return (v && *v != 0) ? "1" : "0";
    }

    if (varType == "string" || varType == "String") {
        return std::string(element.data.begin(), element.data.end());
    }

    if (varType == "address" || varType == "Address") {
        // 编译器地址字面量：0x14 + 20 字节 pubkeyhash
        if (element.data.size() == 21 && element.data[0] == 0x14) {
            StackElement hashElement(
                std::vector<uint8_t>(element.data.begin() + 1, element.data.end())
            );
            return "pubkeyhash:0x" + hashElement.toHexString(false);
        }
        // 兼容旧行为
        return std::string(element.data.begin(), element.data.end());
    }

    if (varType == "hex" || varType == "Hex" || varType.rfind("hex", 0) == 0) {
        return element.toHexString(false);
    }

    return element.toHexString(true);
}

bool VariableInspector::isBasicType(const std::string& type)
{
    static const std::vector<std::string> basicTypes =
        {"int",
         "number",
         "Number",
         "bool",
         "boolean",
         "Boolean",
         "string",
         "String",
         "address",
         "Address",
         "hex",
         "Hex"};

    if (std::find(basicTypes.begin(), basicTypes.end(), type) !=
        basicTypes.end()) {
        return true;
    }

    // hexN
    if (type.find("hex") == 0 && type.length() > 3) {
        return std::all_of(type.begin() + 3, type.end(), ::isdigit);
    }

    return false;
}

bool VariableInspector::isArrayType(const std::string& type)
{
    return apc::util::isFixedArrayType(type);
}

bool VariableInspector::isCompoundType(const std::string& type)
{
    return !isBasicType(type) && !isArrayType(type);
}

std::optional<VariableInspector::ArrayTypeInfo>
VariableInspector::parseArrayTypeName(const std::string& type)
{
    auto arrayType = apc::util::parseFixedArrayType(type);
    if (!arrayType) {
        return std::nullopt;
    }

    return ArrayTypeInfo{arrayType->elementType, arrayType->size};
}

} // namespace apc_debug
