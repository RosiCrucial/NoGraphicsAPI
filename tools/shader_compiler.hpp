#pragma once
// Host tools only. A global Slang session can serve many compilations.
// Modules and diagnostics belong to a single variant of a single edit.
#include <NoGraphicsAPI/types.h>
#include <slang.h>
#include <slang-com-ptr.h>
#include <spirv-tools/libspirv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace shader_compiler
{
using Slang::ComPtr;

struct Request
{
    const char* path;
    const char* source;
    const char* entry;
    SlangStage stage;
    int option_count;
    const char* const* options;
    const char* debug = "-g0";
};

struct Variant
{
    ComPtr<slang::ISession> session;
    slang::IModule* module = nullptr;
    ComPtr<slang::IBlob> log, code;
    const uint32* words = nullptr;
    uint32 bytes = 0;

    bool compile(slang::IGlobalSession* global, const Request& request, bool buffer)
    {
        const char* flags[] = {"-target", "spirv", "-fvk-use-c-layout", "-matrix-layout-row-major", "-O3", request.debug,
            "-emit-spirv-directly", "-fvk-use-entrypoint-name", buffer ? "-D" : "-capability",
            buffer ? "NOGRAPHICSAPI_DESCRIPTOR_BUFFER" : "spvDescriptorHeapEXT"};
        int count = sizeof(flags) / sizeof(flags[0]);
        const char** args = new const char*[count + request.option_count + 4];
        memcpy(args, flags, sizeof(flags));
        bool profile = false;
        for (int i = 0; i < request.option_count; ++i)
        {
            if (!strcmp(request.options[i], "-profile")) profile = true;
            args[count++] = request.options[i];
        }
        if (!profile)
        {
            args[count++] = "-profile";
            args[count++] = "spirv_1_5";
        }
        if (request.stage == SLANG_STAGE_MESH || request.stage == SLANG_STAGE_AMPLIFICATION)
        {
            args[count++] = "-capability";
            args[count++] = "spvMeshShadingEXT";
        }
        slang::SessionDesc desc{};
        ComPtr<ISlangUnknown> storage;
        SlangResult result = global->parseCommandLineArguments(count, args, &desc, storage.writeRef());
        delete[] args;
        if (SLANG_FAILED(result) || desc.targetCount != 1 || desc.targets[0].format != SLANG_SPIRV ||
            SLANG_FAILED(global->createSession(desc, session.writeRef()))) return false;

        module = session->loadModuleFromSourceString("shader", request.path, request.source, log.writeRef());
        ComPtr<slang::IEntryPoint> entry;
        if (!module || SLANG_FAILED(module->findAndCheckEntryPoint(request.entry, request.stage, entry.writeRef(), log.writeRef()))) return false;
        slang::IComponentType* parts[] = {module, entry};
        ComPtr<slang::IComponentType> program, linked;
        if (SLANG_FAILED(session->createCompositeComponentType(parts, 2, program.writeRef(), log.writeRef())) ||
            SLANG_FAILED(program->link(linked.writeRef(), log.writeRef())) ||
            SLANG_FAILED(linked->getEntryPointCode(0, 0, code.writeRef(), log.writeRef()))) return false;
        if (code->getBufferSize() > UINT_MAX || code->getBufferSize() % 4) return false;
        words = static_cast<const uint32*>(code->getBufferPointer());
        bytes = uint32(code->getBufferSize());
        return true;
    }

    void diagnostics() const
    {
        if (log) fwrite(log->getBufferPointer(), 1, log->getBufferSize(), stderr);
    }
};

inline bool validate(const Variant& variant)
{
    spv_context context = spvContextCreate(SPV_ENV_VULKAN_1_4);
    spv_validator_options options = spvValidatorOptionsCreate();
    spvValidatorOptionsSetScalarBlockLayout(options, true);
    spv_const_binary_t binary{variant.words, variant.bytes / 4};
    spv_diagnostic diagnostic = nullptr;
    spv_result_t result = spvValidateWithOptions(context, options, &binary, &diagnostic);
    if (diagnostic) spvDiagnosticPrint(diagnostic);
    spvDiagnosticDestroy(diagnostic);
    spvValidatorOptionsDestroy(options);
    spvContextDestroy(context);
    return result == SPV_SUCCESS;
}

// NGAS v1 contains the native descriptor heap followed by the descriptor buffer.
inline bool write_package(FILE* file, const Variant (&variants)[2])
{
    uint32 header[] = {0x5341474e, 1, variants[0].bytes, variants[1].bytes};
    if (fwrite(header, sizeof(header), 1, file) != 1) return false;
    for (const Variant& v : variants)
        if (fwrite(v.words, v.bytes, 1, file) != 1) return false;
    return true;
}
}
