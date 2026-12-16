#include "shader_compiler.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace shader_compiler;

static SlangStage stage_id(const char* name)
{
    if (!strcmp(name, "vertex")) return SLANG_STAGE_VERTEX;
    if (!strcmp(name, "fragment")) return SLANG_STAGE_FRAGMENT;
    if (!strcmp(name, "compute")) return SLANG_STAGE_COMPUTE;
    if (!strcmp(name, "mesh")) return SLANG_STAGE_MESH;
    if (!strcmp(name, "amplification")) return SLANG_STAGE_AMPLIFICATION;
    return SLANG_STAGE_NONE;
}

static void escape(FILE* file, const char* path)
{
    for (; *path; ++path)
    {
        if (*path == '$') fputc('$', file);
        if (*path == '#' || *path == ' ' || *path == ':') fputc('\\', file);
        fputc(*path == '\\' ? '/' : *path, file);
    }
}

static bool publish(const char* path, const Variant (&variants)[2], const char* target = nullptr)
{
    size_t size = strlen(path) + 32;
    char* temporary = new char[size];
#ifdef _WIN32
    snprintf(temporary, size, "%s.%lu.tmp", path, GetCurrentProcessId());
#else
    snprintf(temporary, size, "%s.%d.tmp", path, getpid());
#endif
    FILE* file = fopen(temporary, "wb");
    bool ok = file != nullptr;
    if (file)
    {
        if (target)
        {
            escape(file, target);
            fputc(':', file);
            for (const Variant& v : variants)
                for (int i = 0; i < v.module->getDependencyFileCount(); ++i)
                {
                    fputc(' ', file);
                    escape(file, v.module->getDependencyFilePath(i));
                }
            ok = fputc('\n', file) != EOF && !ferror(file);
        }
        else ok = write_package(file, variants);
        if (fclose(file)) ok = false;
#ifdef _WIN32
        if (ok) ok = MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
        if (ok) ok = rename(temporary, path) == 0;
#endif
        if (!ok) remove(temporary);
    }
    if (!ok) fprintf(stderr, "Cannot publish %s\n", path);
    delete[] temporary;
    return ok;
}

struct Optimized
{
    spv_binary binary = nullptr;
    ~Optimized() { spvBinaryDestroy(binary); }
};

static bool optimize(Variant& variant, const char* config, bool debug, Optimized& out)
{
    FILE* file = fopen(config, "r");
    if (!file) { perror(config); return false; }
    spv_optimizer_t* optimizer = spvOptimizerCreate(SPV_ENV_VULKAN_1_4);
    bool ok = true;
    char line[4096];
    while (fgets(line, sizeof(line), file))
    {
        if (strncmp(line, "--", 2) || (debug && !strncmp(line, "--strip-", 8))) continue;
        line[strcspn(line, " \t\r\n")] = 0;
        if (!spvOptimizerRegisterPassFromFlag(optimizer, line))
        {
            fprintf(stderr, "Invalid optimizer pass: %s\n", line);
            ok = false;
            break;
        }
    }
    if (ferror(file)) ok = false;
    fclose(file);
    spv_validator_options validation = spvValidatorOptionsCreate();
    spvValidatorOptionsSetScalarBlockLayout(validation, true);
    spv_optimizer_options options = spvOptimizerOptionsCreate();
    spvOptimizerOptionsSetValidatorOptions(options, validation);
    if (ok) ok = spvOptimizerRun(optimizer, variant.words, variant.bytes / 4, &out.binary, options) == SPV_SUCCESS;
    spvOptimizerOptionsDestroy(options);
    spvValidatorOptionsDestroy(validation);
    spvOptimizerDestroy(optimizer);
    if (!ok || out.binary->wordCount > UINT_MAX / 4) return false;
    variant.words = out.binary->code;
    variant.bytes = uint32(out.binary->wordCount * 4);
    return true;
}

static bool compile(const Request& request, const char* output, const char* depfile, const char* config, bool debug)
{
    ComPtr<slang::IGlobalSession> global;
    if (SLANG_FAILED(slang::createGlobalSession(global.writeRef()))) return false;
    Variant variants[2];
    Optimized optimized[2];
    for (int i = 0; i < 2; ++i)
    {
        Variant& v = variants[i];
        if (!v.compile(global, request, i != 0))
        {
            v.diagnostics();
            fprintf(stderr, "Failed to compile %s in %s\n", request.entry, request.path);
            return false;
        }
        if (config && !optimize(v, config, debug, optimized[i])) return false;
        if (!validate(v)) return false;
    }
    return (!depfile || publish(depfile, variants, output)) && publish(output, variants);
}

int main(int argc, char** argv)
{
    const char *output = nullptr, *entry = nullptr, *depfile = nullptr, *config = nullptr;
    SlangStage stage = SLANG_STAGE_NONE;
    char debug[] = "-g0";
    int first = 2;
    while (first < argc && strcmp(argv[first], "--"))
    {
        const char* name = argv[first++];
        if (first == argc) return 2;
        const char* value = argv[first++];
        if (!strcmp(name, "-o") || !strcmp(name, "--output")) output = value;
        else if (!strcmp(name, "--entry")) entry = value;
        else if (!strcmp(name, "--stage")) stage = stage_id(value);
        else if (!strcmp(name, "--depfile")) depfile = value;
        else if (!strcmp(name, "--opt-config")) config = value;
        else if (!strcmp(name, "--debug-level") && value[0] >= '0' && value[0] <= '2' && !value[1]) debug[2] = value[0];
        else { fprintf(stderr, "Invalid compiler option %s %s\n", name, value); return 2; }
    }
    if (!output || !entry || stage == SLANG_STAGE_NONE)
    {
        fprintf(stderr, "Usage: compile_shader source -o output --entry name --stage stage [--depfile path] [-- Slang options]\n");
        return 2;
    }
    if (first < argc) ++first;
    FILE* file = fopen(argv[1], "rb");
    if (!file) { perror(argv[1]); return 1; }
    if (fseek(file, 0, SEEK_END)) { fclose(file); return 1; }
    long size = ftell(file);
    if (size < 0) { fclose(file); return 1; }
    rewind(file);
    char* source = new char[size + 1];
    bool ok = fread(source, 1, size, file) == size_t(size);
    fclose(file);
    source[size] = 0;
    if (ok) ok = compile({argv[1], source, entry, stage, argc - first, argv + first, debug}, output, depfile, config, debug[2] != '0');
    delete[] source;
    return ok ? 0 : 1;
}
