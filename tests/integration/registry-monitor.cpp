// Observe links and removals on the same registry connection. pw-mon waits for a bound
// link's info callback, so it can report a later removal first or miss a short-lived link.
#include <pipewire/pipewire.h>

#include <csignal>
#include <cstdio>
#include <cstring>

namespace {

struct Monitor
{
    pw_main_loop *loop;
    pw_core *core;
    int seq;
    bool stopping = false;
};

void added(void *, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *props)
{
    if (std::strcmp(type, PW_TYPE_INTERFACE_Link) != 0) {
        return;
    }
    const char *out = props ? spa_dict_lookup(props, PW_KEY_LINK_OUTPUT_NODE) : nullptr;
    const char *in = props ? spa_dict_lookup(props, PW_KEY_LINK_INPUT_NODE) : nullptr;
    if (!out || !in) {
        std::puts("missing link endpoints");
        return;
    }
    std::printf("link %u %s %s\n", id, out, in);
}

void removed(void *, uint32_t id)
{
    std::printf("removed %u\n", id);
}

void done(void *data, uint32_t id, int seq)
{
    auto &m = *static_cast<Monitor *>(data);
    if (id != PW_ID_CORE || seq != m.seq) {
        return;
    }
    if (m.stopping) {
        std::puts("done");
        pw_main_loop_quit(m.loop);
    } else {
        std::puts("ready");
    }
}

void stop(void *data, int)
{
    // Drain events already in flight before acknowledging the harness's SIGTERM.
    auto &m = *static_cast<Monitor *>(data);
    m.stopping = true;
    m.seq = pw_core_sync(m.core, PW_ID_CORE, 0);
}

} // namespace

int main()
{
    setlinebuf(stdout);
    pw_init(nullptr, nullptr);
    Monitor m{};
    m.loop = pw_main_loop_new(nullptr);
    auto *loop = pw_main_loop_get_loop(m.loop);
    auto *context = pw_context_new(loop, nullptr, 0);
    m.core = pw_context_connect(context, nullptr, 0);
    if (!m.core) {
        return 1;
    }
    auto *registry = pw_core_get_registry(m.core, PW_VERSION_REGISTRY, 0);
    spa_hook coreHook{}, registryHook{};
    const pw_core_events coreEvents{.version = PW_VERSION_CORE_EVENTS, .done = done};
    const pw_registry_events registryEvents{
        .version = PW_VERSION_REGISTRY_EVENTS, .global = added, .global_remove = removed};
    pw_core_add_listener(m.core, &coreHook, &coreEvents, &m);
    pw_registry_add_listener(registry, &registryHook, &registryEvents, &m);
    pw_loop_add_signal(loop, SIGTERM, stop, &m);
    m.seq = pw_core_sync(m.core, PW_ID_CORE, 0);
    pw_main_loop_run(m.loop);
    pw_proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
    pw_core_disconnect(m.core);
    pw_context_destroy(context);
    pw_main_loop_destroy(m.loop);
    pw_deinit();
}
