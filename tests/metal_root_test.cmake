cmake_minimum_required(VERSION 3.24)
# Check that GPU_ROOT stays a direct constant-memory load in optimized AIR.
set(out "${CMAKE_CURRENT_BINARY_DIR}/metal-root-test")
file(MAKE_DIRECTORY "${out}")
set(options -target metal -DNOGRAPHICSAPI_METAL -entry fragmentMain -stage fragment
    -fvk-use-c-layout -I "${CMAKE_CURRENT_LIST_DIR}/../include")
foreach(count 4 64)
    foreach(alignment 16 64)
        set(path "${out}/root_${count}_${alignment}")
        set(root "GPU_ROOT(TestRoot, root);")
        if(alignment EQUAL 64)
            set(root "GPU_ROOT(TestRoot, root, 64);")
        endif()
        file(WRITE "${path}.slang" "#include <NoGraphicsAPI/shader.slang>\n"
            "struct TestRoot { float4 values[${count}]; uint index; uint3 padding; };\n"
            "${root}\nfloat4 fragmentMain() : SV_Target { return root.values[root.index]; }\n")
        execute_process(COMMAND "${slang}" "${path}.slang" ${options} -O3 -o "${path}.metal" COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND "${xcrun}" -sdk "${sdk}" metal -std=metal4.0 -target "${target}" -O2 -S -emit-llvm
            "${path}.metal" -o "${path}.ll" COMMAND_ERROR_IS_FATAL ANY)
        file(READ "${path}.ll" air)
        math(EXPR mask "${alignment} - 1")
        if(air MATCHES "(^|[^a-zA-Z0-9_])(alloca|memcpy)([^a-zA-Z0-9_]|$)")
            message(FATAL_ERROR "${path}: root copied to per-invocation storage")
        endif()
        if(NOT air MATCHES "load <4 x float>[^\n]*addrspace[(]2[)][^\n]*align 16")
            message(FATAL_ERROR "${path}: missing aligned vector load from constant memory")
        endif()
        if(NOT air MATCHES "llvm[.]assume" OR NOT air MATCHES "and i64 [^\n]*, ${mask}([^0-9]|$)")
            message(FATAL_ERROR "${path}: lost root pointer alignment")
        endif()
    endforeach()
endforeach()
file(WRITE "${out}/invalid.slang" "#include <NoGraphicsAPI/shader.slang>\nstruct BadRoot { uint value; };\n"
    "GPU_ROOT(BadRoot, root);\nfloat4 fragmentMain() : SV_Target { return float4(root.value); }\n")
execute_process(COMMAND "${slang}" "${out}/invalid.slang" ${options} -o "${out}/invalid.metal"
    RESULT_VARIABLE status OUTPUT_VARIABLE log ERROR_VARIABLE log)
if(NOT status OR NOT log MATCHES "Root structs require a 16-byte stride")
    message(FATAL_ERROR "Expected invalid root stride diagnostic. ${log}")
endif()
