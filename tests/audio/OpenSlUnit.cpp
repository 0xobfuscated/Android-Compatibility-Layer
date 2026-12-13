#include "NativeActivity/NativeActivity.hpp"
#include "AbiBridge/AbiBridge.hpp"
#include <cassert>
#include <initializer_list>
#include <cstdio>

int main()
{
    GuestRuntime::Instance runtime;
    assert(GuestRuntime::Create({}, runtime) == GuestRuntime::Result::Ok);
    assert(NativeActivity::RegisterAudioFunctions(runtime) == NativeActivity::Result::Ok);
    auto& registry = GuestRuntime::BridgeRegistry(runtime);
    auto& memory = GuestRuntime::Memory(runtime);
    auto call = [&](uint64_t entry, std::initializer_list<uint64_t> args) {
        GuestState::Registers registers{};
        unsigned index = 0;
        for (auto arg : args) registers.general[index++] = arg;
        assert(AbiBridge::CallHostFromGuest(registry, (GuestState::GuestAddress)entry, registers, memory) == AbiBridge::Result::Ok);
        return registers.general[0];
    };
    auto method = [&](uint64_t object, unsigned slot) { return (*(uint64_t**)object)[slot]; };
    GuestState::GuestAddress create{}, engineId{};
    assert(AbiBridge::LookupGuestStub(registry, "slCreateEngine", create) == AbiBridge::Result::Ok);
    assert(AbiBridge::LookupGuestData(registry, "SL_IID_ENGINE", engineId) == AbiBridge::Result::Ok);
    assert(call((uint64_t)create, {0, 0, 0, 0, 0, 0}) == 2);
    uint64_t object = 0, engine = 0;
    assert(call((uint64_t)create, {(uint64_t)&object, 0, 0, 0, 0, 0}) == 0 && object);
    assert(call(method(object, 0), {object, 0}) == 0);
    assert(call(method(object, 3), {object, *(uint64_t*)(uint64_t)engineId, (uint64_t)&engine}) == 0 && engine);
    uint64_t player = 123;
    uint64_t mix = 0;
    assert(call(method(engine, 7), {engine, (uint64_t)&mix, 0, 0, 0}) == 0 && mix);
    assert(call(method(mix, 0), {mix, 0}) == 0);
    struct { uint32_t type, padding; uint64_t mix; } mixLocator{4, 0, mix};
    uint64_t sink[2] = {(uint64_t)&mixLocator, 0};
    struct { uint32_t type, count; } locator{0x800007bd, 2};
    struct { uint32_t type, channels, rate, bits, container, mask, endian; } pcm{2, 2, 48000000, 16, 16, 3, 2};
    uint64_t source[2] = {(uint64_t)&locator, (uint64_t)&pcm};
    assert(call(method(engine, 2), {engine, (uint64_t)&player, (uint64_t)source, 0, 65, 0, 0}) == 2 && !player);
    pcm.bits = 24;
    assert(call(method(engine, 2), {engine, (uint64_t)&player, (uint64_t)source, (uint64_t)sink, 0, 0, 0}) == 2 && !player);
    pcm.bits = 16;
    assert(call(method(engine, 2), {engine, (uint64_t)&player, (uint64_t)source, 0, 0, 0, 0}) == 2 && !player);
    assert(call(method(engine, 2), {engine, (uint64_t)&player, (uint64_t)source, (uint64_t)sink, 0, 0, 0}) == 0 && player);
    GuestState::GuestAddress queueId{};
    assert(AbiBridge::LookupGuestData(registry, "SL_IID_ANDROIDSIMPLEBUFFERQUEUE", queueId) == AbiBridge::Result::Ok);
    uint64_t queue = 0;
    assert(call(method(player, 3), {player, *(uint64_t*)(uint64_t)queueId, (uint64_t)&queue}) == 0 && queue);
    uint32_t data = 123, state[2]{};
    assert(call(method(queue, 0), {player, (uint64_t)&data, sizeof(data)}) == 2);
    assert(call(method(queue, 0), {queue, (uint64_t)&data, 3}) == 2);
    assert(call(method(queue, 0), {queue, (uint64_t)&data, sizeof(data)}) == 0);
    assert(call(method(queue, 0), {queue, (uint64_t)&data, sizeof(data)}) == 0);
    assert(call(method(queue, 0), {queue, (uint64_t)&data, sizeof(data)}) == 7);
    assert(call(method(queue, 2), {queue, (uint64_t)state}) == 0 && state[0] == 2 && state[1] == 0);
    assert(call(method(queue, 1), {queue}) == 0);
    assert(call(method(queue, 2), {queue, (uint64_t)state}) == 0 && state[0] == 0);
    call(method(player, 6), {player});
    call(method(mix, 6), {mix});
    call(method(object, 6), {object});
    GuestRuntime::Destroy(runtime);
    puts("opensl-unit PASSED");
}
