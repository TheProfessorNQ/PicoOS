#include <picoos/stm32/updater.hpp>
#include <picoos/stm32/update_flash.hpp>
#include <picoos/stm32/update_sender.hpp>
#include <picoos/stm32/update_i2c.hpp>
#include <picoos/stm32/update_power.hpp>
#include <picoos/stm32/update_entry.hpp>
#include "../../controller/tools/update_elf.hpp"
#include "../../controller/tools/install_image.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace picoos::stm32::update;
namespace {
void require(bool ok, const char* message) { if (!ok) { std::cerr << message << '\n'; std::exit(1); } }
struct PowerCut {};
struct Memory {
    std::array<std::uint8_t, 65536> bytes{};
    unsigned mutations{}, cut{}, tear{};
    bool io_error{}, silent_erase{}, corrupt_write{};
    Memory() { bytes.fill(0xFF); std::fill_n(bytes.begin(), 8192, std::uint8_t{0xA6}); }
    static bool read(void* p, std::uint32_t address, std::uint8_t* out, std::size_t size) {
        auto& m = *static_cast<Memory*>(p);
        require(address >= flash_base && address - flash_base <= m.bytes.size() && size <= m.bytes.size() - (address - flash_base), "read outside flash");
        if (m.io_error) return false;
        std::copy_n(m.bytes.data() + address - flash_base, size, out); return true;
    }
    static bool erase(void* p, std::uint32_t address) {
        auto& m = *static_cast<Memory*>(p);
        require(address >= app_base && address <= manifest_base && address % page_bytes == 0, "erase outside update pages");
        ++m.mutations;
        if (m.cut == m.mutations && m.tear == 0) throw PowerCut{};
        const unsigned count = m.cut == m.mutations && m.tear == 1 ? 13U : page_bytes;
        if (!m.silent_erase) std::fill_n(m.bytes.data() + address - flash_base, count, std::uint8_t{0xFF});
        if (m.cut == m.mutations) throw PowerCut{};
        return !m.io_error;
    }
    static bool program(void* p, std::uint32_t address, std::uint16_t value) {
        auto& m = *static_cast<Memory*>(p);
        require(address >= app_base && address < manifest_base + 32 && address % 2 == 0, "program outside update region");
        ++m.mutations;
        if (m.cut == m.mutations && m.tear == 0) throw PowerCut{};
        auto* data = m.bytes.data() + address - flash_base;
        require((data[0] & static_cast<std::uint8_t>(value)) == static_cast<std::uint8_t>(value) &&
            (data[1] & static_cast<std::uint8_t>(value >> 8)) == static_cast<std::uint8_t>(value >> 8), "program requires erase");
        data[0] &= static_cast<std::uint8_t>(value);
        if (!(m.cut == m.mutations && m.tear == 1)) data[1] &= static_cast<std::uint8_t>(value >> 8);
        if (m.corrupt_write) data[0] ^= 1;
        if (m.cut == m.mutations) throw PowerCut{};
        return !m.io_error;
    }
    Flash flash() { return {this, read, erase, program}; }
    void intact() { require(std::all_of(bytes.begin(), bytes.begin() + 8192, [](auto b) { return b == 0xA6; }), "resident updater damaged"); }
};
std::vector<std::uint8_t> application(std::size_t size, unsigned salt = 0) {
    std::vector<std::uint8_t> bytes(size);
    for (std::size_t i = 0; i < size; ++i) bytes[i] = static_cast<std::uint8_t>(i * 17 + salt);
    write32(bytes.data(), 0x20005000); write32(bytes.data() + 4, app_base + 241);
    return bytes;
}
Image describe(const std::vector<std::uint8_t>& image, unsigned build = 1) {
    return {static_cast<std::uint32_t>(image.size()), crc32(image.data(), image.size()) ^ 0xFFFFFFFFU, build};
}
void drain(Receiver& receiver) {
    for (unsigned n = 0; n < 300; ++n) {
        const auto s = receiver.state();
        if (s == State::failed || s == State::receiving || s == State::complete) return;
        receiver.poll();
    }
    require(false, "unbounded receiver progress");
}
void send(Receiver& receiver, const std::vector<std::uint8_t>& image, std::uint32_t session = 7) {
    for (std::uint32_t pos = 0; pos < image.size(); pos += chunk_bytes) {
        std::array<std::uint8_t, chunk_bytes> chunk{}; chunk.fill(0xFF);
        const auto count = std::min(chunk.size(), image.size() - pos);
        std::copy_n(image.data() + pos, count, chunk.data());
        require(receiver.data(session, pos, chunk.data()) == Result::ok, "data rejected");
    }
}
void install(Memory& memory, const std::vector<std::uint8_t>& image, unsigned build = 1) {
    Receiver receiver(memory.flash());
    require(receiver.begin(7, describe(image, build)) == Result::ok, "begin"); drain(receiver);
    require(receiver.state() == State::receiving, "erase");
    send(receiver, image); require(receiver.commit(7) == Result::ok, "commit"); drain(receiver);
    require(receiver.state() == State::complete && bootable(memory.flash()), "complete bootable image"); memory.intact();
}
std::array<std::uint8_t, packet_bytes> packet(Command command, std::uint32_t session = 0, std::uint32_t argument = 0) {
    std::array<std::uint8_t, packet_bytes> p{}; p[0] = 'P'; p[1] = 'U'; p[2] = 1; p[3] = static_cast<std::uint8_t>(command);
    write32(p.data() + 4, session); write32(p.data() + 8, argument); return p;
}
void seal(std::array<std::uint8_t, packet_bytes>& p) { write32(p.data() + 28, crc32(p.data(), 28) ^ 0xFFFFFFFFU); }
void wire_checks() {
    Memory m; Receiver receiver(m.flash()); auto p = packet(Command::begin, 42, 512);
    const auto bytes = application(512); const auto info = describe(bytes);
    write32(p.data() + 12, info.crc); write32(p.data() + 16, info.build);
    write32(p.data() + 20, device_id); write32(p.data() + 24, layout_id); seal(p);
    std::array<std::uint8_t, 32> reply{};
    for (std::size_t len = 0; len < p.size(); ++len) require(!exchange(receiver, p.data(), len, reply.data()), "truncated frame admitted");
    for (std::size_t bit = 0; bit < p.size() * 8; ++bit) {
        auto damaged = p; damaged[bit / 8] ^= static_cast<std::uint8_t>(1U << (bit % 8));
        require(!exchange(receiver, damaged.data(), damaged.size(), reply.data()), "single-bit corruption admitted");
    }
    auto wrong = p; write32(wrong.data() + 20, device_id + 1); seal(wrong);
    require(exchange(receiver, wrong.data(), wrong.size(), reply.data()) && reply[12] == static_cast<std::uint8_t>(Result::argument), "wrong chip admitted");
    wrong = p; write32(wrong.data() + 24, layout_id + 1); seal(wrong);
    require(exchange(receiver, wrong.data(), wrong.size(), reply.data()) && reply[12] == static_cast<std::uint8_t>(Result::argument), "wrong layout admitted");
    require(m.mutations == 0, "bad frame mutated flash");
    require(exchange(receiver, p.data(), p.size(), reply.data()) && reply[12] == 0, "begin frame");
    drain(receiver);
    for (std::uint32_t pos = 0; pos < bytes.size(); pos += chunk_bytes) {
        p = packet(Command::data, 42, pos); std::copy_n(bytes.data() + pos, chunk_bytes, p.data() + 12); seal(p);
        require(exchange(receiver, p.data(), p.size(), reply.data()) && reply[12] == 0, "wire data");
        const auto mutations = m.mutations;
        require(exchange(receiver, p.data(), p.size(), reply.data()) && reply[12] == 0 && m.mutations == mutations, "lost data reply reprogrammed");
    }
    p = packet(Command::commit, 42); seal(p);
    require(exchange(receiver, p.data(), p.size(), reply.data()) && reply[12] == 0, "wire commit"); drain(receiver);
    require(exchange(receiver, p.data(), p.size(), reply.data()) && reply[12] == 0, "lost commit reply");
    p = packet(Command::status); seal(p);
    require(exchange(receiver, p.data(), p.size(), p.data()) && p[3] == 0x81 && p[13] == static_cast<std::uint8_t>(State::complete), "in-place status frame");
    require(read32(p.data() + 28) == (crc32(p.data(), 28) ^ 0xFFFFFFFFU), "reply CRC");
    require(bootable(m.flash()), "wire install not bootable");
}
void rejection_checks() {
    Memory m; Receiver r(m.flash()); const auto app = application(258); auto desc = describe(app);
    require(!bootable(m.flash()), "blank accepted");
    for (auto size : {0U, 254U, 257U, app_capacity + 2U, 0xFFFFFFFEU})
        require(r.begin(1, {size, 0, 1}) == Result::argument, "invalid size admitted");
    require(r.begin(0, desc) == Result::argument && r.begin(1, {258, 0, 0}) == Result::argument, "invalid identity");
    require(r.begin(1, desc) == Result::ok, "begin good"); r.poll();
    const auto count = m.mutations;
    require(r.begin(1, desc) == Result::ok && m.mutations == count, "duplicate begin");
    require(r.begin(2, desc) == Result::busy && r.begin(1, {258, 1, 1}) == Result::session, "concurrent session"); drain(r);
    require(r.commit(1) == Result::state, "premature commit");
    require(r.data(2, 0, app.data()) == Result::session && r.data(1, 16, app.data()) == Result::offset, "wrong session/offset");
    require(r.data(1, 0xFFFFFFF0U, app.data()) == Result::argument, "overflow offset");
    send(r, app, 1);
    auto different = app; different[10] ^= 1;
    require(r.data(1, 0, different.data()) == Result::integrity, "changed duplicate accepted");
    require(r.commit(1) == Result::ok, "commit 258"); drain(r); require(bootable(m.flash()), "non-chunk-aligned image");
    m.bytes[app_base - flash_base + 100] ^= 1; require(!bootable(m.flash()), "corrupt application accepted");
    install(m, application(512)); m.bytes[manifest_base - flash_base + 20] ^= 1; require(!bootable(m.flash()), "corrupt manifest accepted");
    Memory bad; Receiver corrupt(bad.flash()); auto invalid = application(512); write32(invalid.data() + 4, flash_base + 1);
    require(corrupt.begin(7, describe(invalid)) == Result::ok, "invalid vectors begin"); drain(corrupt); send(corrupt, invalid);
    require(corrupt.commit(7) == Result::ok, "invalid vectors commit"); drain(corrupt);
    require(corrupt.state() == State::failed && !bootable(bad.flash()), "bootloader reset vector accepted");
    Memory dirty; install(dirty, application(512)); dirty.silent_erase = true;
    Receiver broken(dirty.flash()); require(broken.begin(7, desc) == Result::ok, "silent erase begin"); broken.poll();
    require(broken.state() == State::failed, "silent erase failure ignored"); dirty.intact();
    Memory write_failure; Receiver faulty(write_failure.flash()); require(faulty.begin(7, desc) == Result::ok, "write failure begin"); drain(faulty);
    write_failure.corrupt_write = true;
    require(faulty.data(7, 0, app.data()) == Result::io && !bootable(write_failure.flash()), "bad write accepted");
    Memory cancel; Receiver cancelled(cancel.flash()); require(cancelled.begin(7, desc) == Result::ok, "cancel begin"); drain(cancelled);
    require(cancelled.cancel(8) == Result::session && cancelled.cancel(7) == Result::ok && !bootable(cancel.flash()), "cancel safety");
    require(cancelled.begin(8, desc) == Result::ok, "restart canceled update");
}
void interruption_checks() {
    const auto old_image = application(512, 1), new_image = application(512, 2);
    Memory original; install(original, old_image, 1);
    Memory trial = original; trial.mutations = 0; install(trial, new_image, 2);
    const auto operations = trial.mutations;
    unsigned cases = 0;
    for (unsigned mode = 0; mode < 3; ++mode) for (unsigned cut = 1; cut <= operations; ++cut) {
        Memory m = original; m.mutations = 0; m.cut = cut; m.tear = mode;
        try { install(m, new_image, 2); require(false, "injection did not interrupt"); } catch (const PowerCut&) {}
        m.cut = 0; m.intact(); Image found{};
        if (bootable(m.flash(), &found)) {
            require(found.build == 1 || found.build == 2, "partial image booted");
            const auto& expected = found.build == 1 ? old_image : new_image;
            require(std::equal(expected.begin(), expected.end(), m.bytes.begin() + (app_base - flash_base)), "bootable image mismatch");
            if (found.build == 1) require(cut == 1 && mode == 0, "old image survived destructive progress");
        }
        install(m, new_image, 2); ++cases; // recovery without the keyboard application
    }
    std::cout << cases << " before/torn/after flash-operation interruption cases recovered\n";
}
struct Registers {
    Memory memory;
    std::uint32_t sr{}, cr{0x80}, address{}, key{}, time{};
    unsigned writes{};
    bool stuck{}, write_error{}, refused_unlock{};
    static std::uint32_t read(void* p, FlashRegister reg) {
        auto& s = *static_cast<Registers*>(p);
        switch (reg) {
        case FlashRegister::key: return s.key;
        case FlashRegister::status: return s.sr;
        case FlashRegister::control: return s.cr;
        case FlashRegister::address: return s.address;
        }
        return 0;
    }
    static void write(void* p, FlashRegister reg, std::uint32_t value) {
        auto& s = *static_cast<Registers*>(p); ++s.writes;
        switch (reg) {
        case FlashRegister::key:
            if (value == 0xCDEF89AB && s.key == 0x45670123 && !s.refused_unlock) s.cr &= ~0x80U;
            s.key = value; break;
        case FlashRegister::status: s.sr &= ~value; break; // write-one-to-clear
        case FlashRegister::address: s.address = value; break;
        case FlashRegister::control:
            s.cr = value;
            if (value == 0x42) {
                require(s.address >= app_base, "flash controller boot erase");
                s.cr &= ~0x40U;
                if (!s.stuck && !s.write_error) Memory::erase(&s.memory, s.address);
                s.sr = s.stuck ? 1U : s.write_error ? 0x14U : 0x20U;
            }
            break;
        }
    }
    static bool read_memory(void* p, std::uint32_t a, std::uint8_t* b, std::size_t n) {
        return Memory::read(&static_cast<Registers*>(p)->memory, a, b, n);
    }
    static void write_halfword(void* p, std::uint32_t a, std::uint16_t v) {
        auto& s = *static_cast<Registers*>(p); require(s.cr == 1, "PG not selected");
        if (!s.stuck && !s.write_error) Memory::program(&s.memory, a, v);
        s.sr = s.stuck ? 1U : s.write_error ? 0x14U : 0x20U;
    }
    static std::uint32_t ticks(void* p) { return ++static_cast<Registers*>(p)->time; }
    FlashIo io() { return {this, read, write, read_memory, write_halfword, ticks, 100}; }
};
void flash_register_checks() {
    Registers regs; F103Flash driver(regs.io(), device_id, 64, FlashPart::stm32f103r8); auto flash = driver.interface();
    require(!flash.erase_page(flash.context, flash_base) && !flash.erase_page(flash.context, app_base + 1), "unbounded erase");
    require(!flash.program_halfword(flash.context, flash_base, 0) &&
        !flash.program_halfword(flash.context, manifest_base + 32, 0), "unbounded program");
    require(regs.writes == 0, "bad address unlocked flash");
    Receiver receiver(flash); const auto image = application(512);
    require(receiver.begin(7, describe(image)) == Result::ok, "register begin"); drain(receiver); send(receiver, image);
    require(receiver.commit(7) == Result::ok, "register commit"); drain(receiver);
    require(receiver.state() == State::complete && bootable(flash) && regs.cr == 0x80, "register install/lock");
    regs.memory.intact();
    // The ST part can lose access to the debug registers at normal power-on.
    constexpr auto m3 = 0x411FC231U;
    F103Flash standalone(regs.io(), 0, 64, FlashPart::stm32f103r8, m3);
    auto normal = standalone.interface();
    require(bootable(normal), "R8 standalone boot after a verified install");
    Receiver rewrite(normal);
    require(rewrite.begin(7, describe(image)) == Result::ok, "R8 standalone begin");
    drain(rewrite); send(rewrite, image);
    require(rewrite.commit(7) == Result::ok, "R8 standalone commit");
    drain(rewrite);
    require(bootable(normal) && regs.cr == 0x80, "R8 standalone update and relock");
    regs.memory.intact();
    auto reject = [](FlashPart target, std::uint32_t id, std::uint16_t size, std::uint32_t cpu) {
        Registers r;
        F103Flash candidate(r.io(), id, size, target, cpu);
        auto f = candidate.interface();
        std::uint8_t byte{};
        require(!f.read(f.context, app_base, &byte, 1) &&
                !f.erase_page(f.context, app_base) &&
                !f.program_halfword(f.context, app_base, 0) && !r.writes,
                "incorrect board identity must fail before flash access");
    };
    reject(FlashPart::stm32f103r8, 0, 128, m3);
    reject(FlashPart::stm32f103r8, 0, 64, 0);
    reject(FlashPart::stm32f103r8, 0, 64, 0x410FC241U);
    reject(FlashPart::stm32f103r8, 0x10000000U, 64, m3);
    reject(FlashPart::stm32f103r8, 0x412, 64, m3);
    reject(FlashPart::cks32f103rb, 0, 128, m3);
    Registers wrong; F103Flash bad_chip(wrong.io(), 0x412, 64, FlashPart::stm32f103r8); auto denied = bad_chip.interface();
    require(!denied.erase_page(denied.context, app_base) && wrong.writes == 0, "wrong chip unlocked");
    F103Flash bad_size(wrong.io(), device_id, 128, FlashPart::stm32f103r8); denied = bad_size.interface();
    require(!denied.erase_page(denied.context, app_base) && wrong.writes == 0, "undocumented capacity admitted");
    Registers locked; locked.refused_unlock = true; F103Flash no_unlock(locked.io(), device_id, 64, FlashPart::stm32f103r8); denied = no_unlock.interface();
    require(!denied.erase_page(denied.context, app_base) && locked.memory.mutations == 0, "failed unlock erased");
    Registers error; error.write_error = true; F103Flash failing(error.io(), device_id, 64, FlashPart::stm32f103r8); denied = failing.interface();
    require(!denied.erase_page(denied.context, app_base) && error.cr == 0x80, "hardware error not locked/reported");
    Registers busy; busy.stuck = true; busy.time = 0xFFFFFFF0U;
    F103Flash timeout(busy.io(), device_id, 64, FlashPart::stm32f103r8); denied = timeout.interface();
    require(!denied.erase_page(denied.context, app_base), "busy timeout ignored"); const auto writes = busy.writes;
    busy.stuck = false; busy.sr = 0;
    require(!denied.erase_page(denied.context, app_base) && busy.writes == writes, "uncertain flash reused");

    Registers cks; F103Flash rb(cks.io(), device_id, 128, FlashPart::cks32f103rb); auto rb_flash = rb.interface();
    Receiver rb_receiver(rb_flash);
    require(rb_receiver.begin(7, describe(image)) == Result::ok, "CKS register begin");
    drain(rb_receiver); send(rb_receiver, image);
    require(rb_receiver.commit(7) == Result::ok, "CKS register commit"); drain(rb_receiver);
    require(rb_receiver.state() == State::complete && bootable(rb_flash) && cks.cr == 0x80,
            "CKS install, boot admission and relock");
    cks.memory.intact();
    const auto cks_writes = cks.writes;
    std::uint8_t sample{};
    require(!rb_flash.read(rb_flash.context, flash_base + 65536, &sample, 1) &&
            !rb_flash.erase_page(rb_flash.context, flash_base + 65536) &&
            !rb_flash.program_halfword(rb_flash.context, flash_base + 65536, 0) &&
            !rb_flash.erase_page(rb_flash.context, flash_base + 131072 - page_bytes) &&
            !rb_flash.program_halfword(rb_flash.context, flash_base, 0) &&
            !rb_flash.erase_page(rb_flash.context, flash_base) && cks.writes == cks_writes,
            "CKS boot area and extra capacity remain inaccessible without unlocking");
    F103Flash cks_wrong_size(wrong.io(), device_id, 64, FlashPart::cks32f103rb);
    denied = cks_wrong_size.interface();
    require(!denied.read(denied.context, app_base, &sample, 1) &&
            !denied.erase_page(denied.context, app_base) && wrong.writes == 0,
            "CKS target rejects mismatched capacity before access");
    F103Flash cks_wrong_id(wrong.io(), 0x412, 128, FlashPart::cks32f103rb);
    denied = cks_wrong_id.interface();
    require(!denied.erase_page(denied.context, app_base) && wrong.writes == 0, "CKS wrong ID rejected");
}
struct Bridge {
    Memory memory;
    Receiver receiver{memory.flash()};
    std::vector<std::uint8_t> bytes{application(514)};
    std::array<bool, 6> lost{};
    unsigned calls{};
    bool lose_first{}, always_lost{}, source_failed{}, stale_reply{}, commit_lost{};
    static bool source(void* p, std::uint32_t offset, std::uint8_t* out, std::size_t count) {
        auto& s = *static_cast<Bridge*>(p);
        if (s.source_failed || offset > s.bytes.size() || count > s.bytes.size() - offset) return false;
        std::copy_n(s.bytes.data() + offset, count, out); return true;
    }
    static bool transfer(void* p, const std::uint8_t* in, std::uint8_t* out) {
        auto& s = *static_cast<Bridge*>(p); ++s.calls;
        const bool result = exchange(s.receiver, in, packet_bytes, out);
        const auto cmd = in[3];
        if ((s.lose_first && !s.lost[cmd]) || s.always_lost) {
            s.lost[cmd] = true;
            if (cmd == static_cast<unsigned>(Command::commit)) s.commit_lost = true;
            return false;
        }
        if (s.stale_reply) { write32(out + 4, 999); write32(out + 28, crc32(out, 28) ^ 0xFFFFFFFFU); }
        return result;
    }
    Source source() { return {this, source, static_cast<std::uint32_t>(bytes.size())}; }
    Link link() { return {this, transfer}; }
    void run(Sender& s, std::uint32_t start = 0) {
        for (std::uint32_t elapsed = 0; elapsed < 181000; elapsed += 10) {
            receiver.poll(); s.poll(start + elapsed);
            if (s.state() == SendState::complete || s.state() == SendState::failed || s.state() == SendState::cancelled) return;
        }
        require(false, "sender did not stop");
    }
};
void sender_and_package_checks() {
    // Model full-size transfers at the stock bus rate, including clock wrap.
    // A small image with zero-duration exchanges cannot catch this timeout.
    Bridge slow; slow.bytes = application(app_capacity);
    Sender slow_sender(slow.source(), slow.link());
    constexpr std::uint32_t slow_start = 0xFFFF0000U;
    require(slow_sender.start(describe(slow.bytes), 44, slow_start), "slow sender start");
    std::uint32_t slow_elapsed = 0;
    for (; slow_elapsed < 600000U; slow_elapsed += 65U) {
        slow.receiver.poll(); slow_sender.poll(slow_start + slow_elapsed);
        if (slow_sender.state() == SendState::complete || slow_sender.state() == SendState::failed) break;
    }
    require(slow_elapsed > 180000U && slow_sender.state() == SendState::complete &&
        bootable(slow.memory.flash()), "stock-rate full-size update timed out");
    slow.memory.intact();
    Bridge stalled; Sender bounded(stalled.source(), stalled.link());
    require(bounded.start(describe(stalled.bytes), 45, slow_start), "bounded sender start");
    bounded.poll(slow_start + 600000U);
    require(bounded.state() == SendState::failed && bounded.error() == Result::busy &&
        stalled.memory.mutations == 0 && stalled.calls == 0, "overall deadline lost");
    auto bytes = application(514); const auto description = describe(bytes);
    std::array<std::uint8_t, package_header_bytes> header{}; Image decoded{};
    require(encode_package_header(description, header.data(), header.size()) &&
        decode_package_header(header.data(), header.size(), decoded) && decoded.length == 514 && decoded.crc == description.crc, "package roundtrip");
    for (std::size_t i = 0; i < header.size(); ++i) {
        auto wrong = header; wrong[i] ^= 1;
        require(!decode_package_header(wrong.data(), wrong.size(), decoded), "corrupt package header");
        require(!decode_package_header(header.data(), i, decoded), "short package header");
    }
    auto wrong = header; write32(wrong.data() + 20, flash_base); write32(wrong.data() + 36, crc32(wrong.data(), 36) ^ 0xFFFFFFFFU);
    require(!decode_package_header(wrong.data(), wrong.size(), decoded), "factory image package admitted");
    Bridge b; b.lose_first = true; Sender sender(b.source(), b.link());
    require(sender.start(describe(b.bytes), 42, 0xFFFFFF00U), "sender start"); b.run(sender, 0xFFFFFF00U);
    require(sender.state() == SendState::complete && bootable(b.memory.flash()), "lossy wire sender failed"); b.memory.intact();
    Bridge bad; bad.bytes[100] ^= 1; Sender corrupt(bad.source(), bad.link());
    require(corrupt.start(description, 43, 0), "corrupt start"); bad.run(corrupt);
    require(corrupt.state() == SendState::failed && bad.calls == 0 && bad.memory.mutations == 0, "corrupt source touched receiver");
    Bridge io; io.source_failed = true; Sender missing(io.source(), io.link());
    require(missing.start(description, 43, 0), "source IO start"); io.run(missing);
    require(missing.state() == SendState::failed && io.calls == 0, "source failure mutated receiver");
    Bridge dead; dead.always_lost = true; Sender lost(dead.source(), dead.link());
    require(lost.start(description, 43, 0), "lost start"); dead.run(lost);
    require(lost.state() == SendState::failed && dead.calls == 8, "unbounded lost replies");
    Bridge stale; stale.stale_reply = true; Sender mismatch(stale.source(), stale.link());
    require(mismatch.start(description, 43, 0), "stale start"); stale.run(mismatch);
    require(mismatch.state() == SendState::failed && mismatch.error() == Result::session, "stale session accepted");
    Bridge c; Sender cancel(c.source(), c.link()); require(cancel.start(description, 43, 0), "cancel start");
    for (std::uint32_t now = 0; now < 10000 && cancel.state() != SendState::sending; now += 10) { c.receiver.poll(); cancel.poll(now); }
    require(cancel.state() == SendState::sending, "not sending before cancel"); cancel.cancel(); c.run(cancel, 10000);
    require(cancel.state() == SendState::cancelled && !bootable(c.memory.flash()), "cancel booted incomplete image");
    Bridge commit; commit.lose_first = true; Sender uncertain(commit.source(), commit.link());
    require(uncertain.start(description, 43, 0), "uncertain commit start");
    for (std::uint32_t now = 0; now < 10000 && !commit.commit_lost; now += 10) { commit.receiver.poll(); uncertain.poll(now); }
    require(commit.commit_lost, "commit reply not lost"); uncertain.cancel(); commit.run(uncertain, 10000);
    require(uncertain.state() == SendState::complete && bootable(commit.memory.flash()), "ambiguous commit falsely cancelled");
    Bridge changed; Sender mutation(changed.source(), changed.link()); require(mutation.start(description, 43, 0), "changed source start");
    for (std::uint32_t now = 0; now < 10000 && mutation.state() != SendState::sending; now += 10) { changed.receiver.poll(); mutation.poll(now); }
    changed.bytes[100] ^= 1; changed.run(mutation, 10000);
    require(mutation.state() == SendState::failed && !bootable(changed.memory.flash()), "source changed after preflight booted");
}
void sender_resume_checks() {
    for (auto target : {State::invalidate, State::erasing, State::receiving,
                        State::verifying, State::committing, State::complete, State::failed}) {
        Bridge b;
        require(b.receiver.begin(42, describe(b.bytes)) == Result::ok, "resume setup begin");
        if (target != State::invalidate) b.receiver.poll();
        if (target != State::invalidate && target != State::erasing) drain(b.receiver);
        if (target == State::receiving) {
            for (unsigned pos = 0; pos < 256; pos += chunk_bytes)
                require(b.receiver.data(42, pos, b.bytes.data() + pos) == Result::ok, "resume prefix");
        } else if (target == State::verifying || target == State::committing || target == State::complete) {
            send(b.receiver, b.bytes, 42);
            require(b.receiver.commit(42) == Result::ok, "resume commit setup");
            if (target != State::verifying)
                for (unsigned n = 0; n < 3; ++n) b.receiver.poll();
            if (target == State::complete) b.receiver.poll();
        } else if (target == State::failed) require(b.receiver.cancel(42) == Result::ok, "resume cancel setup");
        require(b.receiver.state() == target, "resume fixture state");
        const auto before = b.memory.mutations;
        Sender resumed(b.source(), b.link());
        // Reused boot timing can propose the SAME session as the failed run.
        require(resumed.start(describe(b.bytes), 42, 0), "resume sender start");
        for (unsigned now = 0; now < 50 && resumed.state() != SendState::probing; ++now) resumed.poll(now);
        require(resumed.state() == SendState::probing, "resume source validation");
        resumed.poll(50);
        require(b.memory.mutations == before, "status probe mutated flash");
        b.run(resumed, 100);
        require(resumed.state() == SendState::complete && bootable(b.memory.flash()), "warm resume failed");
        if (target == State::receiving)
            require(b.memory.mutations - before == (b.bytes.size() - 256) / 2 + 16, "resume rewrote accepted prefix");
        if (target == State::verifying || target == State::committing)
            require(b.memory.mutations - before == 16, "resume erased verified payload");
        if (target == State::complete) require(b.memory.mutations == before, "committed image rewritten");
        b.memory.intact();
    }
    Bridge other;
    auto different = describe(other.bytes); ++different.build;
    require(other.receiver.begin(42, different) == Result::ok, "foreign session setup");
    drain(other.receiver);
    const auto before = other.memory.mutations;
    Sender refused(other.source(), other.link());
    require(refused.start(describe(other.bytes), 43, 0), "foreign start"); other.run(refused);
    require(refused.state() == SendState::failed && refused.error() == Result::session &&
        other.memory.mutations == before, "foreign in-progress image hijacked");
}
struct I2cRegisters {
    std::array<std::uint32_t, 8> registers{};
    std::vector<std::uint8_t> incoming, outgoing;
    static std::uint32_t read(void* p, I2cRegister r) {
        auto& s = *static_cast<I2cRegisters*>(p);
        if (r == I2cRegister::sr2) s.at(I2cRegister::sr1) &= ~2U;
        if (r == I2cRegister::dr) {
            require(!s.incoming.empty(), "I2C DR read without byte");
            const auto byte = s.incoming.front(); s.incoming.erase(s.incoming.begin());
            if (s.incoming.empty()) s.at(I2cRegister::sr1) &= ~0x40U;
            return byte;
        }
        return s.at(r);
    }
    static void write(void* p, I2cRegister r, std::uint32_t value) {
        auto& s = *static_cast<I2cRegisters*>(p);
        if (r == I2cRegister::cr1) {
            if ((value & 0x8000U) != 0) { s.registers.fill(0); s.incoming.clear(); }
            s.at(I2cRegister::sr1) &= ~0x10U;
        }
        if (r == I2cRegister::dr) { s.outgoing.push_back(static_cast<std::uint8_t>(value)); s.at(I2cRegister::sr1) &= ~0x80U; }
        s.at(r) = value;
    }
    std::uint32_t& at(I2cRegister r) { return registers[static_cast<unsigned>(r)]; }
    static bool lines_idle(void* p) {
        return (static_cast<I2cRegisters*>(p)->at(I2cRegister::sr2) & 2U) == 0;
    }
    I2cIo io() { return {this, read, write, lines_idle}; }
    void address(I2cReceiver& port, bool transmit) {
        at(I2cRegister::sr2) = transmit ? 6U : 2U; at(I2cRegister::sr1) = 2U; port.poll();
        require(!port.idle(), "I2C active transaction reported idle");
    }
    void write_frame(I2cReceiver& port, const std::uint8_t* data, std::size_t size, bool stop = true) {
        address(port, false);
        for (std::size_t i = 0; i < size; ++i) { incoming.push_back(data[i]); at(I2cRegister::sr1) = 0x40; port.poll(); }
        if (stop) { at(I2cRegister::sr2) = 0; at(I2cRegister::sr1) = 0x10; port.poll(); require(port.idle(), "STOP not idle"); }
    }
    std::array<std::uint8_t, packet_bytes> read_frame(I2cReceiver& port, bool extra = false) {
        outgoing.clear(); address(port, true);
        for (std::size_t i = 0; i < packet_bytes + (extra ? 1 : 0); ++i) { at(I2cRegister::sr1) = 0x80; port.poll(); }
        at(I2cRegister::sr1) = 0x400; at(I2cRegister::sr2) = 0; port.poll();
        require(port.idle(), "NACK not idle");
        require(outgoing.size() == packet_bytes + (extra ? 1 : 0), "I2C reply size");
        if (extra) require(outgoing.back() == 0xFF, "I2C overread leaked memory");
        std::array<std::uint8_t, packet_bytes> result{}; std::copy_n(outgoing.begin(), packet_bytes, result.begin()); return result;
    }
};
void i2c_register_checks() {
    Memory memory; Receiver receiver(memory.flash()); I2cRegisters regs; I2cReceiver port(regs.io(), receiver);
    require(port.initialize_8mhz() && port.idle(), "I2C startup");
    require(regs.at(I2cRegister::oar1) == 0x403E && regs.at(I2cRegister::cr2) == 8 && regs.at(I2cRegister::cr1) == 0x401, "I2C setup/clock stretch");
    // An address can arrive after poll's last SR1 sample but before idle().
    // Reading SR2 here clears ADDR without recording the transfer direction.
    regs.at(I2cRegister::sr2) = 6U;
    regs.at(I2cRegister::sr1) = 2U;
    require(!port.idle(), "late address reported idle");
    require((regs.at(I2cRegister::sr1) & 2U) != 0, "idle consumed pending ADDR");
    port.poll();
    regs.at(I2cRegister::sr1) = 0x80U;
    port.poll();
    require(!regs.outgoing.empty(), "late addressed reader remained clock-stretched");
    regs.at(I2cRegister::sr1) = 0x400U; regs.at(I2cRegister::sr2) = 0;
    port.poll(); require(port.idle(), "late read NACK not idle");
    // Foreground PMU/UART work can delay service across the master's STOP
    // and its following read address. ADDR must remain stretched until the
    // completed request has been dispatched, not discard that request.
    auto status_request = packet(Command::status); seal(status_request);
    regs.write_frame(port, status_request.data(), status_request.size(), false);
    regs.at(I2cRegister::sr2) = 6U;
    regs.at(I2cRegister::sr1) = 0x12U; // prior STOPF and new read ADDR together
    port.poll();
    port.poll(); // an implementation may deliberately defer ADDR one poll
    regs.outgoing.clear();
    for (unsigned n = 0; n < packet_bytes; ++n) {
        regs.at(I2cRegister::sr1) = 0x80U; port.poll();
    }
    require(regs.outgoing.size() == packet_bytes && regs.outgoing[0] == 'P' &&
        regs.outgoing[1] == 'U' && regs.outgoing[3] == 0x81,
        "coincident STOP/ADDR lost reply and held read clock low");
    regs.at(I2cRegister::sr1) = 0x400U; regs.at(I2cRegister::sr2) = 0;
    port.poll(); require(port.idle(), "coincident STOP/ADDR read did not finish");
    const auto image = application(512); const auto info = describe(image);
    auto p = packet(Command::begin, 17, info.length); write32(p.data() + 12, info.crc); write32(p.data() + 16, info.build);
    write32(p.data() + 20, device_id); write32(p.data() + 24, layout_id); seal(p);
    for (std::size_t size = 0; size < packet_bytes; ++size) {
        regs.write_frame(port, p.data(), size); auto reply = regs.read_frame(port);
        require(reply[0] == 0xFF && receiver.state() == State::idle, "short I2C write dispatched/stale reply");
    }
    std::array<std::uint8_t, 33> oversized{}; std::copy(p.begin(), p.end(), oversized.begin());
    regs.write_frame(port, oversized.data(), oversized.size()); require(regs.read_frame(port)[0] == 0xFF && receiver.state() == State::idle, "overlong I2C dispatched");
    regs.write_frame(port, p.data(), p.size(), false);
    require(regs.read_frame(port)[0] == 0xFF && receiver.state() == State::idle, "repeated-start admitted");
    regs.write_frame(port, p.data(), p.size()); auto reply = regs.read_frame(port, true);
    require(reply[12] == 0 && receiver.state() == State::invalidate && memory.mutations == 0, "I2C begin dispatch"); drain(receiver);
    for (std::uint32_t offset = 0; offset < image.size(); offset += chunk_bytes) {
        p = packet(Command::data, 17, offset); std::copy_n(image.data() + offset, chunk_bytes, p.data() + 12); seal(p);
        regs.write_frame(port, p.data(), p.size()); reply = regs.read_frame(port);
        require(reply[12] == 0 && read32(reply.data() + 8) == offset + chunk_bytes, "I2C data");
    }
    regs.at(I2cRegister::sr1) = 0x800; port.poll(); // overrun, retain update ownership but discard transport state
    require(receiver.received() == image.size() && regs.read_frame(port)[0] == 0xFF, "I2C bus error lost session or replayed reply");
    p = packet(Command::commit, 17); seal(p); regs.write_frame(port, p.data(), p.size()); reply = regs.read_frame(port);
    require(reply[12] == 0, "I2C commit"); drain(receiver); require(bootable(memory.flash()), "I2C programmed image not bootable");
    memory.intact();
}
struct Pmu {
    std::array<std::uint8_t, 256> bytes{};
    std::vector<unsigned> writes;
    int failing{-1}; bool ignore_write{};
    Pmu() { bytes[3] = 0x4A; bytes[0] = 8; bytes[0xA4] = 80; }
    static bool read(void* p, std::uint8_t at, std::uint8_t& value) {
        auto& m = *static_cast<Pmu*>(p); if (m.failing == at) return false; value = m.bytes[at]; return true;
    }
    static bool write(void* p, std::uint8_t at, std::uint8_t value) {
        auto& m = *static_cast<Pmu*>(p); m.writes.push_back(at);
        if (m.failing == at) return false;
        if (!m.ignore_write) {
            if (at == 0x48 || at == 0x49) m.bytes[at] &= static_cast<std::uint8_t>(~value);
            else m.bytes[at] = value;
        }
        return true;
    }
    PowerIo io() { return {this, read, write}; }
};
void recovery_power_checks() {
    Pmu m; m.bytes[0x24] = 0xF8; m.bytes[0x30] = 0xF2; m.bytes[0x68] = 0xAA; m.bytes[0x69] = 0xFE;
    RecoveryPower p(m.io()); require(p.initialize() && p.healthy(), "PMU init");
    require(m.bytes[0x24] == 0xFA && m.bytes[0x30] == 0xFD && m.bytes[0x68] == 0xAB && m.bytes[0x69] == 0xF9 && m.bytes[0x1A] == 1, "stock power settings/read-modify-write");
    for (auto address : m.writes) require(address == 0x24 || address == 0x30 || address == 0x68 || address == 0x69 || address == 0x1A || address == 0x40 || address == 0x41, "unexpected PMU setting");
    for (int address : {3, 0x24, 0x30, 0x68, 0x69, 0x1A, 0x40, 0x41, 0x48, 0x49, 0, 0xA4}) {
        Pmu failed; failed.failing = address; RecoveryPower test(failed.io());
        require(!test.initialize() && !test.healthy(), "PMU failure admitted power/flash");
    }
    Pmu wrong; wrong.bytes[3] = 0x49; RecoveryPower wrong_part(wrong.io());
    require(!wrong_part.initialize() && wrong.writes.empty(), "wrong PMU mutated");
    Pmu silent; silent.ignore_write = true; RecoveryPower silent_power(silent.io());
    require(!silent_power.initialize(), "silent PMU failure accepted");
    m.failing = 0x48; require(!p.poll(10) && !p.healthy(), "lost PMU remained healthy");
    m.failing = -1; require(p.poll(20), "PMU poll did not recover");
    m.bytes[0x49] = 4; require(!p.poll(30) && p.shutting_down() && (m.bytes[0x10] & 1), "long power key ignored");
    m.bytes[0x49] = 0; require(!p.poll(40) && !p.initialize(), "shutdown latch cleared");
    Pmu low; RecoveryPower low_power(low.io()); require(low_power.initialize(), "low PMU init");
    low.bytes[0x48] = 0x40; low.failing = 0x10;
    require(!low_power.poll(0) && low_power.shutting_down(), "low battery failed shutdown not latched");
    low.failing = -1; require(!low_power.poll(50) && (low.bytes[0x10] & 1), "shutdown bus failure not retried");
    Pmu startup; startup.bytes[0x49] = 4;
    RecoveryPower startup_power(startup.io());
    require(startup_power.initialize() && !startup_power.shutting_down(), "startup key treated as new shutdown");
    startup.bytes[0x49] = 4;
    require(!startup_power.poll(50) && startup_power.shutting_down(), "fresh long key lost after startup");
    Pmu startup_low; startup_low.bytes[0x49] = 4; startup_low.bytes[0x48] = 0x40;
    RecoveryPower startup_low_power(startup_low.io());
    require(!startup_low_power.initialize() && startup_low_power.shutting_down(), "startup cleared low battery safety");
    Pmu empty; RecoveryPower empty_power(empty.io()); require(empty_power.initialize(), "empty init"); empty.bytes[0xA4] = 0;
    for (unsigned i = 1; i < 4; ++i) require(empty_power.poll(i * 20000), "empty shutdown too early");
    require(!empty_power.poll(80000) && empty_power.shutting_down(), "stock empty-battery cutoff missing");
    Pmu absent; absent.bytes[0] = 0; absent.bytes[0xA4] = 255; RecoveryPower usb_power(absent.io());
    require(usb_power.initialize() && usb_power.poll(80000), "batteryless USB rejected");
    Pmu usb_latched; usb_latched.bytes[0] = 0x20; usb_latched.bytes[0x48] = 0x40;
    usb_latched.bytes[0xA4] = 255;
    RecoveryPower usb_latched_power(usb_latched.io());
    require(usb_latched_power.initialize() && usb_latched_power.healthy() &&
        !usb_latched_power.shutting_down() && usb_latched.bytes[0x48] == 0 &&
        (usb_latched.bytes[0x10] & 1U) == 0, "stale low SOC shut down batteryless USB");
    usb_latched.bytes[0] = 0x28; usb_latched.bytes[0xA4] = 1; usb_latched.bytes[0x48] = 0x40;
    require(!usb_latched_power.poll(50) && usb_latched_power.shutting_down(),
        "real low battery ignored after batteryless start");
    Pmu usb_key; usb_key.bytes[0] = 0x20;
    RecoveryPower usb_key_power(usb_key.io()); require(usb_key_power.initialize(), "USB key init");
    usb_key.bytes[0x49] = 4;
    require(!usb_key_power.poll(50) && usb_key_power.shutting_down(), "batteryless long key ignored");
    Pmu removed; removed.bytes[0xA4] = 0;
    RecoveryPower removed_power(removed.io()); require(removed_power.initialize(), "removal init");
    for (unsigned i = 1; i < 4; ++i) require(removed_power.poll(i * 20000), "removal baseline");
    removed.bytes[0] = 0x20;
    require(removed_power.poll(60050), "battery removal failed between samples");
    removed.bytes[0] = 8;
    require(removed_power.poll(80000), "removed battery retained stale empty samples");
}
void boot_command_checks() {
    Memory m; Receiver r(m.flash()); auto command = packet(Command::boot); seal(command);
    std::array<std::uint8_t, packet_bytes> reply{};
    require(exchange(r, command.data(), command.size(), reply.data()) && reply[12] == static_cast<std::uint8_t>(Result::integrity) && !r.boot_requested(), "booted blank app");
    install(m, application(512)); require(r.request_boot() == Result::ok && r.boot_requested(), "valid app denied boot");
    command = packet(Command::hold); seal(command); const auto mutations = m.mutations;
    require(exchange(r, command.data(), command.size(), reply.data()) && reply[12] == 0 && r.held() && !r.boot_requested() && m.mutations == mutations, "hold mutates or fails to revoke boot");
    require(r.begin(23, describe(application(512))) == Result::ok && r.request_boot() == Result::busy, "boot during erase admitted");
    drain(r); require(r.cancel(23) == Result::ok && r.request_boot() == Result::integrity, "cancel booted erased app");
}
void application_entry_checks() {
    constexpr std::uint32_t build = 0x53540104U;
    ApplicationMaintenance app(build); auto command = packet(Command::enter, 42);
    write32(command.data() + 12, app_base); write32(command.data() + 16, layout_id);
    write32(command.data() + 20, device_id); write32(command.data() + 24, build); seal(command);
    std::array<std::uint8_t, packet_bytes> reply{};
    for (unsigned i = 0; i < packet_bytes; ++i) require(!app.receive(command.data(), i, reply.data(), 0), "short entry accepted");
    for (unsigned i = 0; i < 256; ++i) { auto corrupt = command; corrupt[i / 8] ^= static_cast<std::uint8_t>(1U << (i % 8)); require(!app.receive(corrupt.data(), corrupt.size(), reply.data(), 0), "corrupt entry accepted"); }
    for (unsigned offset : {12U, 16U, 20U, 24U}) {
        auto wrong = command; write32(wrong.data() + offset, 0); seal(wrong);
        require(app.receive(wrong.data(), wrong.size(), reply.data(), 0) && reply[12] != 0 && !app.reset_due(1000), "wrong-board entry reset");
    }
    auto rtc = command; rtc[3] = rtc_admit_command; write32(rtc.data() + 8, 1); seal(rtc);
    auto power = command; power[3] = power_admit_command; write32(power.data() + 8, 3); seal(power);
    require(app.receive(power.data(),power.size(),reply.data(),0) && reply[12]!=0 && !app.power_enabled(), "power before RTC admission");
    require(!app.rtc_enabled() && app.receive(rtc.data(), rtc.size(), reply.data(), 0) && reply[12] == 0 && app.rtc_enabled(), "RTC admission");
    require(app.receive(power.data(),power.size(),reply.data(),0) && reply[12]==0 && app.power_enabled() && app.stop_enabled(), "power/STOP admission");
    require(app.receive(command.data(), command.size(), reply.data(), 0xFFFFFF80U) && reply[12] == 0, "entry rejected");
    require(!app.reset_due(0x47) && app.reset_due(0x48), "entry delay/wrap");
    require(app.receive(command.data(), command.size(), reply.data(), 0x40) && reply[12] == 0 && app.reset_due(0x48), "duplicate postponed reset");
    write32(command.data() + 4, 43); seal(command);
    require(app.receive(command.data(), command.size(), reply.data(), 0x40) && reply[12] == static_cast<std::uint8_t>(Result::busy), "new entry session replaced pending one");
    ApplicationMaintenance restarted(build); require(!restarted.rtc_enabled() && !restarted.power_enabled() && !restarted.stop_enabled() && !restarted.reset_due(1000), "maintenance permissions survived reset");
    ApplicationMaintenance everyday(build,ServicePolicy::rtc_soft_off);
    require(everyday.rtc_enabled() && everyday.power_enabled() && !everyday.stop_enabled() && !everyday.reset_due(1000),
        "normal boot enables RTC and soft-off without test requests, but never STOP or reset");
    require(everyday.receive(power.data(),power.size(),reply.data(),0) && reply[12]==0 && everyday.stop_enabled(),
        "isolated STOP test still requires its explicit command");
    ApplicationMaintenance cold_boot(build,ServicePolicy::rtc_soft_off);
    require(cold_boot.rtc_enabled() && cold_boot.power_enabled() && !cold_boot.stop_enabled(),
        "ordinary services return after power cycle; unaccepted STOP permission does not");
    require(cold_boot.receive(command.data(),command.size(),reply.data(),0) && reply[12]==0 && cold_boot.reset_due(200),
        "normal service activation preserves application update entry");
    Memory memory; Receiver receiver(memory.flash()); I2cRegisters regs; I2cReceiver bus(regs.io(), receiver); require(bus.initialize_8mhz(), "identity init");
    const std::uint8_t identity = 0x0F; regs.write_frame(bus, &identity, 1); reply = regs.read_frame(bus);
    require(reply[0] == 'P' && reply[1] == 'U' && read32(reply.data() + 4) == 0x50550101U && memory.mutations == 0, "recovery identity");
}
void elf_checks() {
    auto image = application(512); std::vector<std::uint8_t> elf(512 + image.size(), 0), out;
    elf[0] = 0x7F; elf[1] = 'E'; elf[2] = 'L'; elf[3] = 'F'; elf[4] = elf[5] = elf[6] = 1;
    elf[16] = 2; elf[18] = 40; write32(elf.data() + 20, 1); write32(elf.data() + 24, read32(image.data() + 4));
    write32(elf.data() + 28, 52); elf[40] = 52; elf[42] = 32; elf[44] = 1;
    write32(elf.data() + 52, 1); write32(elf.data() + 56, 512); write32(elf.data() + 60, app_base);
    write32(elf.data() + 64, app_base); write32(elf.data() + 68, 512); write32(elf.data() + 72, 512); write32(elf.data() + 76, 5);
    std::copy(image.begin(), image.end(), elf.begin() + 512);
    require(extract_controller_elf(elf, out) && out == image, "ELF extraction");
    std::vector<std::uint8_t> resident(512, 0xA5), installed;
    write32(resident.data(), 0x20005000); write32(resident.data() + 4, flash_base + 257);
    require(make_install_image(resident, elf, 17, installed) && installed.size() == 65536, "combined image creation");
    Memory combined; std::copy(installed.begin(), installed.end(), combined.bytes.begin()); Image boot_image{};
    require(bootable(combined.flash(), &boot_image) && boot_image.build == 17 && boot_image.length == image.size(), "combined metadata not bootable");
    require(std::equal(resident.begin(), resident.end(), installed.begin()), "combined resident changed");
    require(std::all_of(installed.begin() + 512, installed.begin() + 8192, [](auto b) { return b == 0xFF; }), "resident gap not erased");
    require(!make_install_image(resident, elf, 0, installed) && installed.empty(), "combined bad build produced bytes");
    auto bad_resident = resident; write32(bad_resident.data() + 4, app_base + 257);
    require(!make_install_image(bad_resident, elf, 17, installed), "relocated resident accepted");
    resident.resize(8194); require(!make_install_image(resident, elf, 17, installed), "oversize resident admitted");
    for (std::size_t n = 0; n < 84; ++n) require(!extract_controller_elf(std::span(elf.data(), n), out), "short ELF accepted");
    auto wrong = elf; write32(wrong.data() + 60, flash_base); write32(wrong.data() + 64, flash_base);
    require(!extract_controller_elf(wrong, out), "old ELF origin accepted despite plausible reset vector");
    wrong = elf; write32(wrong.data() + 68, 0xFFFFFFFF); require(!extract_controller_elf(wrong, out), "ELF overflow accepted");
    wrong = elf; write32(wrong.data() + 28, 0xFFFFFFFE); require(!extract_controller_elf(wrong, out), "ELF table overflow accepted");
    wrong = elf; wrong[44] = 2; std::copy_n(wrong.data() + 52, 32, wrong.data() + 84);
    require(!extract_controller_elf(wrong, out), "overlapping load accepted");
    wrong = elf; write32(wrong.data() + 64, manifest_base); require(!extract_controller_elf(wrong, out), "metadata executable accepted");
    wrong = elf; write32(wrong.data() + 24, app_base + 3); require(!extract_controller_elf(wrong, out), "entry/vector mismatch accepted");
}
} // namespace
int main() {
    const std::uint8_t standard[] = {'1','2','3','4','5','6','7','8','9'};
    require((crc32(standard, sizeof(standard)) ^ 0xFFFFFFFFU) == 0xCBF43926U, "CRC reference vector");
    rejection_checks(); wire_checks(); interruption_checks(); flash_register_checks(); sender_and_package_checks(); sender_resume_checks(); i2c_register_checks(); elf_checks(); recovery_power_checks(); boot_command_checks(); application_entry_checks();
    Memory largest; install(largest, application(app_capacity));
    std::cout << "Controller updater geometry, protocol, integrity and recovery checks passed\n";
}
