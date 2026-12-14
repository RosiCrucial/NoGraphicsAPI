// Bounded instrumentation for the native Goo host. All counters belong to the SDL thread.
#pragma once
#include <NoGraphicsAPI/types.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

namespace petafab_perf
{
    constexpr uint32 sample_window = 512;

    inline uint64 monotonic_ns()
    {
        timespec stamp;
        clock_gettime(CLOCK_MONOTONIC, &stamp);
        return uint64(stamp.tv_sec) * 1000000000 + uint64(stamp.tv_nsec);
    }

    struct PageTrace
    {
        uint64 seq, dispatch, request, sent, received, handled, waited, acquired, encoded;
        int offset;
        bool down;
        const char* edit_action;

        void write(FILE* file, uint64 submitted) const
        {
            fprintf(file, "{\"seq\":%" PRIu64 ",\"key\":\"%s\",\"offset\":%d,\"dispatchNs\":%" PRIu64
                ",\"requestNs\":%" PRIu64 ",\"sentNs\":%" PRIu64 ",\"receivedNs\":%" PRIu64 ",\"handledNs\":%" PRIu64
                ",\"waitedNs\":%" PRIu64 ",\"acquiredNs\":%" PRIu64 ",\"encodedNs\":%" PRIu64 ",\"submittedNs\":%" PRIu64 "}\n",
                seq, edit_action ? edit_action : (down ? "PageDown" : "PageUp"), offset, dispatch, request, sent, received, handled, waited, acquired, encoded, submitted);
            fflush(file);
        }
    };

    struct Samples
    {
        uint64 count;
        uint64 data[sample_window];

        void add(uint64 ns)
        {
            data[count % sample_window] = ns;
            ++count;
        }

        static int ascending(const void* lhs, const void* rhs)
        {
            uint64 a = *static_cast<const uint64*>(lhs), b = *static_cast<const uint64*>(rhs);
            return (a > b) - (a < b);
        }

        // Mutates the ring for a single export at the end of the run.
        void write(FILE* file)
        {
            uint32 n = count < sample_window ? uint32(count) : sample_window;
            fprintf(file, "{\"count\":%" PRIu64 ",\"window\":%u", count, n);
            if (n)
            {
                qsort(data, n, sizeof(data[0]), ascending);
                fprintf(file, ",\"p50_ns\":%" PRIu64 ",\"p95_ns\":%" PRIu64 ",\"p99_ns\":%" PRIu64 ",\"max_ns\":%" PRIu64,
                        data[(n * 50 + 99) / 100 - 1], data[(n * 95 + 99) / 100 - 1], data[(n * 99 + 99) / 100 - 1], data[n - 1]);
            }
            else
                fputs(",\"p50_ns\":null,\"p95_ns\":null,\"p99_ns\":null,\"max_ns\":null", file);
            fputc('}', file);
        }
    };

    struct Traffic
    {
        uint64 requests, sent_bytes, received_bytes;
        void write(FILE* file) const
        {
            fprintf(file, "{\"requests\":%" PRIu64 ",\"sent_bytes\":%" PRIu64 ",\"received_bytes\":%" PRIu64 "}", requests, sent_bytes, received_bytes);
        }
    };

    struct Report
    {
        Traffic ipc, text_ipc;
        Samples text_dispatch, slider_dispatch, scroll_dispatch, frame_encode, text_to_submit;
        uint64 pending_text_ns, coalesced_text_events, local_changes, quads, atlas_upload_bytes;
        bool clean_exit;

        void text_handled(uint64 start, uint64 end, Traffic before)
        {
            text_dispatch.add(end - start);
            text_ipc.requests += ipc.requests - before.requests;
            text_ipc.sent_bytes += ipc.sent_bytes - before.sent_bytes;
            text_ipc.received_bytes += ipc.received_bytes - before.received_bytes;
            if (pending_text_ns) ++coalesced_text_events;
            else pending_text_ns = start;
        }

        void submitted(uint64 end, uint64 quad_count, uint64 upload_bytes)
        {
            quads += quad_count;
            atlas_upload_bytes += upload_bytes;
            if (pending_text_ns)
            {
                text_to_submit.add(end - pending_text_ns);
                pending_text_ns = 0;
            }
        }

        void write(FILE* file)
        {
            fprintf(file, "{\"version\":1,\"clean_exit\":%s,\"sample_capacity\":%u,\"text_dispatch\":", clean_exit ? "true" : "false", sample_window);
            text_dispatch.write(file);
            fputs(",\"slider_dispatch\":", file);
            slider_dispatch.write(file);
            fputs(",\"scroll_dispatch\":", file);
            scroll_dispatch.write(file);
            fputs(",\"frame_encode\":", file);
            frame_encode.write(file);
            fputs(",\"text_to_submit\":", file);
            text_to_submit.write(file);
            fputs(",\"ipc\":", file);
            ipc.write(file);
            fputs(",\"text_ipc\":", file);
            text_ipc.write(file);
            fprintf(file, ",\"local_changes\":%" PRIu64 ",\"coalesced_text_events\":%" PRIu64 ",\"quads\":%" PRIu64 ",\"atlas_upload_bytes\":%" PRIu64 "}\n",
                    local_changes, coalesced_text_events, quads, atlas_upload_bytes);
        }
    };

    struct Session
    {
        FILE* file = nullptr;
        Report* report = nullptr;

        bool open(const char* path)
        {
            if (!path || !*path) return true;
            file = fopen(path, "w");
            if (!file)
            {
                perror(path);
                return false;
            }
            report = new Report{};
            return true;
        }
        ~Session()
        {
            if (report)
            {
                report->write(file);
                if (fclose(file)) perror("Petafab performance report");
                delete report;
            }
        }
        Session() = default;
        Session(const Session&) = delete;
        Session& operator=(const Session&) = delete;
    };
} // namespace petafab_perf
