#include "performance.hpp"
#include <string.h>

int main()
{
    using namespace petafab_perf;
    Session off;
    if (!off.open(nullptr) || off.report || off.file) return 1;
    Report metrics{};
    for (uint32 i = 0; i < sample_window + 20; ++i) metrics.frame_encode.add(1000 - i);
    metrics.ipc = {2, 22, 200};
    metrics.text_handled(10, 15, {2, 22, 200});
    metrics.text_handled(20, 42, {1, 12, 142});
    metrics.submitted(60, 42, 11);
    metrics.submitted(75, 13, 0);
    if (metrics.text_ipc.requests != 1 || metrics.text_ipc.sent_bytes != 10 || metrics.text_ipc.received_bytes != 58 ||
        metrics.coalesced_text_events != 1 || metrics.text_to_submit.count != 1 || metrics.text_to_submit.data[0] != 50 ||
        metrics.quads != 55 || metrics.atlas_upload_bytes != 11) return 2;
    FILE* sink = tmpfile();
    if (!sink) return 3;
    metrics.write(sink);
    rewind(sink);
    char output[4096]{};
    size_t length = fread(output, 1, sizeof(output) - 1, sink);
    fclose(sink);
    if (!length || !strstr(output, "\"slider_dispatch\":{\"count\":0,\"window\":0,\"p50_ns\":null,\"p95_ns\":null,\"p99_ns\":null,\"max_ns\":null}") ||
        !strstr(output, "\"frame_encode\":{\"count\":532,\"window\":512,\"p50_ns\":724,\"p95_ns\":955,\"p99_ns\":975,\"max_ns\":980}") ||
        !strstr(output, "\"text_dispatch\":{\"count\":2,\"window\":2,\"p50_ns\":5,\"p95_ns\":22,\"p99_ns\":22,\"max_ns\":22}")) return 4;
    return 0;
}
