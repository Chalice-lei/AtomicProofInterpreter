#include "compiler_driver.h"

#include <filesystem>
#include <sstream>

#include "bytecode/script_decoder.h"
#include "error/error_manager.h"
#include "pass/compiler_pipeline.h"

namespace apc
{
namespace
{

std::string defaultCodeFileName(const std::string& sourceFile)
{
    std::filesystem::path path(sourceFile);
    std::string stem = path.stem().string();
    return stem.empty() ? "repl_cell" : stem;
}

} // namespace

CompilerResult CompilerDriver::compileSource(
    const std::string& sourceFile,
    const std::string& sourceCode,
    const CompilerOptions& options
)
{
    CompilerResult result;

    ErrorManager::getInstance().clear();
    ErrorManager::getInstance().setSourceContent(sourceFile, sourceCode);
    ErrorManager::getInstance().setColorOutput(options.colorDiagnostics);
    ErrorManager::getInstance().setShowContext(options.showDiagnosticContext);

    try {
        PassContext pipelineData;
        apc::pipeline::populateCompilerContext(
            pipelineData,
            apc::pipeline::CompilerPipelineOptions{
                .sourceFile = sourceFile,
                .sourceCode = sourceCode,
                .allowSubscopeAltstack = options.allowSubscopeAltstack,
                .fillBytes = false,
                .enableDebug = options.enableDebug,
                .writeDebugOutputFile =
                    options.enableDebug && !options.debugOutputFile.empty(),
                .debugOutputFile = options.debugOutputFile,
                .diagnostics = nullptr,
                .config = nullptr,
            }
        );

        namespace keys = apc::pipeline::keys;
        pipelineData.set(
            keys::kCodeFileName,
            std::make_shared<std::string>(
                options.codeFileName.empty() ? defaultCodeFileName(sourceFile)
                                             : options.codeFileName
            )
        );
        pipelineData.set(
            keys::kArtifactFormat, std::make_shared<std::string>("legacy_v1")
        );

        PassManager pm;
        if (options.exportResults) {
            apc::pipeline::registerStandardCompilerPasses(pm);
        } else {
            REGISTER_PASS(pm, LexerPass);
            REGISTER_PASS(pm, ParserPass);
            REGISTER_PASS(pm, ASTToBytecodePass);
            REGISTER_PASS(pm, BytecodePeepholePass);
            REGISTER_PASS(pm, BytecodeFinalizePass);
        }
        pm.run(pipelineData);

        if (ErrorManager::getInstance().hasErrors()) {
            result.errorMessage = "compilation failed";
            return result;
        }

        auto bytecodePtr = pipelineData.tryGet(keys::kLegacyBytecode);
        if (!bytecodePtr || bytecodePtr->first.empty()) {
            result.errorMessage = "compilation failed: no bytecode generated";
            return result;
        }

        result.rawInstructions = bytecodePtr->first;

        std::ostringstream hexOss;
        for (const auto& instr : result.rawInstructions) {
            if (!instr.empty() && instr[0] != '#') {
                hexOss << instr;
            }
        }
        result.hexBytecode = hexOss.str();
        result.asmInstructions = hexToAsmInstructions(result.hexBytecode);

        if (auto abi = pipelineData.tryGet(keys::kAbi)) {
            result.abi = *abi;
        }
        if (auto unlock = pipelineData.tryGet(keys::kUnlock)) {
            result.unlock = *unlock;
        }
        if (auto constructorParams =
                pipelineData.tryGet(keys::kConstructorParams)) {
            result.constructorParams = *constructorParams;
        }
        if (auto structs = pipelineData.tryGet(keys::kStructs)) {
            result.structs = *structs;
        }
        if (auto functions = pipelineData.tryGet(keys::kAllFunctions)) {
            result.functions = *functions;
        }

        nlohmann::ordered_json jsonData = nlohmann::ordered_json::object();
        if (!result.structs.empty()) {
            jsonData["structs"] = result.structs;
        }
        if (!result.abi.empty()) {
            jsonData["abi"] = result.abi;
        }
        jsonData["lock"] = {{"hex", result.hexBytecode}};
        if (!result.unlock.empty()) {
            jsonData["unlock"] = result.unlock;
        }
        if (!result.constructorParams.empty()) {
            jsonData["constructorParams"] = result.constructorParams;
        }
        if (!result.functions.empty()) {
            jsonData["functions"] = result.functions;
        }
        result.jsonData = std::move(jsonData);

#ifdef ENABLE_DEBUGGER
        if (auto debugInfo = pipelineData.tryGet(keys::kDebugInfo)) {
            result.debugInfo = debugInfo;
        }
#endif

        result.success = true;
        return result;
    } catch (const std::exception& e) {
        result.errorMessage = e.what();
        return result;
    }
}

std::vector<std::string> CompilerDriver::hexToAsmInstructions(
    const std::string& hexBytecode
)
{
    std::vector<std::string> instructions;

    try {
        std::string asmString = tbc::script_decoder::hex_to_asm(hexBytecode);
        std::istringstream asmIss(asmString);
        std::string token;
        while (asmIss >> token) {
            if (!token.empty()) {
                instructions.push_back(token);
            }
        }
    } catch (...) {
        instructions.clear();
    }

    return instructions;
}

} // namespace apc
